// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone software-presentation test. Uses only the paired generated NCCH files.
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <utility>
#include "common/detached_tasks.h"
#include "common/file_util.h"
#include "common/scope_exit.h"
#include "core/core.h"
#include "core/frontend/applets/default_applets.h"
#include "core/frontend/emu_window.h"
#include "core/hle/ipc.h"
#include "core/hle/kernel/hle_ipc.h"
#include "core/hle/kernel/kernel.h"
#include "core/hle/kernel/process.h"
#include "core/hle/service/apt/apt_a.h"
#include "core/hle/service/apt/apt_s.h"
#include "core/hle/service/apt/apt_u.h"
#include "core/hle/service/dlp/child_boot.h"
#include "core/hle/service/dlp/dlp_clnt.h"
#include "core/hle/service/nwm/nwm_uds.h"
#include "core/hle/service/nwm/uds_data.h"
#include "core/hle/service/dlp/dlp_srvr.h"
#include "core/hle/service/sm/sm.h"
#include "core/memory.h"
#include "core/settings.h"

namespace {
using Handoff = Service::DLP::ChildBootHandoff;
constexpr u64 Parent = 0x000400000ffac000;
constexpr u64 Child = 0x000400010ffac000;
constexpr Handoff::Mac Host{2, 1, 2, 3, 4, 5};
constexpr Handoff::Passphrase Phrase{10, 11, 12, 0, 14, 15, 16, 17, 18};
static_assert(!std::is_copy_constructible_v<Handoff>);
static_assert(!std::is_copy_assignable_v<Handoff>);

void Check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

class Window final : public Frontend::EmuWindow {
public:
    Window() { UpdateFramebufferLayout(400, 480); }
    void PollEvents() override {}
    void MakeCurrent() override {}
    void DoneCurrent() override {}
    void SwapBuffers() override {}
};

// An in-memory peer exercises the real guest IPC handlers and NWM packet drain.
struct BrowserPeer final : Network::RelayClient {
    bool nearby = false;
    u64 generation = 1;
    std::vector<ReceivedPacket> incoming;
    std::vector<Packet> sent;
    bool Connect(Config) override { return false; }
    void Disconnect() override { nearby = false; }
    bool IsNearby() const override { return nearby; }
    Status GetStatus() const override { return {State::Connected, Failure::None, generation}; }
    Mac GetLocalMac() const override { return {2, 5, 4, 3, 2, 1}; }
    bool TrySend(const Packet&) override { return false; }
    bool TrySendForGeneration(const Packet& packet, u64 expected) override {
        if (expected != generation || !nearby) return false;
        sent.push_back(packet);
        sent.back().transmitter = GetLocalMac();
        return true;
    }
    std::vector<ReceivedPacket> Drain(size_t) override { return std::exchange(incoming, {}); }
    void Push(const std::vector<u8>& bytes) {
        Packet packet;
        packet.kind = Cara::Relay::Kind::Data;
        packet.transmitter = Host;
        packet.destination = Cara::Relay::Broadcast;
        packet.channel = 1;
        packet.payload = Service::NWM::GenerateDataPayload(bytes, 1, 0xffff, 1, 0);
        incoming.push_back({1, std::move(packet), false});
        Network::Detail::NotifyRelayWork();
    }
};

void CheckBrowser(Core::System& system, BrowserPeer& peer) {
    using namespace Service::DLP;
    const auto service = system.ServiceManager().GetService<DLP_CLNT>("dlp:CLNT");
    Check(bool(service), "missing CLNT");
    auto& kernel = system.Kernel();
    auto block = kernel.CreateSharedMemory(kernel.GetCurrentProcess().get(), 0x4000,
        Kernel::MemoryPermission::ReadWrite, Kernel::MemoryPermission::ReadWrite);
    Check(block.Succeeded(), "CLNT shared memory");
    auto event = kernel.CreateEvent(Kernel::ResetType::OneShot);
    std::unique_ptr<Kernel::HLERequestContext> ctx;
    auto call = [&](u32 header, std::initializer_list<u32> args = {}) {
        ctx = std::make_unique<Kernel::HLERequestContext>(kernel, nullptr, nullptr);
        auto* words = ctx->CommandBuffer();
        words[0] = header;
        std::copy(args.begin(), args.end(), words + 1);
        if (header == 0x100c3) {
            words[5] = ctx->AddOutgoingHandle(block.Unwrap());
            words[6] = ctx->AddOutgoingHandle(event);
        }
        service->HandleSyncRequest(*ctx);
        Check((words[0] >> 16) == (header >> 16), "CLNT wrong response id");
        return words[1];
    };
    auto start = [&] { return call(0x50180, {Nearby::Channels, 0, 0, 0, 0, 0}); };
    Check(call(0x40000) != 0, "channel before Initialize");
    Check(call(0x100c3, {0x4000, 4, 0, IPC::CopyHandleDesc(1)}) != 0, "invalid handles");
    Check(!call(0x100c3, {0x4000, 4, 0, IPC::CopyHandleDesc(2)}), "CLNT Initialize");
    Check(call(0x100c3, {0x4000, 4, 0, IPC::CopyHandleDesc(2)}) != 0, "double Initialize");
    Check(!call(0x40000) && ctx->CommandBuffer()[2] == Nearby::Channels, "channel mask");
    Check(start() != 0 && peer.sent.empty(), "nonlocal peer");
    peer.nearby = true;
    Check(!start() && peer.sent.size() == 1 && start() != 0, "start or duplicate scan");
    Check(!call(0xe0000) && ctx->CommandBuffer()[2] == 0x02000000, "scan status");
    const auto query = Nearby::Body(peer.sent.front());
    Check(query && query->size() == 16, "missing discovery query");
    Advertisement ad{};
    ad.title_id = Child;
    ad.chunk_size = 1440;
    ad.transfer_size = 4096;
    ad.name = u"Test";
    const auto frames = Nearby::Respond(ad, *query);
    Check(bool(frames), "wildcard rejected");
    auto identity = Nearby::Prefix(Detail::Read32(*query, 4));
    identity.push_back(Nearby::Identity);
    identity.resize(identity.size() + sizeof(DLP_Username));
    peer.Push(identity);
    for (int i = 0; i < 3; ++i) peer.Push((*frames)[i]);
    Network::DrainRelayPackets(system);
    Check(event->ShouldWait(nullptr) && call(0x90040, {1}) != 0, "partial title");
    peer.Push(frames->back());
    Network::DrainRelayPackets(system);
    Check(!event->ShouldWait(nullptr), "missing title event");
    peer.Push(identity);
    peer.incoming.back().packet.transmitter = {2, 6, 7, 8, 9, 10};
    Network::DrainRelayPackets(system);
    Check(!call(0x90040, {1}) && ctx->CommandBuffer()[2] ==
          IPC::StaticBufferDesc(sizeof(DLPTitleInfo), 0), "title reply");
    DLPTitleInfo info{};
    const auto& bytes = ctx->GetStaticBuffer(0);
    Check(bytes.size() == sizeof(info), "title size");
    std::memcpy(&info, bytes.data(), sizeof(info));
    Check(info.mac_addr == Host && info.size == ad.transfer_size && info.title_short[0] == 'T',
          "title content");
    Check(call(0x90040, {0}) != 0 && !call(0x90040, {1}), "cursor");
    Check(!call(0x60000) && call(0x60000) != 0, "stop or duplicate stop");
    Check(!call(0xe0000) && ctx->CommandBuffer()[2] == 0x01000000, "idle status");
    Check(!call(0x70080, {0x03020102, 0x0504}) &&
          ctx->GetStaticBuffer(0).size() == sizeof(DLPServerInfo), "cached server");
    Check(!call(0x80100, {0x03020102, 0x0504, u32(Child), u32(Child >> 32)}), "cached title");
    const auto count = peer.sent.size();
    for (auto command : {0xb0100, 0xc0000, 0xd0100, 0x110000})
        Check(call(command, {0x03020102, 0x0504, u32(Child), u32(Child >> 32)}) != 0,
              "unsupported distribution command accepted");
    Check(peer.sent.size() == count, "unexpected download traffic");
    Check(call(0xa0080, {0, 0}) != 0 && !call(0xa0080, {0x03020102, 0x0504}) &&
          call(0x90040, {1}) != 0, "cached title deletion");
    Check(!start(), "restart");
    event->Clear();
    peer.Push(identity);
    for (const auto& frame : *frames) peer.Push(frame);
    Network::DrainRelayPackets(system);
    Check(event->ShouldWait(nullptr) && call(0x90040, {1}) != 0, "stale advertisement");
    ++peer.generation;
    Check(call(0xe0000) != 0, "stale generation");
    Check(!call(0x100c3, {0x4000, 4, 0, IPC::MoveHandleDesc(2)}) &&
          !call(0x20000) && call(0x40000) != 0, "finalize and cleanup");
    std::cout << "PASS CLNT local discovery, event, status, metadata, cleanup and download rejection\n";
}

bool ChildFlag(Core::System& system, u32 pid) {
    const auto service = system.ServiceManager().GetService<Service::DLP::DLP_SRVR>("dlp:SRVR");
    Check(bool(service), "missing DLP service");
    Kernel::HLERequestContext ctx(system.Kernel(), nullptr, nullptr);
    auto* words = ctx.CommandBuffer();
    words[0] = 0x000e0040;
    words[1] = pid;
    service->HandleSyncRequest(ctx);
    Check(words[0] == IPC::MakeHeader(14, 2, 0) && !words[1] && words[2] <= 1,
          "invalid IsChild response");
    return words[2] == 1;
}

template <typename T>
void ReadInfo(Core::System& system, const char* name, u32 size, bool populated) {
    auto service = system.ServiceManager().GetService<T>(name);
    Check(bool(service), "missing APT service");
    Kernel::HLERequestContext ctx(system.Kernel(), nullptr, nullptr);
    auto* words = ctx.CommandBuffer();
    words[0] = 0x00450040;
    words[1] = size;
    service->HandleSyncRequest(ctx);
    const std::vector<u8> expected{2, 1, 2, 3, 4, 5, 10, 11, 12, 0, 14, 15, 16, 17, 18, 0};
    const auto n = std::min<size_t>(size, expected.size());
    Check(words[0] == IPC::MakeHeader(0x45, 1, 2) && !words[1] &&
          words[2] == IPC::StaticBufferDesc(n, 0), "invalid APT response");
    const auto& bytes = ctx.GetStaticBuffer(0);
    Check(bytes.size() == n, "incorrect APT size");
    for (size_t i = 0; i < n; ++i)
        Check(bytes[i] == (populated ? expected[i] : 0), "incorrect APT byte");

    // Exercise the kernel's actual translation to the caller's static buffer.
    const auto process = system.Kernel().GetCurrentProcess();
    constexpr VAddr target = Memory::HEAP_VADDR_END - 256;
    std::array<u8, 18> guard{};
    guard.fill(0xa5);
    system.Memory().WriteBlock(*process, target - 1, guard.data(), guard.size());
    std::array<u32_le, IPC::COMMAND_BUFFER_LENGTH + 2> command{};
    command[IPC::COMMAND_BUFFER_LENGTH] = IPC::StaticBufferDesc(n, 0);
    command[IPC::COMMAND_BUFFER_LENGTH + 1] = target;
    Check(ctx.WriteToOutgoingCommandBuffer(command.data(), *process).IsSuccess(),
          "static buffer translation failed");
    Check(command[3] == target, "wrong static buffer destination");
    system.Memory().ReadBlock(*process, target - 1, guard.data(), guard.size());
    for (size_t i = 0; i < guard.size(); ++i)
        Check(guard[i] == (i && i <= n ? bytes[i - 1] : 0xa5), "APT output out of bounds");
}
}

int main(int argc, char** argv) try {
    if (argc != 4) return 2;
    Common::DetachedTasks tasks;
    const auto output = std::filesystem::absolute(argv[3]);
    Check(std::filesystem::create_directory(output), "requires a new isolated profile");
    FileUtil::SetUserPath(output.string() + "/");
    auto& settings = Settings::values;
    settings.is_new_3ds = false;
    settings.use_cpu_jit = settings.use_shader_jit = false;
    settings.use_hw_renderer = settings.use_hw_shader = false;
    settings.use_virtual_sd = true;
    settings.sink_id = "null";
    settings.region_value = Settings::REGION_VALUE_AUTO_SELECT;
    settings.resolution_factor = 1;
    settings.shared_font_type = Settings::SharedFontType::Auto;
    Settings::Apply();
    Frontend::RegisterDefaultApplets();
    Window window;
    auto& system = Core::System::GetInstance();
    Handoff wrong_boot(Child, Host, Phrase);
    for (int run = 0; run < 3; ++run) {
        const auto path = std::filesystem::absolute(argv[run ? 2 : 1]);
        auto peer = std::make_shared<BrowserPeer>();
        if (!run) Network::InstallRelaySession(peer);
        SCOPE_EXIT({ Network::InstallRelaySession(nullptr); });
        Check(system.Load(window, path.string()) == Core::System::ResultStatus::Success,
              "generated NCCH did not load");
        SCOPE_EXIT({ system.Shutdown(); });
        Check(system.GetTitleID() == (run ? Child : Parent), "incorrect title");
        if (!run) CheckBrowser(system, *peer);
        const u32 pid = system.Kernel().GetCurrentProcess()->process_id;
        Check(ChildFlag(system, pid) == (run != 0), "IsChild misclassified a process");
        Check(!ChildFlag(system, 0xffffffff), "unknown PID matched");
        ReadInfo<Service::APT::APT_U>(system, "APT:U", 16, false);
        Check(!wrong_boot.Apply(system), "wrong boot or stale attempt accepted");
        if (run != 1) continue;
        Check(!Handoff(Parent, Host, Phrase).Apply(system), "parent accepted");
        Check(!Handoff(Child + 16, Host, Phrase).Apply(system), "wrong child accepted");
        Check(!Handoff(Child, {}, Phrase).Apply(system), "missing host accepted");
        Check(!Handoff(Child, {1,1,1,1,1,1}, Phrase).Apply(system), "multicast accepted");
        Handoff source(Child, Host, Phrase);
        Handoff valid(std::move(source));
        Check(!source.Apply(system), "moved token accepted");
        Check(valid.Apply(system), "valid child rejected");
        Check(!valid.Apply(system) && !Handoff(Child, Host, {}).Apply(system), "replay accepted");
        ReadInfo<Service::APT::APT_U>(system, "APT:U", 16, true);
        ReadInfo<Service::APT::APT_S>(system, "APT:S", UINT32_MAX, true);
        ReadInfo<Service::APT::APT_A>(system, "APT:A", 7, true);
        ReadInfo<Service::APT::APT_U>(system, "APT:U", 0, true);
    }
    std::cout << "PASS generated parent/child/reboot, PID check, one-shot handoff and APT U/S/A\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
