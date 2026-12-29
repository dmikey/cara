// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include "common/archives.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/service/dlp/dlp.h"
#include "core/hle/service/dlp/dlp_fkcl.h"

SERIALIZE_EXPORT_IMPL(Service::DLP::DLP_FKCL)

namespace Service::DLP {

void DLP_FKCL::Dispatch(Kernel::HLERequestContext& ctx) {
    session.Handle(ctx, Lifecycle::Role::Owner);
}

DLP_FKCL::DLP_FKCL() : ServiceFramework("dlp:FKCL", 1) {
    static const FunctionInfo functions[] = {
        // clang-format off
        {0x00010083, &DLP_FKCL::Dispatch, "Initialize"},
        {0x00020000, &DLP_FKCL::Dispatch, "Finalize"},
        {0x00030000, &DLP_FKCL::Dispatch, "GetEventDesc"},
        {0x00040000, &DLP_FKCL::Dispatch, "GetChannels"},
        {0x00050180, &DLP_FKCL::Dispatch, "StartScan"},
        {0x00060000, &DLP_FKCL::Dispatch, "StopScan"},
        {0x00070080, &DLP_FKCL::Dispatch, "GetServerInfo"},
        {0x00080100, &DLP_FKCL::Dispatch, "GetTitleInfo"},
        {0x00090040, &DLP_FKCL::Dispatch, "GetTitleInfoInOrder"},
        {0x000A0080, &DLP_FKCL::Dispatch, "DeleteScanInfo"},
        {0x000B0100, &DLP_FKCL::Dispatch, "StartFakeSession"},
        {0x000C0000, &DLP_FKCL::Dispatch, "GetMyStatus"},
        {0x000D0040, &DLP_FKCL::Dispatch, "GetConnectingNodes"},
        {0x000E0040, &DLP_FKCL::Dispatch, "GetNodeInfo"},
        {0x000F0000, &DLP_FKCL::Dispatch, "GetWirelessRebootPassphrase"},
        {0x00100000, &DLP_FKCL::Dispatch, "StopSession"},
        {0x00110203, &DLP_FKCL::Dispatch, "Initialize2"},
        // clang-format on
    };

    RegisterHandlers(functions);
}

} // namespace Service::DLP
