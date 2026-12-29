// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <CommonCrypto/CommonDigest.h>
#include <CoreFoundation/CoreFoundation.h>
#include <charconv>
#include <functional>
#include <string_view>
#include <fcntl.h>
#include <random>
#include <stdexcept>
#include <unistd.h>
#include "common/cia_rom.h"
#include "core/hle/service/dlp/child_boot.h"
#include "core/hle/service/dlp/child_transfer.h"
#include "core/hle/service/nwm/nwm_uds.h"
#include "core/hle/service/nwm/uds_data.h"

namespace Frontend::Apple {
// Diagnostic-only. The expected identity and digest come from the local
// operator, never from an advertisement or a transferred file.
class DownloadPlay {
    using Link = Network::RelayClient;
    using Bytes = Cara::Relay::Bytes;
    using Clock = Service::DLP::Nearby::Clock;
    std::shared_ptr<Link> link;
    std::uint64_t generation{}, title{};
    std::uint32_t nonce{};
    std::string folder, path;
    std::optional<FileUtil::ScopedDlpChildLaunch> scope;
    std::optional<Service::DLP::ChildBootHandoff> handoff;
    bool joined{}, started{};

    bool Send(const Bytes& bytes) {
        Link::Packet packet;
        packet.kind = Cara::Relay::Kind::Data;
        packet.channel = 1;
        packet.destination = Cara::Relay::Broadcast;
        packet.payload = Service::NWM::GenerateDataPayload(bytes, 1, 0xffff, 1, 0);
        return link->TrySendForGeneration(packet, generation);
    }
    bool Control(std::uint8_t type) {
        auto bytes = Service::DLP::Nearby::Prefix(nonce);
        bytes.push_back(type);
        if (type == Service::DLP::Nearby::Join) {
            for (auto c : std::string("Guest")) {
                bytes.push_back(c);
                bytes.push_back(0);
            }
            bytes.resize(29);
        }
        return Send(bytes);
    }
    void Stage(Service::DLP::Frame data, std::string_view expected) {
        unsigned char digest[CC_SHA256_DIGEST_LENGTH]{};
        CC_SHA256(data.data(), static_cast<CC_LONG>(data.size()), digest);
        std::string hex;
        for (auto byte : digest) {
            hex += "0123456789abcdef"[byte >> 4];
            hex += "0123456789abcdef"[byte & 15];
        }
        if (hex != expected)
            throw std::runtime_error("Download Play child did not match the approved file");
        const char* tmp = std::getenv("TMPDIR");
        if (!tmp || tmp[0] != '/')
            throw std::runtime_error("Missing private temporary directory");
        auto name = std::string(tmp) + "/cara-child-XXXXXX";
        if (!mkdtemp(name.data()))
            throw std::runtime_error("Cannot create temporary Download Play folder");
        folder = name;
        path = folder + "/child.cia";
        int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) {
            path.clear();
            throw std::runtime_error("Cannot stage Download Play child");
        }
        while (!data.empty()) {
            const auto count = write(fd, data.data(), data.size());
            if (count <= 0) break;
            data = data.subspan(count);
        }
        if (close(fd) || !data.empty() || !scope.emplace(path, title))
            throw std::runtime_error("Unsupported Download Play child");
    }
public:
    ~DownloadPlay() {
        if (joined && !started) Control(Service::DLP::Nearby::Leave);
        scope.reset();
        if (!path.empty()) unlink(path.c_str());
        if (!folder.empty()) rmdir(folder.c_str());
    }
    struct Observer {
        std::function<bool()> cancelled;
        std::function<bool(const Service::DLP::Advertisement&)> confirm;
        std::function<void(unsigned)> progress;
    };
    const char* Receive(std::shared_ptr<Link> session, Observer observer = {}) {
        using namespace Service::DLP::Nearby;
        using namespace std::chrono_literals;
        const auto id = std::getenv("CARA_DLP_CHILD_ID");
        const auto hash = std::getenv("CARA_DLP_CHILD_SHA256");
        nonce = std::random_device{}() | 1;
        Scan scan;
        if (id) {
            if (std::string_view(id).size() != 16 ||
                std::from_chars(id, id+16, title, 16).ptr != id+16 || !scan.Begin(nonce, title))
                throw std::runtime_error("Invalid Download Play title ID");
        } else if (!observer.confirm || !scan.BeginAny(nonce)) {
            throw std::runtime_error("Choose a Download Play title first");
        }
        unsigned reported = 101;
        link = std::move(session);
        generation = link->GetStatus().generation;
        Link::Mac host{};
        ChildTransfer transfer;
        enum class Phase { ScanHost, Download, Admission, Ready, LaunchChild };
        auto phase = Phase::ScanHost;
        std::uint64_t expected{};
        const auto deadline = Clock::now() + 3min;
        while (Clock::now() < deadline) {
            if (observer.cancelled && observer.cancelled()) {
                if (phase == Phase::Download) transfer.Cancel();
                throw std::runtime_error("Download Play cancelled");
            }
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.002, true);
            const auto status = link->GetStatus();
            if (status.generation != generation || status.state == Link::State::Failed ||
                status.state == Link::State::Disconnected)
                throw std::runtime_error("Download Play disconnected");
            if (!link->IsNearby()) continue;
            const auto now = Clock::now();
            if (phase == Phase::ScanHost) {
                if (auto query = scan.Poll(now)) Send(*query);
            } else if (!transfer.Pump(now)) {
                throw std::runtime_error("Download Play transfer interrupted");
            }
            for (auto& envelope : link->Drain()) {
                const auto& packet = envelope.packet;
                if (envelope.peer_left)
                    throw std::runtime_error("Download Play host left");
                if (phase != Phase::ScanHost && IsTransferPacket(packet)) {
                    const bool handled = transfer.Receive(packet);
                    if (transfer.Failed())
                        throw std::runtime_error("Invalid Download Play transfer");
                    if (phase != Phase::Download) {
                        // A repeated final chunk means the last ACK may have been lost.
                        if (handled && phase == Phase::Admission)
                            Control(Join);
                        continue;
                    }
                    if (transfer.Pending() && (!hash || std::string_view(hash).size()!=64)) {
                        transfer.Cancel();
                        throw std::runtime_error("This guest game has not been verified for this device.");
                    }
                    if (transfer.Pending() && (transfer.Size() != expected || !transfer.Accept()))
                        throw std::runtime_error("Invalid Download Play offer");
                    if (handled && observer.progress && transfer.Size()) {
                        const unsigned percent = 100ULL * transfer.Transferred() / transfer.Size();
                        if (percent != reported) observer.progress(reported = percent);
                    }
                    if (transfer.Complete()) {
                        Stage(transfer.Data(), hash);
                        if (!Control(Join)) throw std::runtime_error("Cannot join Download Play");
                        phase = Phase::Admission;
                    }
                    continue;
                }
                auto frame = Body(packet);
                if (!frame || frame->size() <= PrefixSize ||
                    Service::DLP::Detail::Read32(*frame,4) != nonce) continue;
                if (phase == Phase::ScanHost) {
                    if (!scan.Accept(*frame, packet.transmitter, now)) continue;
                    const auto& found = *scan.Result(now);
                    if (observer.confirm && !observer.confirm(found))
                        throw std::runtime_error("Download Play cancelled");
                    title = found.title_id;
                    host = packet.transmitter;
                    expected = std::uint64_t(scan.Result(now)->transfer_size) + 0x3ac0;
                    if (expected > ChildTransfer::MaxSize ||
                        !transfer.Listen(link, host, nonce, title) || !Control(RequestChild))
                        throw std::runtime_error("Cannot request Download Play child");
                    joined = true;
                    phase = Phase::Download;
                    continue;
                }
                if (packet.transmitter != host) continue;
                const auto type = (*frame)[PrefixSize];
                if (type == Encrypted)
                    throw std::runtime_error("This game's Download Play package is encrypted. Use a full copy on each device.");
                if (type == Unavailable || type == Leave)
                    throw std::runtime_error("Download Play is unavailable on this host");
                if (phase == Phase::Admission && type == Admit && frame->size() == 9)
                    phase = Phase::Ready;
                else if (phase == Phase::Ready && type == ReadyCheck && frame->size() == 9 && Control(HasCopy))
                    phase = Phase::LaunchChild;
                else if (phase == Phase::LaunchChild && type == Launch && frame->size() == 18) {
                    Service::DLP::ChildBootHandoff::Passphrase pass{};
                    std::copy_n(frame->begin()+9, pass.size(), pass.begin());
                    handoff.emplace(title, host, pass);
                    return path.c_str();
                }
            }
        }
        throw std::runtime_error("Download Play timed out");
    }
    void Start(Core::System& system) {
        if (!link || !link->IsNearby() || link->GetStatus().generation != generation)
            throw std::runtime_error("The nearby host disconnected during launch.");
        if (!handoff || !handoff->Apply(system))
            throw std::runtime_error("Could not verify the running guest game.");
        if (!Control(Service::DLP::Nearby::Received))
            throw std::runtime_error("Could not confirm launch with the host.");
        started = true;
    }
};
} // namespace Frontend::Apple
