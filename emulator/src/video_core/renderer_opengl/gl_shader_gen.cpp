#include "video_core/renderer_opengl/gl_noop_color.h"
#include "video_core/renderer_opengl/metal_runtime_tev_glsl.h"
#include "gl_native_quaternion_geometry.h"
#include "gl_shader_suffix_sharing.h"
// Modified for Cara on 2026-11-12; see NOTICE for attribution.
// Copyright 2015 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <array>
#include <cstddef>
#include <cstring>
#include <type_traits>
#include <cstdlib>
#include <string_view>
#include <stdexcept>
#include <fmt/format.h>
#include "common/assert.h"
#include "common/bit_field.h"
#include "common/bit_set.h"
#include "common/logging/log.h"
#include "core/core.h"
#include "core/settings.h"
#include "video_core/regs_framebuffer.h"
#include "video_core/regs_lighting.h"
#include "video_core/regs_rasterizer.h"
#include "video_core/regs_texturing.h"
#include "video_core/renderer_opengl/gl_shader_decompiler.h"
#include "video_core/renderer_opengl/gl_shader_gen.h"
#include "video_core/renderer_opengl/gl_packed_vertex.h"
#include "video_core/renderer_opengl/gl_shader_util.h"
#include "video_core/renderer_opengl/gl_vertex_input_layout.h"
#include "video_core/renderer_opengl/gl_vars.h"
#include "video_core/video_core.h"

using Pica::FramebufferRegs;
using Pica::LightingRegs;
using Pica::RasterizerRegs;
using Pica::TexturingRegs;
using TevStageConfig = TexturingRegs::TevStageConfig;
using VSOutputAttributes = RasterizerRegs::VSOutputAttributes;

namespace OpenGL {

constexpr std::string_view UniformBlockDef = R"(
#define NUM_TEV_STAGES 6
#define NUM_LIGHTS 8
#define NUM_LIGHTING_SAMPLERS 24

struct LightSrc {
    vec3 specular_0;
    vec3 specular_1;
    vec3 diffuse;
    vec3 ambient;
    vec3 position;
    vec3 spot_direction;
    float dist_atten_bias;
    float dist_atten_scale;
};

layout (std140) uniform shader_data {
    int alphatest_ref;
    float depth_scale;
    float depth_offset;
    float shadow_bias_constant;
    float shadow_bias_linear;
    int scissor_x1;
    int scissor_y1;
    int scissor_x2;
    int scissor_y2;
    int fog_lut_offset;
    int proctex_noise_lut_offset;
    int proctex_color_map_offset;
    int proctex_alpha_map_offset;
    int proctex_lut_offset;
    int proctex_diff_lut_offset;
    float proctex_bias;
    vec3 fog_color;
    vec2 proctex_noise_f;
    vec2 proctex_noise_a;
    vec2 proctex_noise_p;
    vec4 const_color[NUM_TEV_STAGES];
    vec4 tev_combiner_buffer_color;
    vec4 clip_coef;
)"
#ifdef CARA_IOS_GLES
    "    vec4 cara_viewport;\n"
#endif
    "    ivec4 cara_tex0_view;\n"
    "    ivec4 cara_tex0_crop;\n"
R"(};

layout (std140) uniform shader_light_data {
    ivec4 lighting_lut_offset[NUM_LIGHTING_SAMPLERS / 4];
    vec3 lighting_global_ambient;
    LightSrc light_src[NUM_LIGHTS];
    float lut_scale_d0;
    float lut_scale_d1;
    float lut_scale_sp;
    float lut_scale_fr;
    float lut_scale_rb;
    float lut_scale_rg;
    float lut_scale_rr;
    int shadow_texture_bias;
};
)";

struct FragmentUsage {
    bool fragment_color = false;
    std::array<bool, 3> texcolor{};
};

static std::string GetVertexInterfaceDeclaration(bool is_output, bool separable_shader,
                                                 std::string_view prefix = {}, bool gles = false) {
    std::string out;

    const auto append_variable = [&](std::string_view var, int location) {
        if (separable_shader) {
            out += fmt::format("layout (location={}) ", location);
        }
        if (prefix.empty()) out += fmt::format("{}{};\n", is_output ? "out " : "in ", var);
        else {const auto split=var.find(' ');out += fmt::format("{}{} {}{};\n",is_output?"out ":"in ",var.substr(0,split),prefix,var.substr(split+1));}
    };

    append_variable("vec4 primary_color", ATTRIBUTE_COLOR);
    append_variable("vec2 texcoord0", ATTRIBUTE_TEXCOORD0);
    append_variable("vec2 texcoord1", ATTRIBUTE_TEXCOORD1);
    append_variable("vec2 texcoord2", ATTRIBUTE_TEXCOORD2);
    append_variable("float texcoord0_w", ATTRIBUTE_TEXCOORD0_W);
    append_variable("vec4 normquat", ATTRIBUTE_NORMQUAT);
    append_variable("vec3 view", ATTRIBUTE_VIEW);

    if (is_output && separable_shader && !gles) {
        // gl_PerVertex redeclaration is required for separate shader object
        out += R"(
out gl_PerVertex {
    vec4 gl_Position;
    float gl_ClipDistance[2];
};
)";
    }

    return out;
}

static bool SupportsNearestBorrowForTarget(const Pica::Regs& regs, bool gles) {
#ifdef CARA_MAC_ATLAS_PIPELINE
    return !gles && regs.texturing.texture0.type == TexturingRegs::TextureConfig::Texture2D;
#else
    return false;
#endif
}

bool PicaFSConfig::SupportsNativeNearestBorrow(const Pica::Regs& regs) {
    return SupportsNearestBorrowForTarget(regs, GLES);
}

PicaFSConfig PicaFSConfig::BuildFromRegs(const Pica::Regs& regs,
                                       bool native_nearest_borrow_tex0) {
    return BuildFromRegs(regs, native_nearest_borrow_tex0, {GLES, AllowShadow});
}

PicaFSConfig PicaFSConfig::BuildFromRegs(const Pica::Regs& regs,
                                       bool native_nearest_borrow_tex0,
                                       PicaFragmentShaderTarget target) {
    if (native_nearest_borrow_tex0 && !SupportsNearestBorrowForTarget(regs, target.gles)) {
        throw std::invalid_argument("native nearest borrow requires native texture2D");
    }
    PicaFSConfig res{};

    auto& state = res.state;
    state.native_nearest_borrow_tex0 = native_nearest_borrow_tex0;

    state.scissor_test_mode = regs.rasterizer.scissor_test.mode;

    state.depthmap_enable = regs.rasterizer.depthmap_enable;
#ifdef CARA_IOS_GLES
    state.depth_bits = regs.framebuffer.framebuffer.depth_format == Pica::FramebufferRegs::DepthFormat::D16 ? 16 : 24;
#endif

    /*if (GLES && (GLAD_GL_ARM_shader_framebuffer_fetch || GLAD_GL_EXT_shader_framebuffer_fetch) &&
        regs.framebuffer.output_merger.alphablend_enable == 0) {*/
    if (target.gles && regs.framebuffer.output_merger.alphablend_enable == 0) {
        state.logic_op = regs.framebuffer.output_merger.logic_op;
    } else {
        state.logic_op = FramebufferRegs::LogicOp::Copy;
    }

    state.alpha_test_func = regs.framebuffer.output_merger.alpha_test.enable
                                ? regs.framebuffer.output_merger.alpha_test.func.Value()
                                : FramebufferRegs::CompareFunc::Always;

    state.texture0_type = regs.texturing.texture0.type;
    if (target.honor_material_enable) {
        const auto& enable = regs.texturing.main_config;
        const auto active = u8(enable.texture0_enable.Value()) |
                            (u8(enable.texture1_enable.Value()) << 1) |
                            (u8(enable.texture2_enable.Value()) << 2);
        state.disabled_material_mask = u8(active ^ 7);
    }

    if (target.emit_explicit_material_lod_bias) {
        const auto& t = regs.texturing;
        state.material_lod_bias = {
            t.texture0.lod.bias.Value(), t.texture1.lod.bias.Value(), t.texture2.lod.bias.Value(),
        };
    }
    if (target.emulate_material_border) {
        using Config = TexturingRegs::TextureConfig;
        const auto textures = regs.texturing.GetTextures();
        for (unsigned i = 0; i < textures.size(); ++i) {
            const auto& t = textures[i].config;
            const auto axes = u8((t.wrap_s == Config::ClampToBorder ? 1 : 0) |
                                 (t.wrap_t == Config::ClampToBorder ? 2 : 0));
            if (textures[i].enabled && (i != 0 || t.type == Config::Texture2D) && axes &&
                t.border_color.raw != 0 && t.border_color.raw != 0xff000000) {
                state.material_borders[i] = {t.border_color.raw, axes,
                    u8(t.lod.min_level), u8(t.lod.max_level), t.min_filter == Config::Linear,
                    t.mag_filter == Config::Linear, t.mip_filter == Config::Linear};
            }
        }
    }
    state.texture2_use_coord1 = regs.texturing.main_config.texture2_use_coord1 != 0;

    // Copy relevant tev stages fields.
    // We don't sync const_color here because of the high variance, it is a
    // shader uniform instead.
    const auto& tev_stages = regs.texturing.GetTevStages();
    for (std::size_t i = 0; i < tev_stages.size(); i++) {
        const auto& tev_stage = tev_stages[i];
        state.tev_stages[i].sources_raw = tev_stage.sources_raw;
        state.tev_stages[i].modifiers_raw = tev_stage.modifiers_raw;
        state.tev_stages[i].ops_raw = tev_stage.ops_raw;
        state.tev_stages[i].scales_raw = tev_stage.scales_raw;
        if (tev_stage.color_op == TevStageConfig::Operation::Dot3_RGBA) {
            state.tev_stages[i].sources_raw &= 0xFFF;
            state.tev_stages[i].modifiers_raw &= 0xFFF;
            state.tev_stages[i].ops_raw &= 0xF;
        }
    }

    state.fog_mode = regs.texturing.fog_mode;
    state.fog_flip = regs.texturing.fog_flip != 0;

    state.combiner_buffer_input = regs.texturing.tev_combiner_buffer_input.update_mask_rgb.Value() |
                                  regs.texturing.tev_combiner_buffer_input.update_mask_a.Value()
                                      << 4;

    // Fragment lighting
    state.lighting.enable = !regs.lighting.disable;
    if (state.lighting.enable) {
        state.lighting.src_num = regs.lighting.max_light_index + 1;

        for (u32 light_index = 0; light_index < state.lighting.src_num; ++light_index) {
            u32 num = regs.lighting.light_enable.GetNum(light_index);
            const auto& light = regs.lighting.light[num];
            state.lighting.light[light_index].num = num;
            state.lighting.light[light_index].directional = light.config.directional != 0;
            state.lighting.light[light_index].two_sided_diffuse =
                light.config.two_sided_diffuse != 0;
            state.lighting.light[light_index].geometric_factor_0 =
                light.config.geometric_factor_0 != 0;
            state.lighting.light[light_index].geometric_factor_1 =
                light.config.geometric_factor_1 != 0;
            state.lighting.light[light_index].dist_atten_enable =
                !regs.lighting.IsDistAttenDisabled(num);
            state.lighting.light[light_index].spot_atten_enable =
                !regs.lighting.IsSpotAttenDisabled(num);
            state.lighting.light[light_index].shadow_enable = !regs.lighting.IsShadowDisabled(num);
        }

        state.lighting.lut_d0.enable = regs.lighting.config1.disable_lut_d0 == 0;
        state.lighting.lut_d0.abs_input = regs.lighting.abs_lut_input.disable_d0 == 0;
        state.lighting.lut_d0.type = regs.lighting.lut_input.d0.Value();

        state.lighting.lut_d1.enable = regs.lighting.config1.disable_lut_d1 == 0;
        state.lighting.lut_d1.abs_input = regs.lighting.abs_lut_input.disable_d1 == 0;
        state.lighting.lut_d1.type = regs.lighting.lut_input.d1.Value();

        // this is a dummy field due to lack of the corresponding register
        state.lighting.lut_sp.enable = true;
        state.lighting.lut_sp.abs_input = regs.lighting.abs_lut_input.disable_sp == 0;
        state.lighting.lut_sp.type = regs.lighting.lut_input.sp.Value();

        state.lighting.lut_fr.enable = regs.lighting.config1.disable_lut_fr == 0;
        state.lighting.lut_fr.abs_input = regs.lighting.abs_lut_input.disable_fr == 0;
        state.lighting.lut_fr.type = regs.lighting.lut_input.fr.Value();

        state.lighting.lut_rr.enable = regs.lighting.config1.disable_lut_rr == 0;
        state.lighting.lut_rr.abs_input = regs.lighting.abs_lut_input.disable_rr == 0;
        state.lighting.lut_rr.type = regs.lighting.lut_input.rr.Value();

        state.lighting.lut_rg.enable = regs.lighting.config1.disable_lut_rg == 0;
        state.lighting.lut_rg.abs_input = regs.lighting.abs_lut_input.disable_rg == 0;
        state.lighting.lut_rg.type = regs.lighting.lut_input.rg.Value();

        state.lighting.lut_rb.enable = regs.lighting.config1.disable_lut_rb == 0;
        state.lighting.lut_rb.abs_input = regs.lighting.abs_lut_input.disable_rb == 0;
        state.lighting.lut_rb.type = regs.lighting.lut_input.rb.Value();

        state.lighting.config = regs.lighting.config0.config;
        state.lighting.enable_primary_alpha = regs.lighting.config0.enable_primary_alpha;
        state.lighting.enable_secondary_alpha = regs.lighting.config0.enable_secondary_alpha;
        state.lighting.bump_mode = regs.lighting.config0.bump_mode;
        state.lighting.bump_selector = regs.lighting.config0.bump_selector;
        state.lighting.bump_renorm = regs.lighting.config0.disable_bump_renorm == 0;
        state.lighting.clamp_highlights = regs.lighting.config0.clamp_highlights != 0;

        state.lighting.enable_shadow = regs.lighting.config0.enable_shadow != 0;
        state.lighting.shadow_primary = regs.lighting.config0.shadow_primary != 0;
        state.lighting.shadow_secondary = regs.lighting.config0.shadow_secondary != 0;
        state.lighting.shadow_invert = regs.lighting.config0.shadow_invert != 0;
        state.lighting.shadow_alpha = regs.lighting.config0.shadow_alpha != 0;
        state.lighting.shadow_selector = regs.lighting.config0.shadow_selector;
    }

    state.proctex.enable = regs.texturing.main_config.texture3_enable;
    if (state.proctex.enable) {
        state.proctex.coord = regs.texturing.main_config.texture3_coordinates;
        state.proctex.u_clamp = regs.texturing.proctex.u_clamp;
        state.proctex.v_clamp = regs.texturing.proctex.v_clamp;
        state.proctex.color_combiner = regs.texturing.proctex.color_combiner;
        state.proctex.alpha_combiner = regs.texturing.proctex.alpha_combiner;
        state.proctex.separate_alpha = regs.texturing.proctex.separate_alpha;
        state.proctex.noise_enable = regs.texturing.proctex.noise_enable;
        state.proctex.u_shift = regs.texturing.proctex.u_shift;
        state.proctex.v_shift = regs.texturing.proctex.v_shift;
        state.proctex.lut_width = regs.texturing.proctex_lut.width;
        state.proctex.lut_offset0 = regs.texturing.proctex_lut_offset.level0;
        state.proctex.lut_offset1 = regs.texturing.proctex_lut_offset.level1;
        state.proctex.lut_offset2 = regs.texturing.proctex_lut_offset.level2;
        state.proctex.lut_offset3 = regs.texturing.proctex_lut_offset.level3;
        state.proctex.lod_min = regs.texturing.proctex_lut.lod_min;
        state.proctex.lod_max = regs.texturing.proctex_lut.lod_max;
        state.proctex.lut_filter = regs.texturing.proctex_lut.filter;
    }

    state.shadow_rendering = regs.framebuffer.output_merger.fragment_operation_mode ==
                             FramebufferRegs::FragmentOperationMode::Shadow;

    state.shadow_texture_orthographic = regs.texturing.shadow.orthographic != 0;

    return res;
}

void PicaShaderConfigCommon::Init(const Pica::ShaderRegs& regs, Pica::Shader::ShaderSetup& setup) {
    // The complete object is hashed as a cache key, including ABI padding.
    static_assert(std::is_trivially_copyable_v<PicaShaderConfigCommon>);
    static_assert(std::is_standard_layout_v<PicaShaderConfigCommon>);
    std::memset(this, 0, sizeof(*this));
    program_hash = setup.GetProgramCodeHash();
    swizzle_hash = setup.GetSwizzleDataHash();
    main_offset = regs.main_offset;
    sanitize_mul = static_cast<u8>(Settings::values.shaders_accurate_mul);

    num_outputs = 0;
    output_map.fill(16);

    for (int reg : Common::BitSet<u32>(regs.output_mask)) {
        output_map[reg] = num_outputs++;
    }
}

void PicaGSConfigCommonRaw::Init(const Pica::Regs& regs) {
    vs_output_attributes = Common::BitSet<u32>(regs.vs.output_mask).Count();
    gs_output_attributes = vs_output_attributes;

    semantic_maps.fill({16, 0});
    for (u32 attrib = 0; attrib < regs.rasterizer.vs_output_total; ++attrib) {
        const std::array semantics{
            regs.rasterizer.vs_output_attributes[attrib].map_x.Value(),
            regs.rasterizer.vs_output_attributes[attrib].map_y.Value(),
            regs.rasterizer.vs_output_attributes[attrib].map_z.Value(),
            regs.rasterizer.vs_output_attributes[attrib].map_w.Value(),
        };
        for (u32 comp = 0; comp < 4; ++comp) {
            const auto semantic = semantics[comp];
            if (static_cast<std::size_t>(semantic) < 24) {
                semantic_maps[static_cast<std::size_t>(semantic)] = {attrib, comp};
            } else if (semantic != VSOutputAttributes::INVALID) {
                LOG_ERROR(Render_OpenGL, "Invalid/unknown semantic id: {}",
                          static_cast<u32>(semantic));
            }
        }
    }
}

/// Detects if a TEV stage is configured to be skipped (to avoid generating unnecessary code)
static bool IsPassThroughTevStage(const TevStageConfig& stage) {
    return (stage.color_op == TevStageConfig::Operation::Replace &&
            stage.alpha_op == TevStageConfig::Operation::Replace &&
            stage.color_source1 == TevStageConfig::Source::Previous &&
            stage.alpha_source1 == TevStageConfig::Source::Previous &&
            stage.color_modifier1 == TevStageConfig::ColorModifier::SourceColor &&
            stage.alpha_modifier1 == TevStageConfig::AlphaModifier::SourceAlpha &&
            stage.GetColorMultiplier() == 1 && stage.GetAlphaMultiplier() == 1);
}

bool PicaFSConfig::SupportsRuntimeTev() const {
    using Op = TevStageConfig::Operation;
    const auto supported = [](Op op) {
        return op <= Op::AddThenMultiply && op != Op::Dot3_RGB && op != Op::Dot3_RGBA;
    };
    return std::all_of(state.tev_stages.begin(), state.tev_stages.end(), [&](const auto& raw) {
        const auto stage = static_cast<TevStageConfig>(raw);
        return supported(stage.color_op) && supported(stage.alpha_op);
    });
}

std::array<s32, 4> PicaFSConfig::RuntimeTevWords(unsigned index) const {
    const auto stage = static_cast<TevStageConfig>(state.tev_stages[index]);
    const u32 control = stage.GetColorMultiplier() | (stage.GetAlphaMultiplier() << 4) |
                        (u32(IsPassThroughTevStage(stage)) << 8) |
                        (u32(TevStageUpdatesCombinerBufferColor(index)) << 12) |
                        (u32(TevStageUpdatesCombinerBufferAlpha(index)) << 13);
    return {s32(stage.sources_raw), s32(stage.modifiers_raw), s32(stage.ops_raw), s32(control)};
}

static std::string SampleExplicitMaterialLod(const PicaFSConfig& config, unsigned unit,
                                             std::string_view coord) {
    // Apply the signed fixed-point bias to the same derivative-based
    // lambda before filtering and sampler LOD clamps.
    const auto raw_bias = config.state.material_lod_bias[unit];
    const auto bias = raw_bias == 0 ? std::string{} : fmt::format(" + (float({}) / 256.0)", raw_bias);
    if (config.state.material_borders[unit].axes)
        return fmt::format("caraBorder{0}({1}, getLod({1} * vec2(textureSize(tex{0}, 0))){2})",
                           unit, coord, bias);
    return fmt::format("textureLod(tex{0}, {1}, getLod({1} * vec2(textureSize(tex{0}, 0))){2})",
                       unit, coord, bias);
}

static std::string SampleTexture(const PicaFSConfig& config, FragmentUsage& usage,
                                 unsigned texture_unit) {
    const auto& state = config.state;
    // With a disabled PICA unit, the software rasterizer keeps its initialized
    // RGBA zero sample. Keep the same TEV and lighting operations without
    // accessing texture memory belonging to stale register configuration.
    if (texture_unit < 3 && (state.disabled_material_mask & (1u << texture_unit)))
        return "vec4(0.0)";
    switch (texture_unit) {
    case 0:
        // Only unit 0 respects the texturing type
        switch (state.texture0_type) {
        case TexturingRegs::TextureConfig::Texture2D:
            usage.texcolor[0] = true;
            return "texcolor0";
        case TexturingRegs::TextureConfig::Projection2D:
            // TODO (wwylele): find the exact LOD formula for projection texture
            return "textureProj(tex0, vec3(texcoord0, texcoord0_w))";
        case TexturingRegs::TextureConfig::TextureCube:
            return "texture(tex_cube, vec3(texcoord0, texcoord0_w))";
        case TexturingRegs::TextureConfig::Shadow2D:
            return "shadowTexture(texcoord0, texcoord0_w)";
        case TexturingRegs::TextureConfig::ShadowCube:
            return "shadowTextureCube(texcoord0, texcoord0_w)";
        case TexturingRegs::TextureConfig::Disabled:
            return "vec4(0.0)";
        default:
            LOG_CRITICAL(HW_GPU, "Unhandled texture type {:x}",
                         static_cast<int>(state.texture0_type));
            UNIMPLEMENTED();
            return "texture(tex0, texcoord0)";
        }
    case 1:
        usage.texcolor[1] = true;
        return "texcolor1";
    case 2:
        if (state.texture2_use_coord1) {
            return SampleExplicitMaterialLod(config, 2, "texcoord1");
        } else {
            usage.texcolor[2] = true;
            return "texcolor2";
        }
    case 3:
        if (state.proctex.enable) {
            return "ProcTex()";
        } else {
            LOG_DEBUG(Render_OpenGL, "Using Texture3 without enabling it");
            return "vec4(0.0)";
        }
    default:
        UNREACHABLE();
        return "";
    }
}

/// Writes the specified TEV stage source component(s)
static void AppendSource(std::string& out, const PicaFSConfig& config, FragmentUsage& usage,
                         TevStageConfig::Source source, const std::string& index_name) {
    using Source = TevStageConfig::Source;
    switch (source) {
    case Source::PrimaryColor:
        out += "rounded_primary_color";
        break;
    case Source::PrimaryFragmentColor:
        out += "primary_fragment_color";
        usage.fragment_color = true;
        break;
    case Source::SecondaryFragmentColor:
        out += "secondary_fragment_color";
        usage.fragment_color = true;
        break;
    case Source::Texture0:
        out += SampleTexture(config, usage, 0);
        break;
    case Source::Texture1:
        out += SampleTexture(config, usage, 1);
        break;
    case Source::Texture2:
        out += SampleTexture(config, usage, 2);
        break;
    case Source::Texture3:
        out += SampleTexture(config, usage, 3);
        break;
    case Source::PreviousBuffer:
        out += "combiner_buffer";
        break;
    case Source::Constant:
        out += "const_color[";
        out += index_name;
        out += ']';
        break;
    case Source::Previous:
        out += "last_tex_env_out";
        break;
    default:
        out += "vec4(0.0)";
        LOG_CRITICAL(Render_OpenGL, "Unknown source op {}", static_cast<u32>(source));
        break;
    }
}

/// Writes the color components to use for the specified TEV stage color modifier
static void AppendColorModifier(std::string& out, const PicaFSConfig& config,
                                FragmentUsage& usage,
                                TevStageConfig::ColorModifier modifier,
                                TevStageConfig::Source source, const std::string& index_name) {
    using ColorModifier = TevStageConfig::ColorModifier;
    out += "(";
    switch (modifier) {
    case ColorModifier::SourceColor:
        AppendSource(out, config, usage, source, index_name);
        out += ".rgb";
        break;
    case ColorModifier::OneMinusSourceColor:
        out += "vec3(1.0) - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".rgb";
        break;
    case ColorModifier::SourceAlpha:
        AppendSource(out, config, usage, source, index_name);
        out += ".aaa";
        break;
    case ColorModifier::OneMinusSourceAlpha:
        out += "vec3(1.0) - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".aaa";
        break;
    case ColorModifier::SourceRed:
        AppendSource(out, config, usage, source, index_name);
        out += ".rrr";
        break;
    case ColorModifier::OneMinusSourceRed:
        out += "vec3(1.0) - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".rrr";
        break;
    case ColorModifier::SourceGreen:
        AppendSource(out, config, usage, source, index_name);
        out += ".ggg";
        break;
    case ColorModifier::OneMinusSourceGreen:
        out += "vec3(1.0) - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".ggg";
        break;
    case ColorModifier::SourceBlue:
        AppendSource(out, config, usage, source, index_name);
        out += ".bbb";
        break;
    case ColorModifier::OneMinusSourceBlue:
        out += "vec3(1.0) - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".bbb";
        break;
    default:
        out += "vec3(0.0)";
        LOG_CRITICAL(Render_OpenGL, "Unknown color modifier op {}", static_cast<u32>(modifier));
        break;
    }
    out += ")";
}

/// Writes the alpha component to use for the specified TEV stage alpha modifier
static void AppendAlphaModifier(std::string& out, const PicaFSConfig& config,
                                FragmentUsage& usage,
                                TevStageConfig::AlphaModifier modifier,
                                TevStageConfig::Source source, const std::string& index_name) {
    using AlphaModifier = TevStageConfig::AlphaModifier;
    out += "(";
    switch (modifier) {
    case AlphaModifier::SourceAlpha:
        AppendSource(out, config, usage, source, index_name);
        out += ".a";
        break;
    case AlphaModifier::OneMinusSourceAlpha:
        out += "1.0 - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".a";
        break;
    case AlphaModifier::SourceRed:
        AppendSource(out, config, usage, source, index_name);
        out += ".r";
        break;
    case AlphaModifier::OneMinusSourceRed:
        out += "1.0 - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".r";
        break;
    case AlphaModifier::SourceGreen:
        AppendSource(out, config, usage, source, index_name);
        out += ".g";
        break;
    case AlphaModifier::OneMinusSourceGreen:
        out += "1.0 - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".g";
        break;
    case AlphaModifier::SourceBlue:
        AppendSource(out, config, usage, source, index_name);
        out += ".b";
        break;
    case AlphaModifier::OneMinusSourceBlue:
        out += "1.0 - ";
        AppendSource(out, config, usage, source, index_name);
        out += ".b";
        break;
    default:
        out += "0.0";
        LOG_CRITICAL(Render_OpenGL, "Unknown alpha modifier op {}", static_cast<u32>(modifier));
        break;
    }
    out += ")";
}

/// Writes the combiner function for the color components for the specified TEV stage operation
static void AppendColorCombiner(std::string& out, TevStageConfig::Operation operation,
                                const std::array<std::string, 3>& results) {
    out += "clamp(";
    using Operation = TevStageConfig::Operation;
    switch (operation) {
    case Operation::Replace:
        out += results[0];
        break;
    case Operation::Modulate:
        out += fmt::format("{} * {}", results[0], results[1]);
        break;
    case Operation::Add:
        out += fmt::format("{} + {}", results[0], results[1]);
        break;
    case Operation::AddSigned:
        out += fmt::format("{} + {} - vec3(0.5)", results[0], results[1]);
        break;
    case Operation::Lerp:
        out +=
            fmt::format("{0} * {2} + {1} * (vec3(1.0) - {2})", results[0], results[1], results[2]);
        break;
    case Operation::Subtract:
        out += fmt::format("{} - {}", results[0], results[1]);
        break;
    case Operation::MultiplyThenAdd:
        out += fmt::format("{} * {} + {}", results[0], results[1], results[2]);
        break;
    case Operation::AddThenMultiply:
        out += fmt::format("min({} + {}, vec3(1.0)) * {}", results[0], results[1], results[2]);
        break;
    case Operation::Dot3_RGB:
    case Operation::Dot3_RGBA:
        out +=
            fmt::format("vec3(dot({} - vec3(0.5), {} - vec3(0.5)) * 4.0)", results[0], results[1]);
        break;
    default:
        out += "vec3(0.0)";
        LOG_CRITICAL(Render_OpenGL, "Unknown color combiner operation: {}",
                     static_cast<u32>(operation));
        break;
    }
    out += ", vec3(0.0), vec3(1.0))"; // Clamp result to 0.0, 1.0
}

/// Writes the combiner function for the alpha component for the specified TEV stage operation
static void AppendAlphaCombiner(std::string& out, TevStageConfig::Operation operation,
                                const std::array<std::string, 3>& results) {
    out += "clamp(";
    using Operation = TevStageConfig::Operation;
    switch (operation) {
    case Operation::Replace:
        out += results[0];
        break;
    case Operation::Modulate:
        out += fmt::format("{} * {}", results[0], results[1]);
        break;
    case Operation::Add:
        out += fmt::format("{} + {}", results[0], results[1]);
        break;
    case Operation::AddSigned:
        out += fmt::format("{} + {} - 0.5", results[0], results[1]);
        break;
    case Operation::Lerp:
        out += fmt::format("{0} * {2} + {1} * (1.0 - {2})", results[0], results[1], results[2]);
        break;
    case Operation::Subtract:
        out += fmt::format("{} - {}", results[0], results[1]);
        break;
    case Operation::MultiplyThenAdd:
        out += fmt::format("{} * {} + {}", results[0], results[1], results[2]);
        break;
    case Operation::AddThenMultiply:
        out += fmt::format("min({} + {}, 1.0) * {}", results[0], results[1], results[2]);
        break;
    default:
        out += "0.0";
        LOG_CRITICAL(Render_OpenGL, "Unknown alpha combiner operation: {}",
                     static_cast<u32>(operation));
        break;
    }
    out += ", 0.0, 1.0)";
}

/// Writes the if-statement condition used to evaluate alpha testing
static void AppendAlphaTestCondition(std::string& out, FramebufferRegs::CompareFunc func) {
    using CompareFunc = FramebufferRegs::CompareFunc;
    switch (func) {
    case CompareFunc::Never:
        out += "true";
        break;
    case CompareFunc::Always:
        out += "false";
        break;
    case CompareFunc::Equal:
    case CompareFunc::NotEqual:
    case CompareFunc::LessThan:
    case CompareFunc::LessThanOrEqual:
    case CompareFunc::GreaterThan:
    case CompareFunc::GreaterThanOrEqual: {
        static constexpr std::array op{"!=", "==", ">=", ">", "<=", "<"};
        const auto index = static_cast<u32>(func) - static_cast<u32>(CompareFunc::Equal);
        out += fmt::format("int(last_tex_env_out.a * 255.0) {} alphatest_ref", op[index]);
        break;
    }

    default:
        out += "false";
        LOG_CRITICAL(Render_OpenGL, "Unknown alpha test condition {}", static_cast<u32>(func));
        break;
    }
}

// Match the operands read by the emitted color and alpha expressions.
static unsigned TevOperandCount(TevStageConfig::Operation operation, bool alpha) {
    using Operation = TevStageConfig::Operation;
    switch (operation) {
    case Operation::Replace:
        return 1;
    case Operation::Modulate:
    case Operation::Add:
    case Operation::AddSigned:
    case Operation::Subtract:
        return 2;
    case Operation::Lerp:
    case Operation::MultiplyThenAdd:
    case Operation::AddThenMultiply:
        return 3;
    case Operation::Dot3_RGB:
    case Operation::Dot3_RGBA:
        return alpha ? 0 : 2;
    default:
        return 0;
    }
}

bool FragmentUsesLightingQuaternion(const Pica::Regs& regs) {
    if (regs.lighting.disable) {
        return false;
    }
    using Source = TevStageConfig::Source;
    const auto uses_lighting = [](const auto& inputs, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            if (inputs[i] == Source::PrimaryFragmentColor ||
                inputs[i] == Source::SecondaryFragmentColor) {
                return true;
            }
        }
        return false;
    };
    for (const auto& stage : regs.texturing.GetTevStages()) {
        if (IsPassThroughTevStage(stage)) {
            continue;
        }
        const std::array<Source, 3> color{stage.color_source1, stage.color_source2,
                                          stage.color_source3};
        const std::array<Source, 3> alpha{stage.alpha_source1, stage.alpha_source2,
                                          stage.alpha_source3};
        if (uses_lighting(color, TevOperandCount(stage.color_op, false)) ||
            (stage.color_op != TevStageConfig::Operation::Dot3_RGBA &&
             uses_lighting(alpha, TevOperandCount(stage.alpha_op, true)))) {
            return true;
        }
    }
    return false;
}

/// Writes the code to emulate the specified TEV stage
static std::size_t WriteTevStage(std::string& out, const PicaFSConfig& config,
                                 FragmentUsage& usage, u32 index) {
    const auto stage =
        static_cast<const TexturingRegs::TevStageConfig>(config.state.tev_stages[index]);
    if (!IsPassThroughTevStage(stage)) {
        std::string index_name = std::to_string(index);

        std::array<std::string, 3> color_results;
        const auto color_operands = TevOperandCount(stage.color_op, false);
        if (color_operands >= 1)
            AppendColorModifier(color_results[0], config, usage, stage.color_modifier1,
                                stage.color_source1, index_name);
        if (color_operands >= 2)
            AppendColorModifier(color_results[1], config, usage, stage.color_modifier2,
                                stage.color_source2, index_name);
        if (color_operands == 3)
            AppendColorModifier(color_results[2], config, usage, stage.color_modifier3,
                                stage.color_source3, index_name);

        // Round the output of each TEV stage to maintain the PICA's 8 bits of precision
        out += "vec3 color_output_" + index_name + " = byteround(";
        AppendColorCombiner(out, stage.color_op, color_results);
        out += ");\n";

        if (stage.color_op == TevStageConfig::Operation::Dot3_RGBA) {
            // result of Dot3_RGBA operation is also placed to the alpha component
            out += "float alpha_output_" + index_name + " = color_output_" + index_name + "[0];\n";
        } else {
            std::array<std::string, 3> alpha_results;
            const auto alpha_operands = TevOperandCount(stage.alpha_op, true);
            if (alpha_operands >= 1)
                AppendAlphaModifier(alpha_results[0], config, usage, stage.alpha_modifier1,
                                    stage.alpha_source1, index_name);
            if (alpha_operands >= 2)
                AppendAlphaModifier(alpha_results[1], config, usage, stage.alpha_modifier2,
                                    stage.alpha_source2, index_name);
            if (alpha_operands == 3)
                AppendAlphaModifier(alpha_results[2], config, usage, stage.alpha_modifier3,
                                    stage.alpha_source3, index_name);

            out += "float alpha_output_" + index_name + " = byteround(";
            AppendAlphaCombiner(out, stage.alpha_op, alpha_results);
            out += ");\n";
        }

        u32 color_scale = stage.GetColorMultiplier();
        u32 alpha_scale = stage.GetAlphaMultiplier();
        if (color_scale == 1 && alpha_scale == 1) {
            out += "last_tex_env_out = clamp(vec4(color_output_" + index_name + ", alpha_output_" +
                   index_name + "), vec4(0.0), vec4(1.0));\n";
        } else {
            out += "last_tex_env_out = clamp(vec4(color_output_" + index_name + " * " +
                   std::to_string(color_scale) + ".0, alpha_output_" + index_name +
                   " * " + std::to_string(alpha_scale) +
                   ".0), vec4(0.0), vec4(1.0));\n";
        }
    }

    const auto buffer_updates_start = out.size();
    out += "combiner_buffer = next_combiner_buffer;\n";

    if (config.TevStageUpdatesCombinerBufferColor(index))
        out += "next_combiner_buffer.rgb = last_tex_env_out.rgb;\n";

    if (config.TevStageUpdatesCombinerBufferAlpha(index))
        out += "next_combiner_buffer.a = last_tex_env_out.a;\n";

    out += "\n";
    return buffer_updates_start;
}

/// Writes the code to emulate fragment lighting
static void WriteLighting(std::string& out, const PicaFSConfig& config, FragmentUsage& usage) {
    const auto& lighting = config.state.lighting;

    // Define lighting globals
    out += "\nvec4 diffuse_sum = vec4(0.0, 0.0, 0.0, 1.0);\n"
           "vec4 specular_sum = vec4(0.0, 0.0, 0.0, 1.0);\n"
           "vec3 light_vector = vec3(0.0);\n"
           "vec3 refl_value = vec3(0.0);\n"
           "vec3 spot_dir = vec3(0.0);\n"
           "vec3 half_vector = vec3(0.0);\n"
           "float dot_product = 0.0;\n"
           "float clamp_highlights = 1.0;\n"
           "float geo_factor = 1.0;\n";

    // Compute fragment normals and tangents
    const auto Perturbation = [&] {
        return fmt::format("2.0 * ({}).rgb - 1.0",
                           SampleTexture(config, usage, lighting.bump_selector));
    };
    if (lighting.bump_mode == LightingRegs::LightingBumpMode::NormalMap) {
        // Bump mapping is enabled using a normal map
        out += fmt::format("vec3 surface_normal = {};\n", Perturbation());

        // Recompute Z-component of perturbation if 'renorm' is enabled, this provides a higher
        // precision result
        if (lighting.bump_renorm) {
            constexpr std::string_view val =
                "(1.0 - (surface_normal.x*surface_normal.x + surface_normal.y*surface_normal.y))";
            out += fmt::format("surface_normal.z = sqrt(max({}, 0.0));\n", val);
        }

        // The tangent vector is not perturbed by the normal map and is just a unit vector.
        out += "vec3 surface_tangent = vec3(1.0, 0.0, 0.0);\n";
    } else if (lighting.bump_mode == LightingRegs::LightingBumpMode::TangentMap) {
        // Bump mapping is enabled using a tangent map
        out += fmt::format("vec3 surface_tangent = {};\n", Perturbation());
        // Mathematically, recomputing Z-component of the tangent vector won't affect the relevant
        // computation below, which is also confirmed on 3DS. So we don't bother recomputing here
        // even if 'renorm' is enabled.

        // The normal vector is not perturbed by the tangent map and is just a unit vector.
        out += "vec3 surface_normal = vec3(0.0, 0.0, 1.0);\n";
    } else {
        // No bump mapping - surface local normal and tangent are just unit vectors
        out += "vec3 surface_normal = vec3(0.0, 0.0, 1.0);\n"
               "vec3 surface_tangent = vec3(1.0, 0.0, 0.0);\n";
    }

    // Rotate the surface-local normal by the interpolated normal quaternion to convert it to
    // eyespace.
    out += "vec4 normalized_normquat = normalize(normquat);\n"
           "vec3 normal = quaternion_rotate(normalized_normquat, surface_normal);\n"
           "vec3 tangent = quaternion_rotate(normalized_normquat, surface_tangent);\n";

    if (lighting.enable_shadow) {
        std::string shadow_texture = SampleTexture(config, usage, lighting.shadow_selector);
        if (lighting.shadow_invert) {
            out += fmt::format("vec4 shadow = vec4(1.0) - {};\n", shadow_texture);
        } else {
            out += fmt::format("vec4 shadow = {};\n", shadow_texture);
        }
    } else {
        out += "vec4 shadow = vec4(1.0);\n";
    }

    // Samples the specified lookup table for specular lighting
    auto GetLutValue = [&lighting](LightingRegs::LightingSampler sampler, unsigned light_num,
                                   LightingRegs::LightingLutInput input, bool abs) {
        std::string index;
        switch (input) {
        case LightingRegs::LightingLutInput::NH:
            index = "dot(normal, normalize(half_vector))";
            break;

        case LightingRegs::LightingLutInput::VH:
            index = "dot(normalize(view), normalize(half_vector))";
            break;

        case LightingRegs::LightingLutInput::NV:
            index = "dot(normal, normalize(view))";
            break;

        case LightingRegs::LightingLutInput::LN:
            index = "dot(light_vector, normal)";
            break;

        case LightingRegs::LightingLutInput::SP:
            index = "dot(light_vector, spot_dir)";
            break;

        case LightingRegs::LightingLutInput::CP:
            // CP input is only available with configuration 7
            if (lighting.config == LightingRegs::LightingConfig::Config7) {
                // Note: even if the normal vector is modified by normal map, which is not the
                // normal of the tangent plane anymore, the half angle vector is still projected
                // using the modified normal vector.
                constexpr std::string_view half_angle_proj =
                    "normalize(half_vector) - normal * dot(normal, normalize(half_vector))";
                // Note: the half angle vector projection is confirmed not normalized before the dot
                // product. The result is in fact not cos(phi) as the name suggested.
                index = fmt::format("dot({}, tangent)", half_angle_proj);
            } else {
                index = "0.0";
            }
            break;

        default:
            LOG_CRITICAL(HW_GPU, "Unknown lighting LUT input {}", (int)input);
            UNIMPLEMENTED();
            index = "0.0";
            break;
        }

        std::string sampler_string = std::to_string(static_cast<unsigned>(sampler));

        if (abs) {
            // LUT index is in the range of (0.0, 1.0)
            index = lighting.light[light_num].two_sided_diffuse ? "abs(" + index + ")"
                                                                : "max(" + index + ", 0.0)";
            return "LookupLightingLUTUnsigned(" + sampler_string + ", " + index + ")";
        } else {
            // LUT index is in the range of (-1.0, 1.0)
            return "LookupLightingLUTSigned(" + sampler_string + ", " + index + ")";
        }
    };

    // Write the code to emulate each enabled light
    for (unsigned light_index = 0; light_index < lighting.src_num; ++light_index) {
        const auto& light_config = lighting.light[light_index];
        std::string light_src = "light_src[" + std::to_string(light_config.num) + "]";

        // Compute light vector (directional or positional)
        if (light_config.directional)
            out += "light_vector = normalize(" + light_src + ".position);\n";
        else
            out += "light_vector = normalize(" + light_src + ".position + view);\n";

        out += "spot_dir = " + light_src + ".spot_direction;\n";
        out += "half_vector = normalize(view) + light_vector;\n";

        // Compute dot product of light_vector and normal, adjust if lighting is one-sided or
        // two-sided
        out += std::string("dot_product = ") + (light_config.two_sided_diffuse
                                                    ? "abs(dot(light_vector, normal));\n"
                                                    : "max(dot(light_vector, normal), 0.0);\n");

        // If enabled, clamp specular component if lighting result is zero
        if (lighting.clamp_highlights) {
            out += "clamp_highlights = sign(dot_product);\n";
        }

        // If enabled, compute spot light attenuation value
        std::string spot_atten = "1.0";
        if (light_config.spot_atten_enable &&
            LightingRegs::IsLightingSamplerSupported(
                lighting.config, LightingRegs::LightingSampler::SpotlightAttenuation)) {
            const std::string value =
                GetLutValue(LightingRegs::SpotlightAttenuationSampler(light_config.num),
                            light_config.num, lighting.lut_sp.type, lighting.lut_sp.abs_input);
            spot_atten = "(lut_scale_sp * " + value + ")";
        }

        // If enabled, compute distance attenuation value
        std::string dist_atten;
        if (light_config.dist_atten_enable) {
            std::string index = "clamp(" + light_src + ".dist_atten_scale * length(-view - " +
                                light_src + ".position) + " + light_src +
                                ".dist_atten_bias, 0.0, 1.0)";
            auto sampler = LightingRegs::DistanceAttenuationSampler(light_config.num);
            dist_atten = "LookupLightingLUTUnsigned(" +
                         std::to_string(static_cast<unsigned>(sampler)) + "," + index + ") * ";
        }

        if (light_config.geometric_factor_0 || light_config.geometric_factor_1) {
            out += "geo_factor = dot(half_vector, half_vector);\n"
                   "geo_factor = geo_factor == 0.0 ? 0.0 : min("
                   "dot_product / geo_factor, 1.0);\n";
        }

        // Specular 0 component
        std::string d0_lut_value;
        if (lighting.lut_d0.enable &&
            LightingRegs::IsLightingSamplerSupported(
                lighting.config, LightingRegs::LightingSampler::Distribution0)) {
            // Lookup specular "distribution 0" LUT value
            const std::string value =
                GetLutValue(LightingRegs::LightingSampler::Distribution0, light_config.num,
                            lighting.lut_d0.type, lighting.lut_d0.abs_input);
            d0_lut_value = "(lut_scale_d0 * " + value + ") * ";
        }
        std::string specular_0 = "(" + d0_lut_value + light_src + ".specular_0)";
        if (light_config.geometric_factor_0) {
            specular_0 = "(" + specular_0 + " * geo_factor)";
        }

        // If enabled, lookup ReflectRed value, otherwise, 1.0 is used
        bool use_refl_value = false;
        if (lighting.lut_rr.enable &&
            LightingRegs::IsLightingSamplerSupported(lighting.config,
                                                     LightingRegs::LightingSampler::ReflectRed)) {
            std::string value =
                GetLutValue(LightingRegs::LightingSampler::ReflectRed, light_config.num,
                            lighting.lut_rr.type, lighting.lut_rr.abs_input);
            value = "(lut_scale_rr * " + value + ")";
            out += "refl_value.r = " + value + ";\n";
            use_refl_value = true;
        } else {
            out += "refl_value.r = 1.0;\n";
        }

        // If enabled, lookup ReflectGreen value, otherwise, ReflectRed value is used
        if (lighting.lut_rg.enable &&
            LightingRegs::IsLightingSamplerSupported(lighting.config,
                                                     LightingRegs::LightingSampler::ReflectGreen)) {
            std::string value =
                GetLutValue(LightingRegs::LightingSampler::ReflectGreen, light_config.num,
                            lighting.lut_rg.type, lighting.lut_rg.abs_input);
            value = "(lut_scale_rg * " + value + ")";
            out += "refl_value.g = " + value + ";\n";
            use_refl_value = true;
        } else {
            out += "refl_value.g = refl_value.r;\n";
        }

        // If enabled, lookup ReflectBlue value, otherwise, ReflectRed value is used
        if (lighting.lut_rb.enable &&
            LightingRegs::IsLightingSamplerSupported(lighting.config,
                                                     LightingRegs::LightingSampler::ReflectBlue)) {
            std::string value =
                GetLutValue(LightingRegs::LightingSampler::ReflectBlue, light_config.num,
                            lighting.lut_rb.type, lighting.lut_rb.abs_input);
            value = "(lut_scale_rb * " + value + ")";
            out += "refl_value.b = " + value + ";\n";
            use_refl_value = true;
        } else {
            out += "refl_value.b = refl_value.r;\n";
        }

        // Specular 1 component
        std::string d1_lut_value;
        if (lighting.lut_d1.enable &&
            LightingRegs::IsLightingSamplerSupported(
                lighting.config, LightingRegs::LightingSampler::Distribution1)) {
            // Lookup specular "distribution 1" LUT value
            std::string value =
                GetLutValue(LightingRegs::LightingSampler::Distribution1, light_config.num,
                            lighting.lut_d1.type, lighting.lut_d1.abs_input);
            d1_lut_value = "(lut_scale_d1 * " + value + ") * ";
        }
        std::string refl_value = use_refl_value ? "refl_value * " : "";
        std::string specular_1 = "(" + d1_lut_value + refl_value + light_src + ".specular_1)";
        if (light_config.geometric_factor_1) {
            specular_1 = "(" + specular_1 + " * geo_factor)";
        }

        // Fresnel
        // Note: only the last entry in the light slots applies the Fresnel factor
        if (light_index == lighting.src_num - 1 && lighting.lut_fr.enable &&
            LightingRegs::IsLightingSamplerSupported(lighting.config,
                                                     LightingRegs::LightingSampler::Fresnel)) {
            // Lookup fresnel LUT value
            std::string value =
                GetLutValue(LightingRegs::LightingSampler::Fresnel, light_config.num,
                            lighting.lut_fr.type, lighting.lut_fr.abs_input);
            value = "(lut_scale_fr * " + value + ")";

            // Enabled for diffuse lighting alpha component
            if (lighting.enable_primary_alpha) {
                out += fmt::format("diffuse_sum.a = {};\n", value);
            }

            // Enabled for the specular lighting alpha component
            if (lighting.enable_secondary_alpha) {
                out += fmt::format("specular_sum.a = {};\n", value);
            }
        }

        bool shadow_primary_enable = lighting.shadow_primary && light_config.shadow_enable;
        bool shadow_secondary_enable = lighting.shadow_secondary && light_config.shadow_enable;
        std::string shadow_primary = shadow_primary_enable ? " * shadow.rgb" : "";
        std::string shadow_secondary = shadow_secondary_enable ? " * shadow.rgb" : "";

        // Compute primary fragment color (diffuse lighting) function
        out += "diffuse_sum.rgb += ((" + light_src + ".diffuse * dot_product) + " + light_src +
               ".ambient) * " + dist_atten + spot_atten + shadow_primary + ";\n";

        // Compute secondary fragment color (specular lighting) function
        out += "specular_sum.rgb += (" + specular_0 + " + " + specular_1 +
               ") * clamp_highlights * " + dist_atten + spot_atten + shadow_secondary + ";\n";
    }

    // Apply shadow attenuation to alpha components if enabled
    if (lighting.shadow_alpha) {
        if (lighting.enable_primary_alpha) {
            out += "diffuse_sum.a *= shadow.a;\n";
        }
        if (lighting.enable_secondary_alpha) {
            out += "specular_sum.a *= shadow.a;\n";
        }
    }

    // Sum final lighting result
    out += "diffuse_sum.rgb += lighting_global_ambient;\n"
           "primary_fragment_color = clamp(diffuse_sum, vec4(0.0), vec4(1.0));\n"
           "secondary_fragment_color = clamp(specular_sum, vec4(0.0), vec4(1.0));\n\n";
}

using ProcTexClamp = TexturingRegs::ProcTexClamp;
using ProcTexShift = TexturingRegs::ProcTexShift;
using ProcTexCombiner = TexturingRegs::ProcTexCombiner;
using ProcTexFilter = TexturingRegs::ProcTexFilter;

void AppendProcTexShiftOffset(std::string& out, std::string_view v, ProcTexShift mode,
                              ProcTexClamp clamp_mode) {
    const std::string_view offset = (clamp_mode == ProcTexClamp::MirroredRepeat) ? "1.0" : "0.5";
    switch (mode) {
    case ProcTexShift::None:
        out += "0.0";
        break;
    case ProcTexShift::Odd:
        out += fmt::format("{} * float((int({}) / 2) % 2)", offset, v);
        break;
    case ProcTexShift::Even:
        out += fmt::format("{} * float(((int({}) + 1) / 2) % 2)", offset, v);
        break;
    default:
        LOG_CRITICAL(HW_GPU, "Unknown shift mode {}", static_cast<u32>(mode));
        out += "0.0";
        break;
    }
}

static void AppendProcTexClamp(std::string& out, const std::string& var, ProcTexClamp mode) {
    switch (mode) {
    case ProcTexClamp::ToZero:
        out += fmt::format("{0} = mix({0}, 0.0, {0} > 1.0);\n", var);
        break;
    case ProcTexClamp::ToEdge:
        out += fmt::format("{0} = min({0}, 1.0);\n", var);
        break;
    case ProcTexClamp::SymmetricalRepeat:
        out += fmt::format("{0} = fract({0});\n", var);
        break;
    case ProcTexClamp::MirroredRepeat: {
        out += fmt::format("{0} = mix(1.0 - fract({0}), fract({0}), int({0}) % 2 == 0);\n", var);
        break;
    }
    case ProcTexClamp::Pulse:
        out += fmt::format("{0} = mix(0.0, 1.0, {0} > 0.5);\n", var);
        break;
    default:
        LOG_CRITICAL(HW_GPU, "Unknown clamp mode {}", static_cast<u32>(mode));
        out += fmt::format("{0} = min({0}, 1.0);\n", var);
        break;
    }
}

static void AppendProcTexCombineAndMap(std::string& out, ProcTexCombiner combiner,
                                       const std::string& offset) {
    std::string combined;
    switch (combiner) {
    case ProcTexCombiner::U:
        combined = "u";
        break;
    case ProcTexCombiner::U2:
        combined = "(u * u)";
        break;
    case TexturingRegs::ProcTexCombiner::V:
        combined = "v";
        break;
    case TexturingRegs::ProcTexCombiner::V2:
        combined = "(v * v)";
        break;
    case TexturingRegs::ProcTexCombiner::Add:
        combined = "((u + v) * 0.5)";
        break;
    case TexturingRegs::ProcTexCombiner::Add2:
        combined = "((u * u + v * v) * 0.5)";
        break;
    case TexturingRegs::ProcTexCombiner::SqrtAdd2:
        combined = "min(sqrt(u * u + v * v), 1.0)";
        break;
    case TexturingRegs::ProcTexCombiner::Min:
        combined = "min(u, v)";
        break;
    case TexturingRegs::ProcTexCombiner::Max:
        combined = "max(u, v)";
        break;
    case TexturingRegs::ProcTexCombiner::RMax:
        combined = "min(((u + v) * 0.5 + sqrt(u * u + v * v)) * 0.5, 1.0)";
        break;
    default:
        LOG_CRITICAL(HW_GPU, "Unknown combiner {}", static_cast<u32>(combiner));
        combined = "0.0";
        break;
    }
    out += fmt::format("ProcTexLookupLUT({}, {})", offset, combined);
}

static void AppendProcTexSampler(std::string& out, const PicaFSConfig& config) {
    // LUT sampling uitlity
    // For NoiseLUT/ColorMap/AlphaMap, coord=0.0 is lut[0], coord=127.0/128.0 is lut[127] and
    // coord=1.0 is lut[127]+lut_diff[127]. For other indices, the result is interpolated using
    // value entries and difference entries.
    out += R"(
float ProcTexLookupLUT(int offset, float coord) {
    coord *= 128.0;
    float index_i = clamp(floor(coord), 0.0, 127.0);
    float index_f = coord - index_i; // fract() cannot be used here because 128.0 needs to be
                                     // extracted as index_i = 127.0 and index_f = 1.0
    vec2 entry = texelFetch(texture_buffer_lut_rg, int(index_i) + offset).rg;
    return clamp(entry.r + entry.g * index_f, 0.0, 1.0);
}
    )";

    // Noise utility
    if (config.state.proctex.noise_enable) {
        // See swrasterizer/proctex.cpp for more information about these functions
        out += R"(
int ProcTexNoiseRand1D(int v) {
    const int table[] = int[](0,4,10,8,4,9,7,12,5,15,13,14,11,15,2,11);
    return ((v % 9 + 2) * 3 & 0xF) ^ table[(v / 9) & 0xF];
}

float ProcTexNoiseRand2D(vec2 point) {
    const int table[] = int[](10,2,15,8,0,7,4,5,5,13,2,6,13,9,3,14);
    int u2 = ProcTexNoiseRand1D(int(point.x));
    int v2 = ProcTexNoiseRand1D(int(point.y));
    v2 += ((u2 & 3) == 1) ? 4 : 0;
    v2 ^= (u2 & 1) * 6;
    v2 += 10 + u2;
    v2 &= 0xF;
    v2 ^= table[u2];
    return -1.0 + float(v2) * (2.0 / 15.0);
}

float ProcTexNoiseCoef(vec2 x) {
    vec2 grid  = 9.0 * proctex_noise_f * abs(x + proctex_noise_p);
    vec2 point = floor(grid);
    vec2 frac  = grid - point;

    float g0 = ProcTexNoiseRand2D(point) * (frac.x + frac.y);
    float g1 = ProcTexNoiseRand2D(point + vec2(1.0, 0.0)) * (frac.x + frac.y - 1.0);
    float g2 = ProcTexNoiseRand2D(point + vec2(0.0, 1.0)) * (frac.x + frac.y - 1.0);
    float g3 = ProcTexNoiseRand2D(point + vec2(1.0, 1.0)) * (frac.x + frac.y - 2.0);

    float x_noise = ProcTexLookupLUT(proctex_noise_lut_offset, frac.x);
    float y_noise = ProcTexLookupLUT(proctex_noise_lut_offset, frac.y);
    float x0 = mix(g0, g1, x_noise);
    float x1 = mix(g2, g3, x_noise);
    return mix(x0, x1, y_noise);
}
        )";
    }

    out += "vec4 SampleProcTexColor(float lut_coord, int level) {\n";
    out += fmt::format("int lut_width = {} >> level;\n", config.state.proctex.lut_width);
    // Offsets for level 4-7 seem to be hardcoded
    out += fmt::format("int lut_offsets[8] = int[]({}, {}, {}, {}, 0xF0, 0xF8, 0xFC, 0xFE);\n",
                       config.state.proctex.lut_offset0, config.state.proctex.lut_offset1,
                       config.state.proctex.lut_offset2, config.state.proctex.lut_offset3);
    out += "int lut_offset = lut_offsets[level];\n";
    // For the color lut, coord=0.0 is lut[offset] and coord=1.0 is lut[offset+width-1]
    out += "lut_coord *= float(lut_width - 1);\n";

    switch (config.state.proctex.lut_filter) {
    case ProcTexFilter::Linear:
    case ProcTexFilter::LinearMipmapLinear:
    case ProcTexFilter::LinearMipmapNearest:
        out += "int lut_index_i = int(lut_coord) + lut_offset;\n";
        out += "float lut_index_f = fract(lut_coord);\n";
        out += "return texelFetch(texture_buffer_lut_rgba, lut_index_i + "
               "proctex_lut_offset) + "
               "lut_index_f * "
               "texelFetch(texture_buffer_lut_rgba, lut_index_i + proctex_diff_lut_offset);\n";
        break;
    case ProcTexFilter::Nearest:
    case ProcTexFilter::NearestMipmapLinear:
    case ProcTexFilter::NearestMipmapNearest:
        out += "lut_coord += float(lut_offset);\n";
        out += "return texelFetch(texture_buffer_lut_rgba, int(round(lut_coord)) + "
               "proctex_lut_offset);\n";
        break;
    }

    out += "}\n";

    out += "vec4 ProcTex() {\n";
    if (config.state.proctex.coord < 3) {
        out += fmt::format("vec2 uv = abs(texcoord{});\n", config.state.proctex.coord);
    } else {
        LOG_CRITICAL(Render_OpenGL, "Unexpected proctex.coord >= 3");
        out += "vec2 uv = abs(texcoord0);\n";
    }

    if (config.state.proctex.lut_filter > ProcTexFilter::Linear) {
        // This LOD formula is the same as the LOD upper limit defined in OpenGL.
        // f(x, y) <= m_u + m_v + m_w
        // (See OpenGL 4.6 spec, 8.14.1 - Scale Factor and Level-of-Detail)
        // Note: this is different from the one normal 2D textures use.
        out += "vec2 duv = max(abs(dFdx(uv)), abs(dFdy(uv)));\n";
        // unlike normal texture, the bias is inside the log2
        out += "float lod = log2(abs(float(" + std::to_string(config.state.proctex.lut_width) +
               ") * proctex_bias) * (duv.x + duv.y));\n";
        out += "if (proctex_bias == 0.0) lod = 0.0;\n";
        out += "lod = clamp(lod, " +
               std::to_string(std::max<float>(0.0f, config.state.proctex.lod_min)) + ", " +
               std::to_string(std::min<float>(7.0f, config.state.proctex.lod_max)) + ");\n";
    }

    // Get shift offset before noise generation
    out += "float u_shift = ";
    AppendProcTexShiftOffset(out, "uv.y", config.state.proctex.u_shift,
                             config.state.proctex.u_clamp);
    out += ";\n";
    out += "float v_shift = ";
    AppendProcTexShiftOffset(out, "uv.x", config.state.proctex.v_shift,
                             config.state.proctex.v_clamp);
    out += ";\n";

    // Generate noise
    if (config.state.proctex.noise_enable) {
        out += "uv += proctex_noise_a * ProcTexNoiseCoef(uv);\n"
               "uv = abs(uv);\n";
    }

    // Shift
    out += "float u = uv.x + u_shift;\n"
           "float v = uv.y + v_shift;\n";

    // Clamp
    AppendProcTexClamp(out, "u", config.state.proctex.u_clamp);
    AppendProcTexClamp(out, "v", config.state.proctex.v_clamp);

    // Combine and map
    out += "float lut_coord = ";
    AppendProcTexCombineAndMap(out, config.state.proctex.color_combiner,
                               "proctex_color_map_offset");
    out += ";\n";

    switch (config.state.proctex.lut_filter) {
    case ProcTexFilter::Linear:
    case ProcTexFilter::Nearest:
        out += "vec4 final_color = SampleProcTexColor(lut_coord, 0);\n";
        break;
    case ProcTexFilter::NearestMipmapNearest:
    case ProcTexFilter::LinearMipmapNearest:
        out += "vec4 final_color = SampleProcTexColor(lut_coord, int(round(lod)));\n";
        break;
    case ProcTexFilter::NearestMipmapLinear:
    case ProcTexFilter::LinearMipmapLinear:
        out += "int lod_i = int(lod);\n"
               "float lod_f = fract(lod);\n"
               "vec4 final_color = mix(SampleProcTexColor(lut_coord, lod_i), "
               "SampleProcTexColor(lut_coord, lod_i + 1), lod_f);\n";
        break;
    }

    if (config.state.proctex.separate_alpha) {
        // Note: in separate alpha mode, the alpha channel skips the color LUT look up stage. It
        // uses the output of CombineAndMap directly instead.
        out += "float final_alpha = ";
        AppendProcTexCombineAndMap(out, config.state.proctex.alpha_combiner,
                                   "proctex_alpha_map_offset");
        out += ";\n";
        out += "return vec4(final_color.xyz, final_alpha);\n}\n";
    } else {
        out += "return final_color;\n}\n";
    }
}

static void AppendProcLogicOp(std::string& out, FramebufferRegs::LogicOp logic_op) {
    constexpr std::array<const char*, 16> logicOps{{
        "new_color = ivec3(0, 0, 0);\n",           // CLEAR
        "new_color = new_color & old_color;\n",    // AND
        "new_color = new_color & (~old_color);\n", // AND_REVERSE
        "\n",                                      // COPY
        "new_color = ivec3(255, 255, 255);\n",     // SET
        "new_color = ~new_color;\n",               // COPY_INVERTED
        "new_color = old_color;\n",                // NOOP
        "new_color = ~old_color;\n",               // INVERT
        "new_color = ~(new_color & old_color);\n", // NAND
        "new_color = new_color | old_color;\n",    // OR
        "new_color = ~(new_color | old_color);\n", // NOR
        "new_color = new_color ^ old_color;\n",    // XOR
        "new_color = ~(new_color ^ old_color);\n", // EQUIV
        "new_color = (~new_color) & old_color;\n", // AND_INVERTED
        "new_color = new_color | (~old_color);\n", // OR_REVERSE
        "new_color = (~new_color) | old_color;\n", // OR_INVERTED
    }};
    out += "ivec3 old_color = ivec3(initial_color.rgb * 255.0);\n";
    out += "ivec3 new_color = ivec3(last_tex_env_out.rgb * 255.0);\n";
    out += logicOps[static_cast<u32>(logic_op)];
    out += "color = vec4(vec3(new_color & 255) * (1.0 / 255.0), byteround(last_tex_env_out.a));\n";
}

static void AppendShadowRendering(std::string& out, const PicaFSConfig& config) {
    out += R"(
uvec2 DecodeShadow(uint pixel) {
    return uvec2(pixel >> 8, pixel & 255u);
}

uint EncodeShadow(uvec2 pixel) {
    return (pixel.x << 8) | pixel.y;
}

float CompareShadow(uint pixel, uint z) {
    uvec2 p = DecodeShadow(pixel);
    return mix(float(p.y) * (1.0 / 255.0), 0.0, p.x <= z);
}

float SampleShadow2D(ivec2 uv, uint z) {
    if (any(bvec4( lessThan(uv, ivec2(0)), greaterThanEqual(uv, imageSize(shadow_texture_px)) )))
        return 1.0;
    return CompareShadow(imageLoad(shadow_texture_px, uv).x, z);
}

float mix2(vec4 s, vec2 a) {
    vec2 t = mix(s.xy, s.zw, a.yy);
    return mix(t.x, t.y, a.x);
}

vec4 shadowTexture(vec2 uv, float w) {
)";
    if (!config.state.shadow_texture_orthographic) {
        out += "uv /= w;";
    }
    out +=
        "uint z = uint(max(0, int(min(abs(w), 1.0) * (exp2(24.0) - 1.0)) - shadow_texture_bias));";
    out += R"(
    vec2 coord = vec2(imageSize(shadow_texture_px)) * uv - vec2(0.5);
    vec2 coord_floor = floor(coord);
    vec2 f = coord - coord_floor;
    ivec2 i = ivec2(coord_floor);
    vec4 s = vec4(
        SampleShadow2D(i              , z),
        SampleShadow2D(i + ivec2(1, 0), z),
        SampleShadow2D(i + ivec2(0, 1), z),
        SampleShadow2D(i + ivec2(1, 1), z));
    return vec4(mix2(s, f));
}

vec4 shadowTextureCube(vec2 uv, float w) {
    ivec2 size = imageSize(shadow_texture_px);
    vec3 c = vec3(uv, w);
    vec3 a = abs(c);
    if (a.x > a.y && a.x > a.z) {
        w = a.x;
        uv = -c.zy;
        if (c.x < 0.0) uv.x = -uv.x;
    } else if (a.y > a.z) {
        w = a.y;
        uv = c.xz;
        if (c.y < 0.0) uv.y = -uv.y;
    } else {
        w = a.z;
        uv = -c.xy;
        if (c.z > 0.0) uv.x = -uv.x;
    }
)";
    out += "uint z = uint(max(0, int(min(w, 1.0) * (exp2(24.0) - 1.0)) - shadow_texture_bias));";
    out += R"(
    vec2 coord = vec2(size) * (uv / w * vec2(0.5) + vec2(0.5)) - vec2(0.5);
    vec2 coord_floor = floor(coord);
    vec2 f = coord - coord_floor;
    ivec2 i00 = ivec2(coord_floor);
    ivec2 i10 = i00 + ivec2(1, 0);
    ivec2 i01 = i00 + ivec2(0, 1);
    ivec2 i11 = i00 + ivec2(1, 1);
    ivec2 cmin = ivec2(0), cmax = size - ivec2(1, 1);
    i00 = clamp(i00, cmin, cmax);
    i10 = clamp(i10, cmin, cmax);
    i01 = clamp(i01, cmin, cmax);
    i11 = clamp(i11, cmin, cmax);
    uvec4 pixels;
    // This part should have been refactored into functions,
    // but many drivers don't like passing uimage2D as parameters
    if (a.x > a.y && a.x > a.z) {
        if (c.x > 0.0)
            pixels = uvec4(
                imageLoad(shadow_texture_px, i00).r,
                imageLoad(shadow_texture_px, i10).r,
                imageLoad(shadow_texture_px, i01).r,
                imageLoad(shadow_texture_px, i11).r);
        else
            pixels = uvec4(
                imageLoad(shadow_texture_nx, i00).r,
                imageLoad(shadow_texture_nx, i10).r,
                imageLoad(shadow_texture_nx, i01).r,
                imageLoad(shadow_texture_nx, i11).r);
    } else if (a.y > a.z) {
        if (c.y > 0.0)
            pixels = uvec4(
                imageLoad(shadow_texture_py, i00).r,
                imageLoad(shadow_texture_py, i10).r,
                imageLoad(shadow_texture_py, i01).r,
                imageLoad(shadow_texture_py, i11).r);
        else
            pixels = uvec4(
                imageLoad(shadow_texture_ny, i00).r,
                imageLoad(shadow_texture_ny, i10).r,
                imageLoad(shadow_texture_ny, i01).r,
                imageLoad(shadow_texture_ny, i11).r);
    } else {
        if (c.z > 0.0)
            pixels = uvec4(
                imageLoad(shadow_texture_pz, i00).r,
                imageLoad(shadow_texture_pz, i10).r,
                imageLoad(shadow_texture_pz, i01).r,
                imageLoad(shadow_texture_pz, i11).r);
        else
            pixels = uvec4(
                imageLoad(shadow_texture_nz, i00).r,
                imageLoad(shadow_texture_nz, i10).r,
                imageLoad(shadow_texture_nz, i01).r,
                imageLoad(shadow_texture_nz, i11).r);
    }
    vec4 s = vec4(
        CompareShadow(pixels.x, z),
        CompareShadow(pixels.y, z),
        CompareShadow(pixels.z, z),
        CompareShadow(pixels.w, z));
    return vec4(mix2(s, f));
}
)";
}

std::string GenerateFragmentShader(const PicaFSConfig& config, bool separable_shader) {
    return GenerateFragmentShader(config, separable_shader,
                                  {.gles = GLES,
                                   .allow_shadow = AllowShadow,
                                   .elide_dead_combiner_buffer = GLES,
                                   .elide_noop_color = NoOpColor::Enabled()});
}

std::string GenerateFragmentShader(const PicaFSConfig& config, bool separable_shader,
                                   PicaFragmentShaderTarget target) {
    const auto& state = config.state;
    if (state.native_nearest_borrow_tex0) {
#ifdef CARA_MAC_ATLAS_PIPELINE
        if (target.gles || state.texture0_type != TexturingRegs::TextureConfig::Texture2D) {
            throw std::invalid_argument("invalid native nearest borrow shader key");
        }
#else
        throw std::invalid_argument("native nearest borrow is unavailable on this backend");
#endif
    }
    std::string out;
    bool shadow_rendering = false;
    bool shader_logic_ops = false;

    if (separable_shader && !target.gles) {
        out += "#extension GL_ARB_separate_shader_objects : enable\n";
    }

    if (target.gles) {
        /*if (state.logic_op != FramebufferRegs::LogicOp::Copy) {
            if (GLAD_GL_EXT_shader_framebuffer_fetch) {
                out += "#extension GL_EXT_shader_framebuffer_fetch : enable\n"
                       "#define FB_FETCH_VALUE color\n"
                       "#define FRAGMENT_INOUT inout\n";
                shader_logic_ops = true;
            } else if (GLAD_GL_ARM_shader_framebuffer_fetch) {
                out += "#extension GL_ARM_shader_framebuffer_fetch : enable\n"
                       "#define FB_FETCH_VALUE gl_LastFragColorARM\n"
                       "#define FRAGMENT_INOUT out\n";
                shader_logic_ops = true;
            }
        }*/
        if (target.allow_shadow && state.shadow_rendering) {
            shadow_rendering = true;
        }
        out += fragment_shader_precision_OES;
    } else {
        out += R"(
#extension GL_ARB_shader_image_load_store : enable
#extension GL_ARB_shader_image_size : enable
)";
    }

    out += GetVertexInterfaceDeclaration(false, separable_shader, {}, target.gles);
    out += R"(
#ifndef CARA_GLES
in vec4 gl_FragCoord;
#endif // CARA_GLES
)";

    if (shader_logic_ops) {
        out += "FRAGMENT_INOUT vec4 color;\n";
    } else {
        out += "out vec4 color;\n";
    }

    out += R"(
uniform sampler2D tex0;
uniform sampler2D tex1;
uniform sampler2D tex2;
uniform samplerCube tex_cube;
uniform samplerBuffer texture_buffer_lut_lf;
uniform samplerBuffer texture_buffer_lut_rg;
uniform samplerBuffer texture_buffer_lut_rgba;
)";

    if (shadow_rendering) {
        out += R"(
layout(r32ui) uniform readonly uimage2D shadow_texture_px;
layout(r32ui) uniform readonly uimage2D shadow_texture_nx;
layout(r32ui) uniform readonly uimage2D shadow_texture_py;
layout(r32ui) uniform readonly uimage2D shadow_texture_ny;
layout(r32ui) uniform readonly uimage2D shadow_texture_pz;
layout(r32ui) uniform readonly uimage2D shadow_texture_nz;
layout(r32ui) uniform uimage2D shadow_buffer;
)";
    }

    out += UniformBlockDef;

    out += R"(
// Rotate the vector v by the quaternion q
vec3 quaternion_rotate(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

float LookupLightingLUT(int lut_index, int index, float delta) {
    vec2 entry = texelFetch(texture_buffer_lut_lf, lighting_lut_offset[lut_index >> 2][lut_index & 3] + index).rg;
    return entry.r + entry.g * delta;
}

float LookupLightingLUTUnsigned(int lut_index, float pos) {
    int index = clamp(int(pos * 256.0), 0, 255);
    float delta = pos * 256.0 - float(index);
    return LookupLightingLUT(lut_index, index, delta);
}

float LookupLightingLUTSigned(int lut_index, float pos) {
    int index = clamp(int(pos * 128.0), -128, 127);
    float delta = pos * 128.0 - float(index);
    if (index < 0) index += 256;
    return LookupLightingLUT(lut_index, index, delta);
}

float byteround(float x) {
    return round(x * 255.0) * (1.0 / 255.0);
}

vec2 byteround(vec2 x) {
    return round(x * 255.0) * (1.0 / 255.0);
}

vec3 byteround(vec3 x) {
    return round(x * 255.0) * (1.0 / 255.0);
}

vec4 byteround(vec4 x) {
    return round(x * 255.0) * (1.0 / 255.0);
}

// PICA's LOD formula for 2D textures.
// This LOD formula is the same as the LOD lower limit defined in OpenGL.
// f(x, y) >= max{m_u, m_v, m_w}
// (See OpenGL 4.6 spec, 8.14.1 - Scale Factor and Level-of-Detail)
float getLod(vec2 coord) {
    vec2 d = max(abs(dFdx(coord)), abs(dFdy(coord)));
    return log2(max(d.x, d.y));
}
)";

    // Metal's clamp-to-zero supplies the in-range taps. Add the missing
    // border contribution at each sampled mip before blending the two levels.
    for (unsigned i = 0; i < state.material_borders.size(); ++i) {
        const auto& border = state.material_borders[i];
        if (!border.axes)
            continue;
        out += fmt::format(R"(
vec4 caraBorderLevel{0}(vec2 uv, int level, bool linearFilter) {{
    vec2 size = vec2(textureSize(tex{0}, level));
    vec2 pos = uv * size;
    if (!linearFilter) {{
        pos = floor(pos) + 0.5;
        uv = pos / size;
    }}
    vec2 coverage = clamp(min(pos, size - pos) + 0.5, 0.0, 1.0);
    return textureLod(tex{0}, uv, float(level)) +
           (1.0 - {1}) * unpackUnorm4x8({2}u);
}}
vec4 caraBorder{0}(vec2 uv, float lod) {{
    float clamped = clamp(lod, {3}.0, {4}.0);
    bool linearFilter = clamped <= 0.0 ? {5} : {6};
)", i, border.axes == 3 ? "coverage.x * coverage.y" :
       border.axes == 1 ? "coverage.x" : "coverage.y", border.rgba, unsigned(border.min_level),
       unsigned(border.max_level), border.mag_linear, border.min_linear);
        if (border.mip_linear)
            out += fmt::format("    return mix(caraBorderLevel{0}(uv, int(floor(clamped)), linearFilter), "
                               "caraBorderLevel{0}(uv, int(ceil(clamped)), linearFilter), fract(clamped));\n", i);
        else
            out += fmt::format("    return caraBorderLevel{}(uv, int(floor(clamped + 0.5)), linearFilter);\n", i);
        out += "}\n";
    }
    if (shadow_rendering) {
        AppendShadowRendering(out, config);
    } else {
        out += R"(
vec4 shadowTexture(vec2 uv, float w) {
    return vec4(1.0);
}

vec4 shadowTextureCube(vec2 uv, float w) {
    return vec4(1.0);
}
)";
    }

    if (config.state.proctex.enable)
        AppendProcTexSampler(out, config);

    if (target.metal_runtime_tev_units)
        out += MetalRuntimeTevHelpers;

    // We round the interpolated primary color to the nearest 1/255th
    // This maintains the PICA's 8 bits of precision
    out += R"(
void main() {
vec4 rounded_primary_color = byteround(primary_color);
vec4 primary_fragment_color = vec4(0.0);
vec4 secondary_fragment_color = vec4(0.0);
)";

    if (shader_logic_ops) {
        out += "vec4 initial_color = FB_FETCH_VALUE;\n";
    }

    // Do not do any sort of processing if it's obvious we're not going to pass the alpha test
    if (state.alpha_test_func == FramebufferRegs::CompareFunc::Never) {
        out += "discard; }";
        return out;
    }

    // Append the scissor test
    if (target.metal_general_fragment) {
        out += R"(
if (cara_tex0_crop.y != 0) {
    bool inside = gl_FragCoord.x >= float(scissor_x1) &&
                  gl_FragCoord.y >= float(scissor_y1) &&
                  gl_FragCoord.x < float(scissor_x2) &&
                  gl_FragCoord.y < float(scissor_y2);
    if (inside != (cara_tex0_crop.y == 3)) discard;
}
)";
    } else if (state.scissor_test_mode != RasterizerRegs::ScissorMode::Disabled) {
        out += "if (";
        // Negate the condition if we have to keep only the pixels outside the scissor box
        if (state.scissor_test_mode == RasterizerRegs::ScissorMode::Include) {
            out += '!';
        }
        out += "(gl_FragCoord.x >= float(scissor_x1) && "
               "gl_FragCoord.y >= float(scissor_y1) && "
               "gl_FragCoord.x < float(scissor_x2) && "
               "gl_FragCoord.y < float(scissor_y2))) discard;\n";
    }

    // Recover PICA z/w before applying its depth scale/offset. Native GLES maps
    // PICA's [-w, 0] clip range to the full GL clip range in the vertex shader;
    // other backends retain the original position and undo GL's default mapping.
#ifdef CARA_IOS_GLES
    out += "float z_over_w = gl_FragCoord.z - 1.0;\n";
#else
    out += "float z_over_w = 2.0 * gl_FragCoord.z - 1.0;\n";
#endif
    out += "float depth = z_over_w * depth_scale + depth_offset;\n";
    if (state.depthmap_enable == RasterizerRegs::DepthBuffering::WBuffering) {
        out += "depth /= gl_FragCoord.w;\n";
    }

    FragmentUsage usage;

    std::string tev_stages;
    bool declares_combiner_buffer = true;
    if (target.metal_runtime_tev_units) {
        usage.texcolor[0] = true;
        usage.texcolor[1] = (target.metal_runtime_tev_units & 2) != 0;
        declares_combiner_buffer = false;
        tev_stages = usage.texcolor[1]
            ? "last_tex_env_out = caraRunTev(rounded_primary_color, texcolor0, texcolor1);\n"
            : "last_tex_env_out = caraRunTev(rounded_primary_color, texcolor0, vec4(0));\n";
    } else if (target.elide_dead_combiner_buffer) {
        std::string tev_without_updates;
        bool reads_combiner_buffer = false;
        for (u32 index = 0; index < state.tev_stages.size(); ++index) {
            const auto start = tev_stages.size();
            const auto updates_start = WriteTevStage(tev_stages, config, usage, index);
            const auto math = std::string_view(tev_stages).substr(start, updates_start - start);
            reads_combiner_buffer |= math.find("combiner_buffer") != std::string_view::npos;
            tev_without_updates.append(math);
        }
        // Only emitted TEV expressions can read the previous buffer. An
        // unused operand in the registers does not keep its stores alive.
        if (!reads_combiner_buffer) {
            declares_combiner_buffer = false;
            tev_stages = std::move(tev_without_updates);
        }
    } else {
        for (u32 index = 0; index < state.tev_stages.size(); ++index)
            WriteTevStage(tev_stages, config, usage, index);
    }

    std::string lighting_codes;
    if (state.lighting.enable && usage.fragment_color)
        WriteLighting(lighting_codes, config, usage);

    if (usage.texcolor[0]) {
        if (state.native_nearest_borrow_tex0) {
#ifdef CARA_MAC_ATLAS_PIPELINE
            // Both actual and helper invocations read only the certified logical crop.
            // There is deliberately no parent textureLod branch in this program variant.
            out += "ivec2 cara_tex0_index = ivec2(floor(texcoord0 * vec2(cara_tex0_view.zw)));\n"
                   "cara_tex0_index = clamp(cara_tex0_index, ivec2(0), cara_tex0_view.zw - ivec2(1));\n"
                   "cara_tex0_index = clamp(cara_tex0_index, cara_tex0_crop.xy, cara_tex0_crop.zw - ivec2(1));\n"
                   "vec4 texcolor0 = texelFetch(tex0, cara_tex0_index + cara_tex0_view.xy, 0);\n";
#else
            throw std::invalid_argument("native nearest borrow is unavailable on this backend");
#endif
        } else {
            out += "vec4 texcolor0 = " + SampleExplicitMaterialLod(config, 0, "texcoord0") +
                   ";\n";
        }
    }
    if (usage.texcolor[1]) {
        out += "vec4 texcolor1 = " + SampleExplicitMaterialLod(config, 1, "texcoord1") +
               ";\n";
    }
    if (usage.texcolor[2]) {
        out += "vec4 texcolor2 = " + SampleExplicitMaterialLod(config, 2, "texcoord2") +
               ";\n";
    }

    out += lighting_codes;

    if (declares_combiner_buffer) {
        out += "vec4 combiner_buffer = vec4(0.0);\n"
               "vec4 next_combiner_buffer = tev_combiner_buffer_color;\n";
    }
    out += "vec4 last_tex_env_out = vec4(0.0);\n";

    out += tev_stages;

    if (target.metal_general_fragment) {
        using Compare = FramebufferRegs::CompareFunc;
        out += "switch (cara_tex0_crop.x) {\n";
        for (auto compare : {Compare::Equal, Compare::NotEqual, Compare::LessThan,
                             Compare::LessThanOrEqual, Compare::GreaterThan,
                             Compare::GreaterThanOrEqual}) {
            out += fmt::format("case {}: if (", unsigned(compare));
            AppendAlphaTestCondition(out, compare);
            out += ") discard; break;\n";
        }
        out += "default: break; }\n";
    } else if (state.alpha_test_func != FramebufferRegs::CompareFunc::Always) {
        out += "if (";
        AppendAlphaTestCondition(out, state.alpha_test_func);
        out += ") discard;\n";
    }

    // Append fog combiner
    if (state.fog_mode == TexturingRegs::FogMode::Fog) {
        // Get index into fog LUT
        if (state.fog_flip) {
            out += "float fog_index = (1.0 - float(depth)) * 128.0;\n";
        } else {
            out += "float fog_index = depth * 128.0;\n";
        }

        // Generate clamped fog factor from LUT for given fog index
        out += "float fog_i = clamp(floor(fog_index), 0.0, 127.0);\n"
               "float fog_f = fog_index - fog_i;\n"
               "vec2 fog_lut_entry = texelFetch(texture_buffer_lut_lf, int(fog_i) + "
               "fog_lut_offset).rg;\n"
               "float fog_factor = fog_lut_entry.r + fog_lut_entry.g * fog_f;\n"
               "fog_factor = clamp(fog_factor, 0.0, 1.0);\n";

        // Blend the fog
        out += "last_tex_env_out.rgb = mix(fog_color.rgb, last_tex_env_out.rgb, fog_factor);\n";
    } else if (state.fog_mode == TexturingRegs::FogMode::Gas) {
        LOG_CRITICAL(Render_OpenGL, "Unimplemented gas mode");
        out += "color = vec4(0.0);\n}";
        return out;
    }

    if (shadow_rendering) {
        out += R"(
uint d = uint(clamp(depth, 0.0, 1.0) * (exp2(24.0) - 1.0));
uint s = uint(last_tex_env_out.g * 255.0);
ivec2 image_coord = ivec2(gl_FragCoord.xy);

uint old = imageLoad(shadow_buffer, image_coord).x;
uint new;
uint old2;
do {
    old2 = old;

    uvec2 ref = DecodeShadow(old);
    if (d < ref.x) {
        if (s == 0u) {
            ref.x = d;
        } else {
            s = uint(float(s) / (shadow_bias_constant + shadow_bias_linear * float(d) / float(ref.x)));
            ref.y = min(s, ref.y);
        }
    }
    new = EncodeShadow(ref);

} while ((old = imageAtomicCompSwap(shadow_buffer, image_coord, old, new)) != old2);
)";
    } else {
#ifdef CARA_IOS_GLES
        if (!std::getenv("CARA_RAW_DEPTH")) {
            const u32 levels = (1u << state.depth_bits) - 1;
            if (state.depth_bits == 24) {
                // Preserve PICA's existing floor quantization, then construct
                // binary32(k / (2^24-1)) exactly, without relying on compiler
                // reciprocal/division rounding at 24-bit depth boundaries.
                out += R"(
highp uint cara_depth_code = uint(floor(clamp(depth, 0.0, 1.0) * 16777215.0));
highp uint cara_depth_float_bits = 0u;
if (cara_depth_code != 0u) {
    highp float cara_depth_code_float = float(cara_depth_code);
    highp uint cara_depth_exponent = (floatBitsToUint(cara_depth_code_float) >> 23u) - 127u;
    cara_depth_float_bits = ((cara_depth_exponent + 102u) << 23u) +
                            (cara_depth_code << (23u - cara_depth_exponent)) + 1u;
}
gl_FragDepth = uintBitsToFloat(cara_depth_float_bits);
)";
            } else {
                out += fmt::format("gl_FragDepth = floor(clamp(depth, 0.0, 1.0) * {0}.0) / {0}.0;\n", levels);
            }
        } else
#endif
            out += "gl_FragDepth = depth;\n";

        if (shader_logic_ops) {
            AppendProcLogicOp(out, state.logic_op);
        } else {
            // Round the final fragment color to maintain the PICA's 8 bits of precision
            out += "color = byteround(last_tex_env_out);\n";
        }

        switch (state.logic_op) {
        case FramebufferRegs::LogicOp::Clear:
            out += "color = vec4(0);\n";
            break;
        case FramebufferRegs::LogicOp::Set:
            out += "color = vec4(1);\n";
            break;
        case FramebufferRegs::LogicOp::Copy:
            // Take the color output as-is
            break;
        case FramebufferRegs::LogicOp::CopyInverted:
            // Complement the already quantized UNORM channels.
            out += "color = vec4(1.0) - color;\n";
            break;
        case FramebufferRegs::LogicOp::NoOp:
            // We need to discard the color, but not necessarily the depth. This is not possible
            // with fragment shader alone, so we emulate this behavior on GLES with glColorMask.
            // Retain all original alpha/scissor discard and fragment-depth code.
            // An explicit dead color lets the compiler discard RGB calculations
            // that cannot affect those required outputs. No vertex work changes.
            if (target.gles && target.elide_noop_color && !shader_logic_ops)
                out += "color = vec4(0.0); // CARA_NOOP_COLOR_V1\n";
            break;
        }
    }

    out += "}\n";

    return out;
}

static std::string NativeVertexSnapCode() {
#ifdef CARA_IOS_GLES
    if (!std::getenv("CARA_UNSNAPPED_VERTICES"))
        return R"(
if (gl_Position.w > 0.0 && all(greaterThan(cara_viewport.zw, vec2(0.0)))) {
    vec2 screen_xy = (gl_Position.xy / gl_Position.w + vec2(1.0)) * cara_viewport.zw + cara_viewport.xy;
    vec2 raster_xy = floor(screen_xy * 16.0 + vec2(0.5)) / 16.0;
    gl_Position.xy = ((raster_xy - cara_viewport.xy) / cara_viewport.zw - vec2(1.0)) * gl_Position.w;
}
)";
#endif
    return {};
}

std::string GenerateTrivialVertexShader(bool separable_shader) {
    std::string out;
#ifdef CARA_IOS_GLES
    out += "#define CARA_FULL_DEPTH_RANGE 1\n";
#endif
    if (separable_shader && !GLES) {
        out += "#extension GL_ARB_separate_shader_objects : enable\n";
    }

    out += fmt::format("layout(location = {}) in vec4 vert_position;\n",
                       static_cast<int>(ATTRIBUTE_POSITION));
    out += fmt::format("layout(location = {}) in vec4 vert_color;\n",
                       static_cast<int>(ATTRIBUTE_COLOR));
    out += fmt::format("layout(location = {}) in vec2 vert_texcoord0;\n",
                       static_cast<int>(ATTRIBUTE_TEXCOORD0));
    out += fmt::format("layout(location = {}) in vec2 vert_texcoord1;\n",
                       static_cast<int>(ATTRIBUTE_TEXCOORD1));
    out += fmt::format("layout(location = {}) in vec2 vert_texcoord2;\n",
                       static_cast<int>(ATTRIBUTE_TEXCOORD2));
    out += fmt::format("layout(location = {}) in float vert_texcoord0_w;\n",
                       static_cast<int>(ATTRIBUTE_TEXCOORD0_W));
    out += fmt::format("layout(location = {}) in vec4 vert_normquat;\n",
                       static_cast<int>(ATTRIBUTE_NORMQUAT));
    out +=
        fmt::format("layout(location = {}) in vec3 vert_view;\n", static_cast<int>(ATTRIBUTE_VIEW));

    out += GetVertexInterfaceDeclaration(true, separable_shader, {}, GLES);

    out += UniformBlockDef;

    out += R"(

void main() {
    primary_color = vert_color;
    texcoord0 = vert_texcoord0;
    texcoord1 = vert_texcoord1;
    texcoord2 = vert_texcoord2;
    texcoord0_w = vert_texcoord0_w;
    normquat = vert_normquat;
    view = vert_view;
    gl_Position = vert_position;
#if defined(CARA_FULL_DEPTH_RANGE)
    gl_Position.z = 2.0 * gl_Position.z + gl_Position.w;
#endif
#if !defined(CARA_GLES) || defined(GL_EXT_clip_cull_distance)
    gl_ClipDistance[0] = -vert_position.z; // fixed PICA clipping plane z <= 0
    gl_ClipDistance[1] = dot(clip_coef, vert_position);
#endif // !defined(CARA_GLES) || defined(GL_EXT_clip_cull_distance)
)";
    out += NativeVertexSnapCode();
    out += "}\n";

    return out;
}

std::string GenerateVertexShader(const Pica::Shader::ShaderSetup& setup, const PicaVSConfig& config,
                                 bool separable_shader, const PicaFixedGSConfig* ios_output, u16 ios_input_mask, unsigned ios_indexed_inputs,
                                 bool ios_source_optimizations, bool native_quaternion_geometry,
                                 bool native_isolated_dispatch, bool native_suffix_sharing,
                                 const PackedVertexLayout* known_packed_layout, bool omit_triangle_quaternion,
                                 bool compute_raw_producer) {
    std::string out;
    if (native_isolated_dispatch && (!ios_output || separable_shader || ios_indexed_inputs>=3)) return {};
    if (native_quaternion_geometry && (!ios_output || separable_shader || ios_indexed_inputs>=3)) return {};
#ifndef CARA_MAC_ATLAS_PIPELINE
    if(native_quaternion_geometry || native_isolated_dispatch) return {};
#endif
    // ComputeRawV1 is a distinct raw-PICA ABI, never the converted mode5 ABI.
    if((compute_raw_producer || ios_indexed_inputs==7) && !GLES)return {};
    if(compute_raw_producer && (!ios_output || ios_indexed_inputs!=2 ||
       native_quaternion_geometry || native_isolated_dispatch || native_suffix_sharing ||
       omit_triangle_quaternion || !config.state.num_outputs || config.state.num_outputs>6))return {};
    if(ios_output && ios_indexed_inputs==7) {
        if(!config.state.num_outputs || config.state.num_outputs>6)return {};
        const auto& fixed=ios_output->state;
        std::array<bool,6> current_fields{},reference_fields{};
        const auto scalar=[&](VSOutputAttributes::Semantic slot,std::string_view vertex) {
            const auto& m=fixed.semantic_maps[static_cast<u32>(slot)];
            if(m.attribute_index>=config.state.num_outputs)return std::string("0.0");
            if(m.component_index>=4)return std::string{};
            const bool reference=vertex=="reference";
            (reference?reference_fields:current_fields)[m.attribute_index]=true;
            return fmt::format("{}raw{}.{}",reference?"reference_":"",m.attribute_index,"xyzw"[m.component_index]);
        };
        const auto vector=[&](const char* type,std::initializer_list<VSOutputAttributes::Semantic> slots,std::string_view vertex) {
            std::string value=std::string(type)+"(";bool first=true;
            for(auto slot:slots){const auto part=scalar(slot,vertex);if(part.empty())return std::string{};value+=(first?"":",")+part;first=false;}
            return value+")";
        };
        const auto quat=[&](std::string_view vertex){return vector("vec4",{VSOutputAttributes::QUATERNION_X,
            VSOutputAttributes::QUATERNION_Y,VSOutputAttributes::QUATERNION_Z,VSOutputAttributes::QUATERNION_W},vertex);};
        const auto position=vector("vec4",{VSOutputAttributes::POSITION_X,VSOutputAttributes::POSITION_Y,VSOutputAttributes::POSITION_Z,VSOutputAttributes::POSITION_W},"vertex");
        const auto color=vector("vec4",{VSOutputAttributes::COLOR_R,VSOutputAttributes::COLOR_G,VSOutputAttributes::COLOR_B,VSOutputAttributes::COLOR_A},"vertex");
        const auto uv0=vector("vec2",{VSOutputAttributes::TEXCOORD0_U,VSOutputAttributes::TEXCOORD0_V},"vertex");
        const auto uv1=vector("vec2",{VSOutputAttributes::TEXCOORD1_U,VSOutputAttributes::TEXCOORD1_V},"vertex");
        const auto uv2=vector("vec2",{VSOutputAttributes::TEXCOORD2_U,VSOutputAttributes::TEXCOORD2_V},"vertex");
        const auto view=vector("vec3",{VSOutputAttributes::VIEW_X,VSOutputAttributes::VIEW_Y,VSOutputAttributes::VIEW_Z},"vertex");
        const auto w=scalar(VSOutputAttributes::TEXCOORD0_W,"vertex");
        const auto current_quaternion=quat("vertex"),reference_quaternion=quat("reference");
        if(position.empty() || color.empty() || uv0.empty() || uv1.empty() || uv2.empty() || view.empty() || w.empty() || current_quaternion.empty() || reference_quaternion.empty())return {};
        out=GetVertexInterfaceDeclaration(true,separable_shader && GLES,{},GLES);
        out+=UniformBlockDef;
        out+=R"(
uniform highp sampler2D cara_vertex_outputs;
uniform highp usampler2D cara_vertex_indices;
int cara_source_id(int corner) {
    return int(texelFetch(cara_vertex_indices,ivec2(corner%128,corner/128),0).r);
}
vec4 cara_raw(int source,int field) {
    int texel=source*6+field;
    return texelFetch(cara_vertex_outputs,ivec2(texel%128,texel/128),0);
}
void main() {
    int vertex=cara_source_id(gl_VertexID);
)";
        for(unsigned field=0;field<6;++field)if(current_fields[field])
            out+=fmt::format("vec4 raw{0}=cara_raw(vertex,{0});\n",field);
        out+="vec4 first_quat=vec4(0.0);\nif(gl_VertexID%3!=0){int reference=cara_source_id(gl_VertexID-gl_VertexID%3);\n";
        for(unsigned field=0;field<6;++field)if(reference_fields[field])
            out+=fmt::format("vec4 reference_raw{0}=cara_raw(reference,{0});\n",field);
        out+="first_quat="+reference_quaternion+";\n}\nnormquat="+current_quaternion+";\n";
        out+="if(gl_VertexID%3!=0 && dot(first_quat,normquat)<0.0)normquat=-normquat;\n";
        out+="gl_Position="+position+";\ngl_Position.z=2.0*gl_Position.z+gl_Position.w;\n";
        out+=NativeVertexSnapCode();
        out+="primary_color=min(abs("+color+"),vec4(1.0));\n";
        out+="texcoord0="+uv0+";\ntexcoord1="+uv1+";\ntexcoord2="+uv2+";\ntexcoord0_w="+w+";\nview="+view+";\n}\n";
        return out;
    }
    if (ios_output && ios_indexed_inputs==5) {
        out = GetVertexInterfaceDeclaration(true, separable_shader && GLES, {}, GLES);
        out+=R"(
uniform highp sampler2D cara_vertex_outputs;
uniform highp usampler2D cara_vertex_indices;
int cara_source_id(int vertex) {
    return int(texelFetch(cara_vertex_indices,ivec2(vertex%128,vertex/128),0).r);
}
vec4 cara_output(int vertex,int field) {
    int texel=vertex*6+field;
    return texelFetch(cara_vertex_outputs,ivec2(texel%128,texel/128),0);
}
void main() {
    int vertex=cara_source_id(gl_VertexID);
    gl_Position=cara_output(vertex,0);
    normquat=cara_output(vertex,1);
    if (gl_VertexID%3!=0) {
        vec4 first_quat=cara_output(cara_source_id(gl_VertexID-gl_VertexID%3),1);
        if (dot(first_quat,normquat)<0.0) normquat=-normquat;
    }
    primary_color=cara_output(vertex,2);
    vec4 uv01=cara_output(vertex,3);
    texcoord0=uv01.xy; texcoord1=uv01.zw;
    vec4 uv2w=cara_output(vertex,4);
    texcoord2=uv2w.xy; texcoord0_w=uv2w.z;
    view=cara_output(vertex,5).xyz;
)";
#ifdef CARA_MAC_ATLAS_PIPELINE
        out+="gl_ClipDistance[0]=cara_output(vertex,4).w;\n"
             "gl_ClipDistance[1]=cara_output(vertex,5).w;\n";
#endif
        out+="}\n";
        return out;
    }
    if (separable_shader && !GLES) {
        out += "#extension GL_ARB_separate_shader_objects : enable\n";
    }

    out += ShaderDecompiler::GetCommonDeclarations();

    std::array<bool, 16> used_regs{};
    const auto get_input_reg = [&used_regs](u32 reg) {
        ASSERT(reg < 16);
        used_regs[reg] = true;
        return fmt::format("vs_in_reg{}", reg);
    };

    const auto get_output_reg = [&](u32 reg) -> std::string {
        ASSERT(reg < 16);
        if (config.state.output_map[reg] < config.state.num_outputs) {
            return fmt::format("vs_out_attr{}", config.state.output_map[reg]);
        }
        return "";
    };

    auto program_source_opt = ShaderDecompiler::DecompileProgram(
        setup.program_code, setup.swizzle_data, config.state.main_offset, get_input_reg,
        get_output_reg, config.state.sanitize_mul, native_isolated_dispatch);

    if (!program_source_opt)
        return {};

    std::string& program_source = program_source_opt->code;

    out += R"(
#define uniforms vs_uniforms
layout (std140) uniform vs_config {
    pica_uniforms uniforms;
};

)";
    // input attributes declaration
    for (std::size_t i = 0; i < used_regs.size(); ++i) {
        if (used_regs[i]) {
            out += ios_output ? fmt::format("vec4 vs_in_reg{};\n", i) :
                fmt::format("layout(location = {0}) in vec4 vs_in_reg{0};\n", i);
        }
    }
    out += '\n';

    // output attributes declaration
    for (u32 i = 0; i < config.state.num_outputs; ++i) {
        out += (separable_shader && !ios_output ?
                    "layout(location = " + std::to_string(i) + ")" : std::string{}) +
               (ios_output ? " vec4 vs_out_attr" : " out vec4 vs_out_attr") + std::to_string(i) + ";\n";
    }

    if (ios_output) {
        // ES 3.0 has no geometry stage. Expand to independent triangles on the CPU,
        // then fold the fixed output mapping into this vertex program. Re-evaluating
        // vertex zero preserves the per-triangle quaternion sign rule exactly.
        const auto& fixed = ios_output->state;
        const auto varying = [&](std::string_view name) {return std::string(native_quaternion_geometry?"vs_":"")+std::string(name);};
        const auto semantic = [&](VSOutputAttributes::Semantic slot) -> std::string {
            const auto& map = fixed.semantic_maps[static_cast<u32>(slot)];
            if (map.attribute_index >= config.state.num_outputs) return "0.0";
            return fmt::format("vs_out_attr{}.{}", map.attribute_index, "xyzw"[map.component_index]);
        };
        const auto vector = [&](const char* type, std::initializer_list<VSOutputAttributes::Semantic> slots) {
            std::string result = std::string(type) + "(";
            bool first = true;
            for (auto slot : slots) {
                result += (first ? "" : ", ") + semantic(slot); first = false;
            }
            return result + ")";
        };
        const std::string quaternion = vector("vec4", {VSOutputAttributes::QUATERNION_X,
            VSOutputAttributes::QUATERNION_Y, VSOutputAttributes::QUATERNION_Z, VSOutputAttributes::QUATERNION_W});
        // Outputs cannot be read by a PICA program. Omitting unrelated output
        // writes therefore preserves every quaternion-producing instruction and
        // its control flow, while exposing dead work to the host GLSL compiler.
        std::string quaternion_program;
        const char* slice_env=std::getenv("CARA_GPU_QUATERNION_SLICE");
        if (!compute_raw_producer && !native_quaternion_geometry && !omit_triangle_quaternion && ios_source_optimizations && ios_indexed_inputs<3 && slice_env && std::string_view(slice_env)=="1") {
            std::array<bool,16> quaternion_attributes{};
            for (auto slot : {VSOutputAttributes::QUATERNION_X,VSOutputAttributes::QUATERNION_Y,
                              VSOutputAttributes::QUATERNION_Z,VSOutputAttributes::QUATERNION_W}) {
                const auto attr=fixed.semantic_maps[static_cast<u32>(slot)].attribute_index;
                if (attr<quaternion_attributes.size()) quaternion_attributes[attr]=true;
            }
            const auto quat_output=[&](u32 reg) -> std::string {
                const auto attr=config.state.output_map[reg];
                if (attr<config.state.num_outputs && quaternion_attributes[attr])
                    return fmt::format("vs_out_attr{}",attr);
                return {};
            };
            auto sliced=ShaderDecompiler::DecompileProgram(setup.program_code,setup.swizzle_data,
                config.state.main_offset,get_input_reg,quat_output,config.state.sanitize_mul,native_isolated_dispatch);
            if (sliced) {
                quaternion_program=std::move(sliced->code);
#ifdef CARA_IOS_GLES
                // Apply the same GLES3 multiply/add expansion as LoadShader
                // before namespacing; its exact macro rewrite cannot match the
                // renamed quaternion helper afterward.
                const std::string fma_macro = "#define fma_safe(x, y, z) fma(x, y, z)";
                if (const auto position = quaternion_program.find(fma_macro);
                    position != std::string::npos) {
                    quaternion_program.replace(position, fma_macro.size(),
                        "#define fma_safe(x, y, z) ((x) * (y) + (z))");
                }
#endif
                // The generated helpers and temporary state have independent
                // names, so a reference evaluation cannot contaminate the
                // subsequent full vertex execution.
                for (const std::string_view name : {"exec_shader","sub_","conditional_code",
                        "address_registers","reg_tmp","mul_safe","fma_safe","rcp_safe","rsq_safe"}) {
                    const std::string replacement="cara_quat_"+std::string(name);
                    for (size_t pos=0;(pos=quaternion_program.find(name,pos))!=std::string::npos;) {
                        quaternion_program.replace(pos,name.size(),replacement);
                        pos+=replacement.size();
                    }
                }
            }
        }
        if(!compute_raw_producer)out += GetVertexInterfaceDeclaration(true, separable_shader && GLES,
                                             native_quaternion_geometry ? "vs_" : "", GLES);
        if (ios_indexed_inputs==4)
            for (unsigned field=0;field<6;++field)
                out+=fmt::format("out highp vec4 cara_feedback{};\n",field);
        if(!compute_raw_producer)out += UniformBlockDef;
        if (ios_indexed_inputs >= 2) {
            const char* reuse_fetch = std::getenv("CARA_GPU_PACKED_FETCH_REUSE");
            const char* decoder = ios_source_optimizations && reuse_fetch && std::string_view(reuse_fetch) == "1"
                                      ? PackedVertexFetchReuseGLSL : PackedVertexDecoderGLSL;
            const auto specialized = known_packed_layout
                ? SpecializePackedVertexDecoder(decoder, *known_packed_layout) : std::string{};
            out += specialized.empty() ? std::string_view(decoder) : std::string_view(specialized);
        }
        else out += "uniform highp sampler2D cara_vertex_inputs;\n";
        if (ios_indexed_inputs && !compute_raw_producer) out += "uniform highp usampler2D cara_vertex_indices;\n";
        out += program_source;
        out += quaternion_program;
        out += "void cara_load_vertex(int vertex_id) {\n";
        if (ios_indexed_inputs>=3 || compute_raw_producer) out += "int input_vertex_id = vertex_id;\n";
        else if (ios_indexed_inputs)
            out += fmt::format("int input_vertex_id = int(texelFetch(cara_vertex_indices, ivec2(vertex_id % {0}, vertex_id / {0}), 0).r);\n", IOS_VERTEX_INPUT_WIDTH);
        const IOSVertexInputLayout layout(ios_input_mask);
        for (u32 i = 0; i < used_regs.size(); ++i) {
            if (used_regs[i]) {
                if (ios_indexed_inputs >= 2 && layout.offsets[i] >= 0) {
                    out += fmt::format("vs_in_reg{0} = cara_decode_vertex(input_vertex_id, {0});\n", i);
                } else if (layout.offsets[i] >= 0) {
                    out += fmt::format("int index{0} = {4} * {1} + {2};\nvs_in_reg{0} = texelFetch(cara_vertex_inputs, ivec2(index{0} % {3}, index{0} / {3}), 0);\n", i, layout.stride, layout.offsets[i], IOS_VERTEX_INPUT_WIDTH, ios_indexed_inputs ? "input_vertex_id" : "vertex_id");
                } else {
                    out += fmt::format("vs_in_reg{} = vec4(0.0);\n", i);
                }
            }
        }
        out += "}\nvoid cara_run_vertex(int vertex_id) {\ncara_load_vertex(vertex_id);\n";
        out += "conditional_code = bvec2(false);\naddress_registers = ivec3(0);\n";
        for (u32 i = 0; i < 16; ++i)
            out += fmt::format("reg_tmp{} = vec4(0.0, 0.0, 0.0, 1.0);\n", i);
        for (u32 i = 0; i < config.state.num_outputs; ++i)
            out += fmt::format("vs_out_attr{} = vec4(0.0, 0.0, 0.0, 1.0);\n", i);
        out += "exec_shader();\n}\n";
        if (!quaternion_program.empty()) {
            out += "void cara_run_quaternion(int vertex_id) {\ncara_load_vertex(vertex_id);\n";
            out += "cara_quat_conditional_code=bvec2(false);\ncara_quat_address_registers=ivec3(0);\n";
            for (u32 i=0;i<16;++i)
                out += fmt::format("cara_quat_reg_tmp{}=vec4(0.0,0.0,0.0,1.0);\n",i);
            for (u32 i=0;i<config.state.num_outputs;++i)
                out += fmt::format("vs_out_attr{}=vec4(0.0,0.0,0.0,1.0);\n",i);
            out += "cara_quat_exec_shader();\n}\n";
        }
        if(compute_raw_producer) {
            out+="layout(local_size_x=64) in;\nlayout(rgba32f,binding=0) writeonly uniform highp image2D cara_raw_output;\nuniform highp int cara_source_count;\n";
            out+="void main(){int source=int(gl_GlobalInvocationID.x);if(source>=cara_source_count)return;cara_run_vertex(source);\n";
            for(unsigned field=0;field<6;++field) {
                const std::string value=field<config.state.num_outputs?fmt::format("vs_out_attr{}",field):"vec4(0.0,0.0,0.0,1.0)";
                out+=fmt::format("{{int texel=source*6+{};imageStore(cara_raw_output,ivec2(texel%128,texel/128),{});}}\n",field,value);
            }
            return out+"}\n";
        }
        out += "void main() {\n";
        if (!native_quaternion_geometry && !omit_triangle_quaternion)
            out += "vec4 first_quat=vec4(0.0);\n";
        if (omit_triangle_quaternion) {
            // The fragment program cannot read this varying. Other PICA outputs
            // still come from the original vertex program and input layout.
            out += "cara_run_vertex(gl_VertexID);\n";
        } else if (ios_indexed_inputs == 6) {
            // gl_VertexID now names an ordered pair, never a triangle slot.
            // The original triangle-first source is supplied explicitly.
            out += "uvec2 pair_id=texelFetch(cara_vertex_indices,ivec2(gl_VertexID%128,gl_VertexID/128),0).rg;\n";
            out += "if(pair_id.x!=pair_id.y) { cara_run_vertex(int(pair_id.y)); first_quat=" + quaternion + "; }\n";
            out += "cara_run_vertex(int(pair_id.x)); normquat=" + quaternion + ";\n";
            out += "if(pair_id.x!=pair_id.y && dot(first_quat,normquat)<0.0) normquat=-normquat;\n";
        } else {
            if (ios_indexed_inputs < 3 && !native_quaternion_geometry) {
                const char* reference = quaternion_program.empty() ? "cara_run_vertex" : "cara_run_quaternion";
                out += std::string("if (gl_VertexID % 3 != 0) { ") + reference +
                       "(gl_VertexID - gl_VertexID % 3); first_quat = " + quaternion + "; }\n";
            }
            out += "cara_run_vertex(gl_VertexID);\n" + varying("normquat") + " = " + quaternion + ";\n";
            if (ios_indexed_inputs < 3 && !native_quaternion_geometry)
                out += "if (gl_VertexID % 3 != 0 && dot(first_quat, normquat) < 0.0) normquat = -normquat;\n";
        }
        out += "gl_Position = " + vector("vec4", {VSOutputAttributes::POSITION_X, VSOutputAttributes::POSITION_Y,
            VSOutputAttributes::POSITION_Z, VSOutputAttributes::POSITION_W}) + ";\n";
#ifdef CARA_MAC_ATLAS_PIPELINE
        // Native GL clip state remains active. Planes use original PICA space,
        // before the atlas path changes depth range or snaps viewport position.
        out += "gl_ClipDistance[0] = -gl_Position.z;\n";
        out += "gl_ClipDistance[1] = dot(clip_coef, gl_Position);\n";
#endif
        // Map PICA's [-w, 0] clip range onto GLES' [-w, w] range.
        out += "gl_Position.z = 2.0 * gl_Position.z + gl_Position.w;\n";
        out += NativeVertexSnapCode();
        out += varying("primary_color")+" = min(abs(" + vector("vec4", {VSOutputAttributes::COLOR_R, VSOutputAttributes::COLOR_G,
            VSOutputAttributes::COLOR_B, VSOutputAttributes::COLOR_A}) + "), vec4(1.0));\n";
        out += varying("texcoord0")+" = " + vector("vec2", {VSOutputAttributes::TEXCOORD0_U, VSOutputAttributes::TEXCOORD0_V}) + ";\n";
        out += varying("texcoord1")+" = " + vector("vec2", {VSOutputAttributes::TEXCOORD1_U, VSOutputAttributes::TEXCOORD1_V}) + ";\n";
        out += varying("texcoord2")+" = " + vector("vec2", {VSOutputAttributes::TEXCOORD2_U, VSOutputAttributes::TEXCOORD2_V}) + ";\n";
        out += varying("texcoord0_w")+" = " + semantic(VSOutputAttributes::TEXCOORD0_W) + ";\n";
        out += varying("view")+" = " + vector("vec3", {VSOutputAttributes::VIEW_X, VSOutputAttributes::VIEW_Y, VSOutputAttributes::VIEW_Z}) + ";\n";
        if (ios_indexed_inputs==4)
            out+="cara_feedback0=gl_Position; cara_feedback1=normquat; cara_feedback2=primary_color;\n"
#ifdef CARA_MAC_ATLAS_PIPELINE
                 // Spare components preserve original planes through this
                 // draw's feedback texture without changing its six-vec4 ABI.
                 "cara_feedback3=vec4(texcoord0,texcoord1); cara_feedback4=vec4(texcoord2,texcoord0_w,gl_ClipDistance[0]);\n"
                 "cara_feedback5=vec4(view,gl_ClipDistance[1]);\n";
#else
                 "cara_feedback3=vec4(texcoord0,texcoord1); cara_feedback4=vec4(texcoord2,texcoord0_w,0.0);\n"
                 "cara_feedback5=vec4(view,0.0);\n";
#endif
        out+="}\n";
#ifdef CARA_MAC_ATLAS_PIPELINE
        // Full source and input observation already generated; retain original
        // reference + actual vertex paths. Unsupported subsets return unchanged.
        if (native_suffix_sharing && native_isolated_dispatch && !native_quaternion_geometry &&
            !separable_shader && ios_indexed_inputs < 3) {
            return ShaderSuffixSharing::Apply(out);
        }
#endif
        return out;
    }

    out += "\nvoid main() {\n";
    for (u32 i = 0; i < config.state.num_outputs; ++i) {
        out += fmt::format("    vs_out_attr{} = vec4(0.0, 0.0, 0.0, 1.0);\n", i);
    }
    out += "\n    exec_shader();\n}\n\n";

    out += program_source;

    return out;
}

static std::string GetGSCommonSource(const PicaGSConfigCommonRaw& config, bool separable_shader) {
    std::string out = GetVertexInterfaceDeclaration(true, separable_shader);
    out += UniformBlockDef;

    out += '\n';
    for (u32 i = 0; i < config.vs_output_attributes; ++i) {
        out += (separable_shader ? "layout(location = " + std::to_string(i) + ")" : std::string{}) +
               " in vec4 vs_out_attr" + std::to_string(i) + "[];\n";
    }

    out += R"(
struct Vertex {
)";
    out += fmt::format("    vec4 attributes[{}];\n", config.gs_output_attributes);
    out += "};\n\n";

    const auto semantic = [&config](VSOutputAttributes::Semantic slot_semantic) -> std::string {
        const u32 slot = static_cast<u32>(slot_semantic);
        const u32 attrib = config.semantic_maps[slot].attribute_index;
        const u32 comp = config.semantic_maps[slot].component_index;
        if (attrib < config.gs_output_attributes) {
            return fmt::format("vtx.attributes[{}].{}", attrib, "xyzw"[comp]);
        }
        return "0.0";
    };

    out += "vec4 GetVertexQuaternion(Vertex vtx) {\n";
    out += "    return vec4(" + semantic(VSOutputAttributes::QUATERNION_X) + ", " +
           semantic(VSOutputAttributes::QUATERNION_Y) + ", " +
           semantic(VSOutputAttributes::QUATERNION_Z) + ", " +
           semantic(VSOutputAttributes::QUATERNION_W) + ");\n";
    out += "}\n\n";

    out += "void EmitVtx(Vertex vtx, bool quats_opposite) {\n";
    out += "    vec4 vtx_pos = vec4(" + semantic(VSOutputAttributes::POSITION_X) + ", " +
           semantic(VSOutputAttributes::POSITION_Y) + ", " +
           semantic(VSOutputAttributes::POSITION_Z) + ", " +
           semantic(VSOutputAttributes::POSITION_W) + ");\n";
    out += "    gl_Position = vtx_pos;\n";

    if (!Settings::values.disable_clip_coef) {
        out += "#if !defined(CARA_GLES) || defined(GL_EXT_clip_cull_distance)\n";
        out += "    gl_ClipDistance[0] = -vtx_pos.z;\n"; // fixed PICA clipping plane z <= 0
        out += "    gl_ClipDistance[1] = dot(clip_coef, vtx_pos);\n";
        out += "#endif // !defined(CARA_GLES) || defined(GL_EXT_clip_cull_distance)\n\n";
    }

    out += "    vec4 vtx_quat = GetVertexQuaternion(vtx);\n";
    out += "    normquat = mix(vtx_quat, -vtx_quat, bvec4(quats_opposite));\n\n";

    out += "    vec4 vtx_color = vec4(" + semantic(VSOutputAttributes::COLOR_R) + ", " +
           semantic(VSOutputAttributes::COLOR_G) + ", " + semantic(VSOutputAttributes::COLOR_B) +
           ", " + semantic(VSOutputAttributes::COLOR_A) + ");\n";
    out += "    primary_color = min(abs(vtx_color), vec4(1.0));\n\n";

    out += "    texcoord0 = vec2(" + semantic(VSOutputAttributes::TEXCOORD0_U) + ", " +
           semantic(VSOutputAttributes::TEXCOORD0_V) + ");\n";
    out += "    texcoord1 = vec2(" + semantic(VSOutputAttributes::TEXCOORD1_U) + ", " +
           semantic(VSOutputAttributes::TEXCOORD1_V) + ");\n\n";

    out += "    texcoord0_w = " + semantic(VSOutputAttributes::TEXCOORD0_W) + ";\n";
    out += "    view = vec3(" + semantic(VSOutputAttributes::VIEW_X) + ", " +
           semantic(VSOutputAttributes::VIEW_Y) + ", " + semantic(VSOutputAttributes::VIEW_Z) +
           ");\n\n";

    out += "    texcoord2 = vec2(" + semantic(VSOutputAttributes::TEXCOORD2_U) + ", " +
           semantic(VSOutputAttributes::TEXCOORD2_V) + ");\n\n";

    out += "    EmitVertex();\n";
    out += "}\n";

    out += R"(
bool AreQuaternionsOpposite(vec4 qa, vec4 qb) {
    return (dot(qa, qb) < 0.0);
}

void EmitPrim(Vertex vtx0, Vertex vtx1, Vertex vtx2) {
    EmitVtx(vtx0, false);
    EmitVtx(vtx1, AreQuaternionsOpposite(GetVertexQuaternion(vtx0), GetVertexQuaternion(vtx1)));
    EmitVtx(vtx2, AreQuaternionsOpposite(GetVertexQuaternion(vtx0), GetVertexQuaternion(vtx2)));
    EndPrimitive();
}
)";

    return out;
};

std::string GenerateNativeQuaternionGeometryShader() { return NativeQuaternionGeometry::Source(); }

std::string GenerateFixedGeometryShader(const PicaFixedGSConfig& config, bool separable_shader) {
    std::string out;
    if (separable_shader) {
        out += "#extension GL_ARB_separate_shader_objects : enable\n\n";
    }

    out += R"(
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;

)";

    out += GetGSCommonSource(config.state, separable_shader);

    out += R"(
void main() {
    Vertex prim_buffer[3];
)";
    for (u32 vtx = 0; vtx < 3; ++vtx) {
        out += fmt::format("    prim_buffer[{}].attributes = vec4[{}](", vtx,
                           config.state.gs_output_attributes);
        for (u32 i = 0; i < config.state.vs_output_attributes; ++i) {
            out += fmt::format("{}vs_out_attr{}[{}]", i == 0 ? "" : ", ", i, vtx);
        }
        out += ");\n";
    }
    out += "    EmitPrim(prim_buffer[0], prim_buffer[1], prim_buffer[2]);\n";
    out += "}\n";

    return out;
}
} // namespace OpenGL
