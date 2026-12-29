// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include "common/common_types.h"

namespace FileUtil {
class IOHandler;
bool IsPlainDlpChild(std::span<const u8> data, u64 expected_title);
// On Apple, authorize one existing private, plaintext Download Play child for
// native opens on the calling thread. Keep this non-transferable scope alive
// during launch and any reopens. An invalid or nested scope grants nothing.
class ScopedDlpChildLaunch final {
public:
    ScopedDlpChildLaunch(const std::string& path, u64 expected_title);
    ~ScopedDlpChildLaunch();
    ScopedDlpChildLaunch(const ScopedDlpChildLaunch&) = delete;
    ScopedDlpChildLaunch& operator=(const ScopedDlpChildLaunch&) = delete;
    explicit operator bool() const { return pinned >= 0; }

private:
    friend class IOFile;
    static std::unique_ptr<IOHandler> Open(std::unique_ptr<IOHandler> source,
                                           const std::string& path, int fd);
    std::string filename;
    u64 title{};
    int pinned{-1};
};

using CiaTitleKey = std::array<u8, 16>;
using CiaTitleKeyResolver = std::optional<CiaTitleKey> (*)(std::span<const u8> ticket);
// Install one stateless core resolver. No key or cipher is stored globally.
// Existing streams retain their own resolved key; registration is thread-safe.
bool RegisterCiaTitleKeyResolver(CiaTitleKeyResolver resolver);
// Validates the archive layout and reads its TMD title ID without extracting content.
std::optional<u64> GetCiaTitleId(const std::string& path);
bool IsEncryptedCia(const std::string& path);
// Read-only, bounded-memory view of the main executable in an application CIA.
// Encrypted content is decrypted per read; the original archive is never changed.
std::unique_ptr<IOHandler> OpenCiaRom(std::unique_ptr<IOHandler> source);
} // namespace FileUtil
