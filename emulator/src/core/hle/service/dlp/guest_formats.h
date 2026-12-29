// SPDX-License-Identifier: GPL-2.0-or-later
// IPC layouts based on Azahar's DLP service (bfb6fce6), GPL-2.0-or-later.
// Copyright 2015-2026 Citra Emulator Project / Azahar Emulator Project
#pragma once

#include <array>
#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

#include "common/swap.h"

namespace Service::DLP {

// Little-endian guest IPC. These records are separate from the UDS wire protocol.
using DLP_Username = std::array<u16_le, 10>;

enum class DLP_Clt_State : u16 {
    NotInitialized = 0,
    Initialized = 1,
    Scanning = 2,
    Joined = 5,
    Downloading = 6,
    WaitingForServerReady = 7,
    Complete = 9,
    WaitingForAccept = 64,
};

enum class DLP_Srvr_State : u8 {
    NotInitialized = 0,
    Initialized = 1,
    Accepting = 2,
    WaitingForDistribution = 6,
    Distributing = 7,
    NeedToSendPassphrase = 8,
    Complete = 9,
};

enum class DLPSignalStrength : u8 { VeryWeak = 0, Weak = 1, Medium = 2, Strong = 3 };

struct DLPTitleInfo {
    u32_le unique_id{};
    u32_le variation{};
    std::array<u8, 6> mac_addr{};
    u16_le version{};
    std::array<u8, 16> age_ratings{};
    std::array<u16_le, 64> title_short{};
    std::array<u16_le, 128> title_long{};
    std::array<u16_le, 48 * 48> icon{}; // Tiled RGB565
    u32_le size{};
    u8 unk2{};
    u8 unk3{};
    u16_le padding{};

    std::vector<u8> ToBuffer() const {
        std::vector<u8> bytes(sizeof(*this));
        std::memcpy(bytes.data(), this, bytes.size());
        return bytes;
    }
};
static_assert(std::is_trivially_copyable_v<DLPTitleInfo> && sizeof(DLPTitleInfo) == 0x13a8);
static_assert(offsetof(DLPTitleInfo, title_short) == 0x20);
static_assert(offsetof(DLPTitleInfo, title_long) == 0xa0);
static_assert(offsetof(DLPTitleInfo, icon) == 0x1a0);
static_assert(offsetof(DLPTitleInfo, size) == 0x13a0);

struct DLPNodeInfo {
    u64_le friend_code_seed{};
    std::array<u16_le, 2> pad{};
    DLP_Username username{};
    u32_le unk1{};
    u32_le network_node_id{};
};
using DLPClientInfo = DLPNodeInfo;
static_assert(sizeof(DLPNodeInfo) == 0x28 && offsetof(DLPNodeInfo, username) == 0xc);
static_assert(offsetof(DLPNodeInfo, network_node_id) == 0x24);

struct DLPServerInfo {
    std::array<u8, 6> mac_addr{};
    u8 unk1{};
    DLPSignalStrength signal_strength{};
    u8 max_clients{};
    u8 clients_joined{};
    u16_le unk3{};
    u32_le padding{};
    std::array<DLPNodeInfo, 16> node_info{};
    u32_le unk4{};
    u32_le unk5{};

    std::vector<u8> ToBuffer() const {
        std::vector<u8> bytes(sizeof(*this));
        std::memcpy(bytes.data(), this, bytes.size());
        return bytes;
    }
};
static_assert(std::is_trivially_copyable_v<DLPServerInfo> && sizeof(DLPServerInfo) == 0x298);
static_assert(offsetof(DLPServerInfo, node_info) == 0x10);

struct DLPEventDescription {
    std::array<u8, 0x18> unk{};
};
static_assert(sizeof(DLPEventDescription) == 0x18);

// Payload after the result word of FKCL GetMyStatus and SRVR GetClientState.
// The first word packs the node ID, connected flag and client state.
struct DLPClientStatus {
    u16_le node_id{};
    u8 connected{};
    u8 state{};
    u32_le total_units{};
    u32_le transferred_units{};
    std::array<u32_le, 2> reserved{};
};
static_assert(sizeof(DLPClientStatus) == 0x14 && offsetof(DLPClientStatus, state) == 3);

} // namespace Service::DLP
