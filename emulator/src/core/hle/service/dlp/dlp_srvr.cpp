// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include "common/archives.h"
#include "common/common_types.h"
#include "common/logging/log.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/service/dlp/dlp.h"
#include "core/hle/result.h"
#include "core/hle/service/dlp/dlp_srvr.h"

SERIALIZE_EXPORT_IMPL(Service::DLP::DLP_SRVR)

namespace Service::DLP {

void DLP_SRVR::IsChild(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx, 0x0E, 1, 0);
    rp.Skip(1, false);

    IPC::RequestBuilder rb = rp.MakeBuilder(2, 0);
    rb.Push(RESULT_SUCCESS);
    rb.Push(false);

    LOG_WARNING(Service_DLP, "(STUBBED) called");
}

void DLP_SRVR::Unsupported(Kernel::HLERequestContext& ctx) {
    ReplyUnsupported(ctx);
}

DLP_SRVR::DLP_SRVR() : ServiceFramework("dlp:SRVR", 1) {
    static const FunctionInfo functions[] = {
        // clang-format off
        {0x00010183, &DLP_SRVR::Unsupported, "Initialize"},
        {0x00020000, &DLP_SRVR::Unsupported, "Finalize"},
        {0x00030000, &DLP_SRVR::Unsupported, "GetServerState"},
        {0x00040000, &DLP_SRVR::Unsupported, "GetEventDescription"},
        {0x00050080, &DLP_SRVR::Unsupported, "StartAccepting"},
        {0x00060000, &DLP_SRVR::Unsupported, "EndAccepting"},
        {0x00070000, &DLP_SRVR::Unsupported, "StartDistribution"},
        {0x000800C0, &DLP_SRVR::Unsupported, "SendWirelessRebootPassphrase"},
        {0x00090040, &DLP_SRVR::Unsupported, "AcceptClient"},
        {0x000A0040, &DLP_SRVR::Unsupported, "DisconnectClient"},
        {0x000B0042, &DLP_SRVR::Unsupported, "GetConnectingClients"},
        {0x000C0040, &DLP_SRVR::Unsupported, "GetClientInfo"},
        {0x000D0040, &DLP_SRVR::Unsupported, "GetClientState"},
        {0x000E0040, &DLP_SRVR::IsChild, "IsChild"},
        {0x000F0303, &DLP_SRVR::Unsupported, "InitializeWithName"},
        {0x00100000, &DLP_SRVR::Unsupported, "GetDupNoticeNeed"},
        // clang-format on
    };

    RegisterHandlers(functions);
}

} // namespace Service::DLP
