// Copyright 2019 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <cinttypes>
#include <fmt/format.h>
#include "common/file_util.h"
#include "core.h"
#include "core/custom_tex_cache.h"

namespace Core {

inline u32 BGRA8888ToRGBA8888(u32 src) {
    u32 b = src & 0xFF;
    u32 g = (src >> 8) & 0xFF;
    u32 r = (src >> 16) & 0xFF;
    u32 a = (src >> 24) & 0xFF;
    return (a << 24) | (b << 16) | (g << 8) | r;
}

static void FlipCustomTexture(u32* pixels, u32 width, u32 height) {
    for (u32 y = 0; y < height / 2; ++y) {
        for (u32 x = 0; x < width; ++x) {
            u32 from = width * y + x;
            u32 to = width * (height - y - 1) + x;
            if (from == to) {
                u32 from_value = BGRA8888ToRGBA8888(pixels[from]);
                pixels[from] = from_value;
                return;
            } else if (from < to) {
                u32 from_value = BGRA8888ToRGBA8888(pixels[from]);
                u32 to_value = BGRA8888ToRGBA8888(pixels[to]);
                pixels[from] = to_value;
                pixels[to] = from_value;
            } else {
                return;
            }
        }
    }
}

const CustomTexInfo* CustomTexCache::LoadTexture(u64 hash) {
    auto iter = custom_textures.find(hash);
    if (iter != custom_textures.end()) {
        return &iter->second;
    }

    auto piter = custom_texture_paths.find(hash);
    if (piter == custom_texture_paths.end()) {
        return nullptr;
    }

    return LoadTexture(piter->second);
}

void CustomTexCache::AddTexturePath(u64 hash, const std::string& path) {
    if (custom_texture_paths.count(hash))
        LOG_ERROR(Core, "Textures {} and {} conflict!", custom_texture_paths[hash].path, path);
    else
        custom_texture_paths[hash] = {path, hash};
}

void CustomTexCache::FindCustomTextures(u64 program_id) {
    // Custom textures are currently stored as
    // [TitleID]/tex1_[width]x[height]_[64-bit hash]_[format].png

    const std::string load_path = fmt::format(
        "{}textures/{:016X}", FileUtil::GetUserPath(FileUtil::UserPath::LoadDir), program_id);

    if (FileUtil::Exists(load_path)) {
        FileUtil::FSTEntry texture_dir;
        std::vector<FileUtil::FSTEntry> textures;
        // 64 nested folders should be plenty for most cases
        FileUtil::ScanDirectoryTree(load_path, texture_dir, 64);
        FileUtil::GetAllFilesFromNestedEntries(texture_dir, textures);

        for (const auto& file : textures) {
            if (file.isDirectory)
                continue;
            if (file.virtualName.substr(0, 5) != "tex1_")
                continue;

            u32 width;
            u32 height;
            u64 hash;
            u32 format; // unused
            // TODO: more modern way of doing this
            if (std::sscanf(file.virtualName.c_str(), "tex1_%9ux%9u_%16" SCNx64 "_%9u.", &width, &height, &hash, &format) == 4) {
                AddTexturePath(hash, file.physicalName);
            }
        }
    }
}

void CustomTexCache::PreloadTextures() {
    // Invalid images remove their own entries. Advance before decoding.
    for (auto it = custom_texture_paths.begin(); it != custom_texture_paths.end();) {
        const auto& path = (it++)->second;
        LoadTexture(path);
    }
}

const CustomTexInfo* CustomTexCache::LoadTexture(const CustomTexPathInfo& path_info) {
    const auto& image_interface = Core::System::GetInstance().GetImageInterface();
    CustomTexInfo candidate{};
    const auto hash = path_info.hash;
    if (!image_interface ||
        !image_interface->DecodePNG(candidate.tex, candidate.width, candidate.height, path_info.path)) {
        LOG_ERROR(Render_OpenGL, "Failed to load custom texture {}", path_info.path);
    } else if (!candidate.width || !candidate.height ||
               (candidate.width & (candidate.width - 1)) ||
               (candidate.height & (candidate.height - 1)) ||
               u64(candidate.width) * candidate.height > UINT32_MAX / 4 ||
               candidate.tex.size() != u64(candidate.width) * candidate.height * 4) {
        LOG_ERROR(Render_OpenGL, "Invalid custom texture dimensions or data: {}", path_info.path);
    } else {
        LOG_DEBUG(Render_OpenGL, "Loaded custom texture from {}", path_info.path);
        FlipCustomTexture(reinterpret_cast<u32*>(candidate.tex.data()), candidate.width, candidate.height);
        candidate.hash = hash;
        return &custom_textures.emplace(hash, std::move(candidate)).first->second;
    }
    // A failed replacement must remain a cache miss on subsequent draws.
    custom_texture_paths.erase(hash);
    return nullptr;
}

} // namespace Core
