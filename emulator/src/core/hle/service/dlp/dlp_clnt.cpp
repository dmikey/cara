// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include "common/archives.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/service/dlp/dlp.h"
#include "core/hle/service/dlp/dlp_clnt.h"

SERIALIZE_EXPORT_IMPL(Service::DLP::DLP_CLNT)

namespace Service::DLP {

void DLP_CLNT::Dispatch(Kernel::HLERequestContext& ctx) {
    session.Handle(ctx, Lifecycle::Role::Browser);
}

void DLP_CLNT::Unsupported(Kernel::HLERequestContext& ctx) {
    ReplyUnsupported(ctx);
}

DLP_CLNT::DLP_CLNT() : ServiceFramework("dlp:CLNT", 1) {
    static const FunctionInfo functions[] = {
        // clang-format off
        {0x000100C3, &DLP_CLNT::Dispatch, "Initialize"},
        {0x00020000, &DLP_CLNT::Dispatch, "Finalize"},
        {0x00030000, &DLP_CLNT::Unsupported, "GetEventDesc"},
        {0x00040000, &DLP_CLNT::Dispatch, "GetChannel"},
        {0x00050180, &DLP_CLNT::Dispatch, "StartScan"},
        {0x00060000, &DLP_CLNT::Dispatch, "StopScan"},
        {0x00070080, &DLP_CLNT::Dispatch, "GetServerInfo"},
        {0x00080100, &DLP_CLNT::Dispatch, "GetTitleInfo"},
        {0x00090040, &DLP_CLNT::Dispatch, "GetTitleInfoInOrder"},
        {0x000A0080, &DLP_CLNT::Dispatch, "DeleteScanInfo"},
        {0x000B0100, &DLP_CLNT::Unsupported, "PrepareForSystemDownload"},
        {0x000C0000, &DLP_CLNT::Unsupported, "StartSystemDownload"},
        {0x000D0100, &DLP_CLNT::Unsupported, "StartTitleDownload"},
        {0x000E0000, &DLP_CLNT::Dispatch, "GetMyStatus"},
        {0x000F0040, &DLP_CLNT::Unsupported, "GetConnectingNodes"},
        {0x00100040, &DLP_CLNT::Unsupported, "GetNodeInfo"},
        {0x00110000, &DLP_CLNT::Unsupported, "GetWirelessRebootPassphrase"},
        {0x00120000, &DLP_CLNT::Unsupported, "StopSession"},
        {0x00130100, &DLP_CLNT::Unsupported, "GetCupVersion"},
        {0x00140100, &DLP_CLNT::Unsupported, "GetDupAvailability"},
        // clang-format on
    };

    RegisterHandlers(functions);
}

} // namespace Service::DLP
