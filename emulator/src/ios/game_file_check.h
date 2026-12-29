// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/frontend/apple/cia_open.h"
#include "core/frontend/apple/game_open_error.h"
#include "ios/game_file_health.h"

namespace Cara::GameFile {
// A null message means the headers passed. Normal boot still validates the game.
inline const char* CheckFile(const std::string& path, bool base_cia_checked, u64& title_id,
                             FileUtil::IOFile* archive = nullptr) {
    using Status = Core::System::ResultStatus;
    using Frontend::Apple::GameOpenError;
    try {
        if (!base_cia_checked && Frontend::Apple::IsCiaPath(path)) {
            const auto cia = Frontend::Apple::InspectCia(path);
            if (cia.kind != Frontend::Apple::CiaKind::Game)
                return cia.message ? cia.message : "This is a game update. Open the matching base game to play.";
        }
        // Keep one owner of the shared ZIP index across recognition and loading.
        FileUtil::IOFile temporary;
        auto& image = archive ? *archive : temporary;
        if (!image.OpenRom(path)) return GameOpenError(Status::ErrorGetLoader, path);
        const auto health = CheckImage(image.GetSize(), [&](std::uint64_t at, unsigned char* dst, std::size_t n) {
            return image.Seek(at, SEEK_SET) && image.ReadBytes(dst, n) == n;
        });
        switch (health) {
        case Health::Incomplete: return GameOpenError(Status::ErrorLoader_ErrorInvalidFormat, path);
        case Health::Unsupported: return "Unsupported game file. Choose a 3DS base game or compatible homebrew file.";
        case Health::Unreadable: return "Cara couldn’t read the game. Download it locally in Files and try again.";
        case Health::Recognized: break;
        }
        auto loader = Loader::GetLoader(path);
        if (!loader) return GameOpenError(Status::ErrorGetLoader, path);
        // Let the same loader used at boot decide whether the content is readable.
        // The encryption flag alone is not enough to reject a game.
        switch (loader->LoadKernelSystemMode().second) {
        case Loader::ResultStatus::Success:
            if (loader->ReadProgramId(title_id) != Loader::ResultStatus::Success) title_id=0;
            return nullptr;
        case Loader::ResultStatus::ErrorEncrypted:
            return GameOpenError(Status::ErrorLoader_ErrorEncrypted, path);
        case Loader::ResultStatus::ErrorMissingSeed:
            return GameOpenError(Status::ErrorLoader_ErrorMissingSeed, path);
        case Loader::ResultStatus::ErrorInvalidFormat:
            return GameOpenError(Status::ErrorLoader_ErrorInvalidFormat, path);
        default: return GameOpenError(Status::ErrorSystemMode, path);
        }
    } catch (const std::exception&) {
        return "Cara couldn’t inspect this file. Check the original game and try again.";
    }
}
} // namespace Cara::GameFile
