// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/core.h"
#include "core/file_sys/romfs_reader.h"
#include "core/hle/service/cfg/cfg.h"
#include "core/hle/service/dlp/child_metadata.h"
#include "core/loader/ncch.h"

namespace Service::DLP {
inline std::optional<Advertisement> ReadChildAdvertisement(Core::System& system,
                                                          std::uint8_t child_index = 0) {
    if (child_index != 0)
        return std::nullopt;
    auto* loader = dynamic_cast<Loader::AppLoader_NCCH*>(&system.GetAppLoader());
    if (!loader)
        return std::nullopt;
    auto reader = loader->OpenDownloadPlayRomFS();
    if (!reader)
        return std::nullopt;
    const auto cfg = CFG::GetModule(system);
    return ReadChildMetadata(*reader, system.GetTitleID(),
                             cfg ? static_cast<unsigned>(cfg->GetSystemLanguage()) : 1);
}
} // namespace Service::DLP
