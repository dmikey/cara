// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "cara/metal_texture_filter.h"

#include <charconv>
#include <string>
#include <string_view>

#include "cara/play_profile.h"

namespace Cara::MacPreferences {

enum class DisplayScale : unsigned { Fit = 0, Lossless2x = 2, Lossless4x = 4 };

enum class ShaderPrediction : unsigned { Automatic, On, Off };

struct PlaySettings {
    PlayMode mode = DefaultPlayMode;
    bool fixed_guest_clock = false;
    unsigned guest_clock_percent = 100;
    bool limit_speed = true;
    unsigned maximum_speed_percent = 100;
    bool adaptive_frame_skip = true;
    bool instant_resume = true;
    bool controller_stylus = false;
    bool async_metal_shaders = true;
    MetalTextureFilter texture_filter = MetalTextureFilter::Game;
    unsigned render_scale = 1;
    bool custom_textures = false;
    bool stereo_sbs = false;
    bool smooth_edges = false;
    bool lcd_color = false;
    ShaderPrediction predictive_shaders = ShaderPrediction::Automatic;
    bool metal_supersampling = false;
    DisplayScale display_scale = DisplayScale::Fit;

    bool operator==(const PlaySettings&) const = default;

    PlayPolicy Policy() const {
        return MakePlayPolicy(mode, maximum_speed_percent, false, -1,
                              fixed_guest_clock, guest_clock_percent, limit_speed);
    }

    bool SkipHostFrames() const {
        return mode == PlayMode::Performance && adaptive_frame_skip;
    }

    bool UsePredictiveShaders() const {
        // No Mac configuration has qualified yet. iPad profiles are GLES-only.
        return predictive_shaders == ShaderPrediction::On;
    }

    bool UseAsyncMetalShaders() const {
        return mode == PlayMode::Performance && async_metal_shaders;
    }

    template <typename Ini>
    static bool HasSavedPlayMode(const Ini& ini) {
        const auto mode = ini.Get("Play", "mode");
        return mode == "performance" || mode == "accuracy";
    }

    template <typename Ini>
    static bool PerformanceTimingForMetalSession(const Ini& ini, const char* performance_override) {
        // A compatibility directory without saved play settings keeps its baseline.
        return performance_override ? std::string_view(performance_override) == "1"
                                    : ini.Get("Play", "mode") == "performance";
    }

    template <typename Ini>
    static bool AsyncShadersForMetalSession(const Ini& ini, const char* performance_override) {
        return PerformanceTimingForMetalSession(ini, performance_override) &&
               Read(ini).UseAsyncMetalShaders();
    }

    template <typename Ini>
    static PlaySettings Read(const Ini& ini) {
        PlaySettings result;
        const auto flag = [&](const char* section, const char* key, bool fallback) {
            const auto value = ini.Get(section, key);
            if (value == "true" || value == "1")
                return true;
            if (value == "false" || value == "0")
                return false;
            return fallback;
        };
        const auto percent = [](std::string_view value, unsigned minimum) {
            unsigned number = 0;
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, number);
            return parsed.ec == std::errc{} && parsed.ptr == end && number >= minimum &&
                           number <= 200
                       ? number
                       : 100u;
        };
        if (ini.Get("Play", "mode") == "accuracy")
            result.mode = PlayMode::Accuracy;
        result.fixed_guest_clock = flag("Play", "fixed_guest_clock", false);
        result.guest_clock_percent = percent(ini.Get("Play", "guest_clock_percent"), 25);
        result.limit_speed = flag("Play", "limit_speed", true);
        result.maximum_speed_percent = percent(ini.Get("Play", "maximum_speed_percent"), 50);
        result.controller_stylus = flag("Play", "controller_stylus", false);
        result.instant_resume = flag("Play", "instant_resume", true);
        result.adaptive_frame_skip = flag("Play", "adaptive_frame_skip", true);
        const auto render = ini.Get("Renderer", "render_scale");
        result.render_scale = render.size() == 1 && render[0] >= '1' && render[0] <= '4'
            ? static_cast<unsigned>(render[0] - '0')
            : (flag("Renderer", "double_resolution", false) ? 2u : 1u);
        result.custom_textures = flag("Renderer", "custom_textures", false);
        result.stereo_sbs = flag("Renderer", "stereo_sbs", false);
        result.smooth_edges = flag("Renderer", "smooth_edges", false);
        result.lcd_color = flag("Renderer", "lcd_color", false);
        const auto prediction = ini.Get("Renderer", "predictive_shaders");
        if (!prediction.empty() && prediction != "auto")
            result.predictive_shaders = flag("Renderer", "predictive_shaders", false)
                ? ShaderPrediction::On : ShaderPrediction::Off;
        result.metal_supersampling = flag("Renderer", "metal_supersampling", false);
        result.async_metal_shaders = flag("Renderer", "async_metal_shaders", true);
        const auto filter = ini.Get("Renderer", "texture_filter");
        if (filter == "nearest") result.texture_filter = MetalTextureFilter::Nearest;
        if (filter == "linear") result.texture_filter = MetalTextureFilter::Linear;
        const auto scale = ini.Get("Renderer", "output_scale");
        if (scale == "2")
            result.display_scale = DisplayScale::Lossless2x;
        else if (scale == "4")
            result.display_scale = DisplayScale::Lossless4x;
        return result;
    }

    template <typename Ini>
    void Write(Ini& ini) const {
        ini.Set("Play", "mode", mode == PlayMode::Accuracy ? "accuracy" : "performance");
        ini.Set("Play", "fixed_guest_clock", fixed_guest_clock ? "true" : "false");
        ini.Set("Play", "guest_clock_percent", std::to_string(guest_clock_percent));
        ini.Set("Play", "limit_speed", limit_speed ? "true" : "false");
        ini.Set("Play", "maximum_speed_percent", std::to_string(maximum_speed_percent));
        ini.Set("Play", "controller_stylus", controller_stylus ? "true" : "false");
        ini.Set("Play", "instant_resume", instant_resume ? "true" : "false");
        ini.Set("Play", "adaptive_frame_skip", adaptive_frame_skip ? "true" : "false");
        ini.Set("Renderer", "async_metal_shaders", async_metal_shaders ? "true" : "false");
        ini.Set("Renderer", "render_scale", std::to_string(render_scale));
        ini.Set("Renderer", "double_resolution", render_scale == 2 ? "true" : "false");
        ini.Set("Renderer", "custom_textures", custom_textures ? "true" : "false");
        ini.Set("Renderer", "stereo_sbs", stereo_sbs ? "true" : "false");
        ini.Set("Renderer", "smooth_edges", smooth_edges ? "true" : "false");
        ini.Set("Renderer", "lcd_color", lcd_color ? "true" : "false");
        ini.Set("Renderer", "predictive_shaders",
                predictive_shaders == ShaderPrediction::Automatic ? "auto" :
                predictive_shaders == ShaderPrediction::On ? "true" : "false");
        ini.Set("Renderer", "metal_supersampling", metal_supersampling ? "true" : "false");
        ini.Set("Renderer", "texture_filter", texture_filter == MetalTextureFilter::Nearest ? "nearest" :
                                              texture_filter == MetalTextureFilter::Linear ? "linear" : "game");
        ini.Set("Renderer", "output_scale", std::to_string(static_cast<unsigned>(display_scale)));
    }
};

} // namespace Cara::MacPreferences
