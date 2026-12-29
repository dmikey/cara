// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include "common/archives.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/service/dlp/dlp.h"
#include "core/hle/service/dlp/dlp_fkcl.h"

SERIALIZE_EXPORT_IMPL(Service::DLP::DLP_FKCL)

namespace Service::DLP {

void DLP_FKCL::Unsupported(Kernel::HLERequestContext& ctx) {
    ReplyUnsupported(ctx);
}

DLP_FKCL::DLP_FKCL() : ServiceFramework("dlp:FKCL", 1) {
    static const FunctionInfo functions[] = {
        // clang-format off
        {0x00010083, &DLP_FKCL::Unsupported, "Initialize"},
        {0x00020000, &DLP_FKCL::Unsupported, "Finalize"},
        {0x00030000, &DLP_FKCL::Unsupported, "GetEventDesc"},
        {0x00040000, &DLP_FKCL::Unsupported, "GetChannels"},
        {0x00050180, &DLP_FKCL::Unsupported, "StartScan"},
        {0x00060000, &DLP_FKCL::Unsupported, "StopScan"},
        {0x00070080, &DLP_FKCL::Unsupported, "GetServerInfo"},
        {0x00080100, &DLP_FKCL::Unsupported, "GetTitleInfo"},
        {0x00090040, &DLP_FKCL::Unsupported, "GetTitleInfoInOrder"},
        {0x000A0080, &DLP_FKCL::Unsupported, "DeleteScanInfo"},
        {0x000B0100, &DLP_FKCL::Unsupported, "StartFakeSession"},
        {0x000C0000, &DLP_FKCL::Unsupported, "GetMyStatus"},
        {0x000D0040, &DLP_FKCL::Unsupported, "GetConnectingNodes"},
        {0x000E0040, &DLP_FKCL::Unsupported, "GetNodeInfo"},
        {0x000F0000, &DLP_FKCL::Unsupported, "GetWirelessRebootPassphrase"},
        {0x00100000, &DLP_FKCL::Unsupported, "StopSession"},
        {0x00110203, &DLP_FKCL::Unsupported, "Initialize2"},
        // clang-format on
    };

    RegisterHandlers(functions);
}

} // namespace Service::DLP
