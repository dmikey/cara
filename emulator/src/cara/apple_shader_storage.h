// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cerrno>
#include <cstdint>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace Cara::AppleShaderStorage {
struct Summary {
    std::uint64_t bytes = 0;
    unsigned files = 0;
    bool failed = false;
};

inline bool IsArchive(std::string_view name) {
    if (name.size() <= 16 ||
        name.substr(0, 16).find_first_not_of("0123456789ABCDEFabcdef") != std::string_view::npos)
        return false;
    const auto suffix = name.substr(16);
    return suffix == ".cache.cara-pso1" || suffix == ".cache.native-lut.cara-pso1" ||
           suffix == ".cache.mac192.cara-pso1" || suffix == ".cache.native-lut.mac192.cara-pso1";
}

// Only idle frontends may request removal. Never recurse into the general
// cache, follow symlinks or touch unrelated data, work files or driver caches.
inline Summary Inspect(std::string root, bool clear = false) {
    Summary result;
    while (!root.empty() && root.back() == '/') root.pop_back();
    if (root.empty() || root.front() != '/') return {0, 0, true};
    const int parent = open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (parent < 0) return {0, 0, errno != ENOENT};
    const int fd = openat(parent, "cache", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    const int error = errno;
    close(parent);
    if (fd < 0) return {0, 0, error != ENOENT};
    DIR* dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return {0, 0, true};
    }
    for (;;) {
        errno = 0;
        const auto* file = readdir(dir);
        if (!file) {
            if (errno) result.failed = true;
            break;
        }
        if (!IsArchive(file->d_name)) continue;
        struct stat info{};
        if (fstatat(fd, file->d_name, &info, AT_SYMLINK_NOFOLLOW)) {
            if (errno != ENOENT) result.failed = true;
            continue;
        }
        if (!S_ISREG(info.st_mode)) continue;
        if (clear) {
            if (!unlinkat(fd, file->d_name, 0) || errno == ENOENT) continue;
            result.failed = true;
        }
        result.bytes += info.st_size;
        ++result.files;
    }
    closedir(dir);
    return result;
}
} // namespace Cara::AppleShaderStorage
