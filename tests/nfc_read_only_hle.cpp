// SPDX-License-Identifier: GPL-2.0-or-later
// Offline NFC service checks. Start the generated ARM test ELF in an empty user directory.
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include "common/detached_tasks.h"
#include "common/file_util.h"
#include "common/scope_exit.h"
#include "core/core.h"
#include "core/frontend/applets/default_applets.h"
#include "core/frontend/emu_window.h"
#include "core/hle/ipc.h"
#include "core/hle/kernel/hle_ipc.h"
#include "core/hle/kernel/kernel.h"
#include "core/hle/kernel/thread.h"
#include "core/hle/service/nfc/nfc_m.h"
#include "core/hle/service/nfc/nfc_u.h"
#include "core/hle/service/sm/sm.h"
#include "core/settings.h"

namespace {
class Window final : public Frontend::EmuWindow {
public:
    Window() { UpdateFramebufferLayout(400, 480); }
    void PollEvents() override {}
    void MakeCurrent() override {}
    void DoneCurrent() override {}
    void SwapBuffers() override {}
};

void Check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void Test(Core::System& system) {
    using namespace Service::NFC;
    auto user = system.ServiceManager().GetService<NFC_U>("nfc:u");
    auto manager = system.ServiceManager().GetService<NFC_M>("nfc:m");
    Check(user && manager, "Missing NFC service");
    auto threads = system.Kernel().GetCurrentThreadManager().GetThreadList();
    Check(!threads.empty(), "No test thread");
    auto send = [&](Module::Interface& service, u32 header, bool unsupported = false) {
        Kernel::HLERequestContext ctx(system.Kernel(), nullptr, threads.front());
        auto* words = ctx.CommandBuffer();
        std::fill_n(words, IPC::COMMAND_BUFFER_LENGTH, 0u);
        words[0] = header;
        if (header == 0x00010040) words[1] = 1;
        service.HandleSyncRequest(ctx);
        if (unsupported) {
            Check(words[0] == IPC::MakeHeader(header >> 16, 1, 0), "Bad NFC reply header");
            Check(words[1] == UnimplementedFunction(ErrorModule::NFC).raw,
                  "Unsupported NFC operation did not return a permanent NFC error");
        } else {
            Check(words[1] == 0, "Existing scan operation failed");
        }
        return words[2];
    };
    auto reject = [&] {
        for (u32 cmd : {0x00090002, 0x00130040, 0x00140384, 0x00150040, 0x00160242, 0x00190000}) {
            send(*user, cmd, true);
            send(*manager, cmd, true);
        }
        send(*manager, 0x04040A40, true);
    };
    reject();
    send(*user, 0x00010040);
    send(*user, 0x00050040);
    user->PresentFigure({1, 2, 3, 4, 5, 6, 7}, {9, 2, 3, 4, 5, 6, 7});
    send(*user, 0x00110000);
    send(*user, 0x00070000);
    const auto before = send(*user, 0x001B0000);
    reject();
    Check(before != 0 && send(*manager, 0x001B0000) == before, "Figure changed");
    user->RemoveAmiibo();
    reject();
    Check(send(*user, 0x000D0000) == static_cast<u32>(TagState::TagOutOfRange),
          "Tag removal not preserved");
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 3) return 2;
    Common::DetachedTasks tasks;
    auto output = std::filesystem::absolute(argv[2]) / "userdata";
    Check(std::filesystem::create_directories(output), "Use an empty test directory");
    FileUtil::SetUserPath(output.string() + "/");
    auto& settings = Settings::values;
    settings.use_cpu_jit = settings.use_shader_jit = false;
    settings.use_hw_renderer = settings.use_hw_shader = false;
    settings.sink_id = "null";
    settings.region_value = Settings::REGION_VALUE_AUTO_SELECT;
    settings.resolution_factor = 1;
    Settings::Apply();
    Frontend::RegisterDefaultApplets();
    Window window;
    auto& system = Core::System::GetInstance();
    Check(system.Load(window, std::filesystem::absolute(argv[1]).string()) ==
              Core::System::ResultStatus::Success, "Generated ELF load failed");
    SCOPE_EXIT({ system.Shutdown(); });
    Test(system);
    std::cout << "PASS NFC read-only service checks\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
