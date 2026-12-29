// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include "common/archives.h"
#include "common/common_types.h"
#include "common/logging/log.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/service/dlp/dlp.h"
#include "core/hle/result.h"
#include "core/core.h"
#include "core/hle/kernel/process.h"
#include "core/hle/service/dlp/child_boot.h"
#include "core/hle/service/fs/fs_user.h"
#include "core/hle/service/sm/sm.h"
#include "core/hle/service/dlp/dlp_srvr.h"

SERIALIZE_EXPORT_IMPL(Service::DLP::DLP_SRVR)

namespace Service::DLP {

void DLP_SRVR::IsChild(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx, 0x0E, 1, 0);
    const auto pid = rp.Pop<u32>();
    auto& system = Core::System::GetInstance();
    const auto process = system.Kernel().GetProcessById(pid);
    const auto fs = system.ServiceManager().GetService<FS::FS_USER>("fs:USER");
    const auto title = fs ? fs->GetProgramID(pid) : 0;
    const bool child = process && process->codeset && process->codeset->program_id == title &&
                       IsChildTitle(title);

    auto rb = rp.MakeBuilder(2, 0);
    rb.Push(RESULT_SUCCESS);
    rb.Push<u32>(child ? 1 : 0);
}

void DLP_SRVR::Dispatch(Kernel::HLERequestContext& ctx) {
    session.Handle(ctx, Lifecycle::Role::Host);
}

DLP_SRVR::DLP_SRVR() : ServiceFramework("dlp:SRVR", 1) {
    static const FunctionInfo functions[] = {
        // clang-format off
        {0x00010183, &DLP_SRVR::Dispatch, "Initialize"},
        {0x00020000, &DLP_SRVR::Dispatch, "Finalize"},
        {0x00030000, &DLP_SRVR::Dispatch, "GetServerState"},
        {0x00040000, &DLP_SRVR::Dispatch, "GetEventDescription"},
        {0x00050080, &DLP_SRVR::Dispatch, "StartAccepting"},
        {0x00060000, &DLP_SRVR::Dispatch, "EndAccepting"},
        {0x00070000, &DLP_SRVR::Dispatch, "StartDistribution"},
        {0x000800C0, &DLP_SRVR::Dispatch, "SendWirelessRebootPassphrase"},
        {0x00090040, &DLP_SRVR::Dispatch, "AcceptClient"},
        {0x000A0040, &DLP_SRVR::Dispatch, "DisconnectClient"},
        {0x000B0042, &DLP_SRVR::Dispatch, "GetConnectingClients"},
        {0x000C0040, &DLP_SRVR::Dispatch, "GetClientInfo"},
        {0x000D0040, &DLP_SRVR::Dispatch, "GetClientState"},
        {0x000E0040, &DLP_SRVR::IsChild, "IsChild"},
        {0x000F0303, &DLP_SRVR::Dispatch, "InitializeWithName"},
        {0x00100000, &DLP_SRVR::Dispatch, "GetDupNoticeNeed"},
        // clang-format on
    };

    RegisterHandlers(functions);
}

} // namespace Service::DLP
