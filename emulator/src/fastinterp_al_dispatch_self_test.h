// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

static int VerifyFastInterpAlDispatch(Core::System& system) {
    using namespace Core::FastInterp;
    // Independent CPUs/timers exercise real decode and dispatch with identical
    // code/data. The oracle is the unchanged predicate entry and tick accounting.
    struct Fixture {
        Memory::MemorySystem memory;
        Core::Timing timing;
        std::array<u32,1024> words{};
        std::shared_ptr<Memory::PageTable> table = std::make_shared<Memory::PageTable>();
        std::unique_ptr<ARM_FastInterp> cpu;
        Fixture(Core::System& system, bool enabled) {
            table->attributes[1] = Memory::PageType::Memory;
            table->pointers[1] = TestMemory(words);
            memory.SetCurrentPageTable(table);
            cpu = std::make_unique<ARM_FastInterp>(system,memory,0,timing.GetTimer(0));
            DecodeRecordSelfTestAccess::ConfigureAlDispatch(*cpu,enabled);
            cpu->SetPageTable(table);
        }
    };
    std::array<std::unique_ptr<Fixture>,2> fixtures{
        std::make_unique<Fixture>(system,false),std::make_unique<Fixture>(system,true)};
    std::cout << "Relative dispatch active: " << DecodeRecordSelfTestAccess::RelativeActive() << '\n';
#if defined(__aarch64__) && !CARA_USE_RELATIVE_DISPATCH && !CARA_FASTINTERP_COMPACT_DECODED
    // Confirm the decoder selects the fast entry only for eligible operands.
    const char* setting = std::getenv("CARA_FASTINTERP_ALU_OPERANDS");
    const bool enabled = setting && std::strcmp(setting, "1") == 0;
    constexpr u16 first = 2 * static_cast<u16>(Opcode::OpcodeCount);
    constexpr u32 add = 0xe0812340u; // ADD r2, r1, r0, ASR #6
    constexpr u32 load = 0xe7d32002u; // LDRB r2, [r3, r2]
    unsigned asr_cases = 0;
    const auto failed_asr = [](int line) {
        std::cerr << "ADD ASR / LDRB mismatch at line " << line << '\n';
        return 1;
    };
    for (auto& fixture : fixtures) {
        auto& cpu = *fixture->cpu;
        auto& words = fixture->words;
        const auto decode = [&](u32 a, u32 b) {
            words[0] = a;
            words[1] = b;
            words[2] = 0xeafffffeu;
            cpu.SetCPSR(0x10);
            cpu.SetPC(0x1000);
            BasicBlock block{};
            block.start_pc = 0x1000;
            DecodeRecordSelfTestAccess::Decode(cpu, block, 0x1000);
            return block;
        };
        for (auto [a, b] : {std::pair{add ^ 0x100000u, load}, // ADDS
                            std::pair{add ^ 0x80u, load}, // ASR #7
                            std::pair{add ^ 0x40u, load}, // LSL
                            std::pair{add ^ 0xe0000000u, load}, // predicated
                            std::pair{add, load ^ 0x400000u}, // word
                            std::pair{add, load ^ 0x800000u}, // subtract
                            std::pair{add, load ^ 0x200000u}, // writeback
                            std::pair{add, load ^ 0x1000000u}, // post-index
                            std::pair{add, load ^ 0xe0000000u}, // predicated
                            std::pair{add, load ^ 0x80u}, // scaled
                            std::pair{add, load ^ 0x10000u}, // base aliases r2
                            std::pair{add, load ^ 0x1000u}, // different destination
                            std::pair{add, load ^ 1u}, // different offset
                            std::pair{add | 15u, load}, // PC source
                            std::pair{add, load | 0xf0000u}}) {
            const auto block = decode(a, b);
            for (unsigned i = 0; i < block.inst_count; ++i)
                if (block.instructions[i].dispatch_index >= first)
                    return failed_asr(__LINE__);
        }

        fixture->table->attributes[5] = Memory::PageType::Memory;
        fixture->table->pointers[5] = DecodeRecordSelfTestAccess::RegisterBacking(cpu);
        for (u32 a : {add, 0xe0822340u, 0xe0812342u, 0xe0822342u}) {
            const auto block = decode(a, load);
            if (block.inst_count != 3 || block.instructions[0].GetOpcode() != Opcode::Add ||
                block.instructions[1].GetOpcode() != Opcode::LdrB ||
                (enabled ? block.instructions[0].dispatch_index != first :
                           block.instructions[0].dispatch_index >= first))
                return failed_asr(__LINE__);
            const auto ticks = Core::TicksForInstruction(false, a) +
                               Core::TicksForInstruction(false, load) +
                               Core::TicksForInstruction(false, words[2]);
            for (u32 input : {0u, 1u, 63u, 64u, 0x80000000u, 0xffffffffu, 0x7fffffffu}) {
                for (u32 target : {0x1800u, 0x1fffu, 0x5008u}) {
                    for (u32 flags : {0x90000010u, 0x60000010u}) {
                        cpu.SetPC(0x1000);
                        cpu.SetCPSR(flags);
                        if (flags == 0x60000010u)
                            DecodeRecordSelfTestAccess::PendingCompare(cpu, 0x123u, 0x123u);
                        cpu.SetReg(0, input);
                        cpu.SetReg(1, 0xfffffffcu);
                        cpu.SetReg(2, input);
                        const u32 lhs = cpu.GetReg((a >> 16) & 15);
                        const u32 index = lhs + (input >> 6) + ((input >> 31) ? 0xfc000000u : 0u);
                        cpu.SetReg(3, target - index);
                        words[512] = 0xab;
                        words[1023] = 0x63000000;
                        const u32 expected = target == 0x5008 ? index & 255u :
                                             target == 0x1800 ? 0xabu : 0x63u;
                        auto run = block;
                        if (DecodeRecordSelfTestAccess::ExecuteOnce(cpu, run) != ticks ||
                            cpu.GetReg(2) != expected || cpu.GetReg(3) != target - index ||
                            cpu.GetReg(0) != input || cpu.GetReg(1) != 0xfffffffcu ||
                            cpu.GetCPSR() != flags || cpu.GetPC() != 0x1008)
                            return failed_asr(__LINE__);
                        ++asr_cases;
                    }
                }
            }
        }
        fixture->table->pointers[5] = nullptr;
        fixture->table->attributes[5] = Memory::PageType::Unmapped;
        auto block = decode(add, load);
        cpu.SetReg(0, 0xffffffffu);
        cpu.SetReg(1, 0x11);
        cpu.SetReg(3, 0x5ff0);
        const auto before = fixture->timing.GetTimer(0)->GetDowncount();
        cpu.Step();
        if (cpu.GetPC() != 0x1004 || cpu.GetReg(2) != 0x10 ||
            before - fixture->timing.GetTimer(0)->GetDowncount() != Core::TicksForInstruction(false, add))
            return 1;
        struct Device final : Memory::MMIORegion {
            ARM_FastInterp& cpu;
            bool fail = false;
            unsigned reads = 0;
            explicit Device(ARM_FastInterp& c) : cpu(c) {}
            bool IsValidAddress(VAddr a) override { return a >= 0x6000 && a < 0x7000; }
            u8 Read8(VAddr a) override {
                if (a != 0x6000 || cpu.GetReg(2) != 0x10)
                    throw std::logic_error("Wrong ADD temporary or address");
                ++reads;
                if (fail)
                    throw std::runtime_error("MMIO read failed");
                return 0x7e;
            }
            u16 Read16(VAddr) override { return 0; }
            u32 Read32(VAddr) override { return 0; }
            u64 Read64(VAddr) override { return 0; }
            bool ReadBlock(VAddr,void*,std::size_t) override { return false; }
            void Write8(VAddr,u8) override {}
            void Write16(VAddr,u16) override {}
            void Write32(VAddr,u32) override {}
            void Write64(VAddr,u64) override {}
            bool WriteBlock(VAddr,const void*,std::size_t) override { return false; }
        };
        auto device = std::make_shared<Device>(cpu);
        fixture->memory.MapIoRegion(*fixture->table, 0x6000, 4096, device);
        for (bool fail : {false, true}) {
            cpu.SetPC(0x1000);
            cpu.SetCPSR(0xb0000010u);
            cpu.SetReg(2, 0x77);
            device->fail = fail;
            device->reads = 0;
            bool caught = false;
            u64 ticks = 0;
            try {
                ticks = DecodeRecordSelfTestAccess::ExecuteWithoutStep(cpu, block);
            } catch (const std::runtime_error&) {
                caught = true;
            }
            if (device->reads != 1 || caught != fail || cpu.GetReg(2) != (fail ? 0x10 : 0x7e) ||
                cpu.GetCPSR() != 0xb0000010u || (!fail && (cpu.GetPC() != 0x1008 ||
                ticks != Core::TicksForInstruction(false, add) + Core::TicksForInstruction(false, load) +
                         Core::TicksForInstruction(false, words[2]))))
                return failed_asr(__LINE__);
        }
        fixture->memory.UnmapRegion(*fixture->table, 0x6000, 4096);
        u64 digest = 1469598103934665603ull;
        const auto mix = [&](u64 n) { digest = (digest ^ n) * 1099511628211ull; };
        for (u32 prefix : {0u, 1u, 15u, 29u, 30u, 31u}) {
            words.fill(0xe1a05005u);
            words[512] = 0x79;
            words[prefix] = add;
            words[prefix + 1] = load;
            words[prefix + 2] = 0xe2844001u;
            words[prefix + 3] = 0xea000000u | (u32(-s32(prefix + 5)) & 0xffffffu);
            cpu.ClearInstructionCache();
            cpu.SetCPSR(0x90000010);
            cpu.SetPC(0x1000);
            cpu.SetReg(0, 0xffffff80u);
            cpu.SetReg(1, 18);
            cpu.SetReg(2, 7);
            cpu.SetReg(3, 0x17f0);
            cpu.SetReg(4, 0);
            for (unsigned slice = 0; slice < 64; ++slice) {
                constexpr unsigned budgets[] = {1, 2, 3, 4, 5, 31, 32, 127};
                auto timer = fixture->timing.GetTimer(0);
                timer->Advance(budgets[slice % 8]);
                const auto start = timer->GetDowncount();
                cpu.Run();
                mix(start - timer->GetDowncount());
                for (unsigned r = 0; r < 16; ++r)
                    mix(cpu.GetReg(r));
                mix(cpu.GetCPSR());
                if (slice == 32) {
                    words[prefix + 1] = 0xe3a02042u;
                    cpu.InvalidateCacheRange(0x1004 + prefix * 4, 4);
                }
            }
        }
        std::cout << "ASR_BUDGET " << digest << '\n';
        cpu.ClearInstructionCache();
        // Run through both mode changes in the same cache slot. The low
        // halfword of ADD is Thumb MOVS r3,#64, and the high half branches.
        words.fill(0xeafffffeu);
        words[0] = add;
        words[1] = load;
        words[512] = 0x79;
        using Access = DecodeRecordSelfTestAccess;
        Access::ConfigureBLRunChain(cpu, true);
        cpu.SetCPSR(0x10);
        auto* changed = Access::Allocate(cpu, 0x1000);
        const auto expected_dispatch = changed->instructions[0].dispatch_index;
        for (bool thumb : {true, false, true, false}) {
            changed->exec_count = HOT_BLOCK_THRESHOLD + 20;
            changed->SetHot();
            changed->SetReoptimized();
            changed->chain_target = changed;
            changed->secondary_slot = 0;
            cpu.SetCPSR(thumb ? 0x30u : 0x10u);
            cpu.SetReg(0, 0xffffffc0u);
            cpu.SetReg(1, 0x11);
            cpu.SetReg(3, 0x17f0);
            cpu.SetPC(0x1000 | unsigned(thumb));
            fixture->timing.GetTimer(0)->Advance(1);
            cpu.Run();
            if (changed->IsThumb() != thumb || changed->IsHot() || changed->IsReoptimized() ||
                changed->exec_count != 1 || changed->chain_target ||
                changed->secondary_slot != INVALID_BLOCK_SLOT ||
                (thumb ? cpu.GetReg(3) != 64 :
                         (cpu.GetReg(2) != 0x79 || changed->instructions[0].dispatch_index != expected_dispatch)))
                return failed_asr(__LINE__);
        }
        const auto* budget = std::getenv("CARA_FASTINTERP_CHAIN_BUDGET");
        Access::ConfigureBLRunChain(cpu, budget && std::strcmp(budget, "1") == 0);

        words.fill(0);
    }
    std::cout << asr_cases << " ASR byte cases plus decline, Step, MMIO, and alias checks passed\n";
#endif

    // ORR r2,r3,r0,shift with r3=0 isolates operand 2. The oracle shifts
    // one bit at a time, including the special immediate zero encodings.
    unsigned shift_cases = 0;
    for (auto& fixture : fixtures) {
        auto& cpu = *fixture->cpu;
        fixture->words[1] = 0xeafffffe; // B . at 0x1004
        for (bool by_register : {false, true}) {
            for (unsigned kind = 0; kind < 4; ++kind) {
                for (unsigned amount = 0; amount < (by_register ? 256u : 32u); ++amount) {
                    const u32 raw = 0xe1832000u | (kind << 5) |
                                    (by_register ? 0x110u : amount << 7);
                    fixture->words[0] = raw;
                    cpu.SetCPSR(0x10);
                    cpu.SetPC(0x1000);
                    BasicBlock block{};
                    block.start_pc = 0x1000;
                    DecodeRecordSelfTestAccess::Decode(cpu, block, 0x1000);
                    const u64 expected_ticks = Core::TicksForInstruction(false, raw) +
                        Core::TicksForInstruction(false, fixture->words[1]);
                    for (u32 value : {0u, 1u, 0x80000000u, 0xffffffffu, 0x9567ace1u}) {
                        for (u32 flags : {0x90000010u, 0xb0000010u}) {
                            u32 expected = value;
                            unsigned count = amount;
                            if (!by_register && !amount) {
                                if (kind == 1 || kind == 2) count = 32;
                                if (kind == 3) expected = (value >> 1) | ((flags & 0x20000000u) << 2);
                            }
                            for (unsigned i = 0; i < count; ++i) {
                                switch (kind) {
                                case 0: expected <<= 1; break;
                                case 1: expected >>= 1; break;
                                case 2: expected = (expected >> 1) | (expected & 0x80000000u); break;
                                case 3: expected = (expected >> 1) | (expected << 31); break;
                                }
                            }
                            cpu.SetCPSR(flags);
                            cpu.SetPC(0x1000);
                            cpu.SetReg(0, value);
                            cpu.SetReg(1, 0x12340000u | amount);
                            cpu.SetReg(2, ~expected);
                            cpu.SetReg(3, 0);
                            const auto ticks = DecodeRecordSelfTestAccess::ExecuteOnce(cpu, block);
                            if (cpu.GetReg(2) != expected || cpu.GetCPSR() != flags ||
                                cpu.GetPC() != 0x1004 || ticks != expected_ticks) {
                                std::cerr << "Shift mismatch kind=" << kind << " amount=" << amount
                                          << " register=" << by_register << " ticks=" << ticks
                                          << " expected ticks=" << expected_ticks << '\n';
                                return 1;
                            }
                            ++shift_cases;
                        }
                    }
                }
            }
        }
    }
    std::cout << shift_cases << " shifted ORR value/flags/PC/ticks cases passed\n";
    const std::array<u32,20> instructions{
        0x01a00001, // MOV r0,r1
        0x02810003, // ADD r0,r1,#3
        0x02910003, // ADDS r0,r1,#3
        0x02510003, // SUBS r0,r1,#3
        0x00010003, // AND r0,r1,r3
        0x01810003, // ORR r0,r1,r3
        0x01b00081, // MOVS r0,r1,LSL #1
        0x01510003, // CMP r1,r3
        0x03110001, // TST r1,#1
        0x00b10003, // ADCS r0,r1,r3
        0x00d10003, // SBCS r0,r1,r3
        0x00000391, // MUL r0,r1,r3
        0x05920000, // LDR r0,[r2]
        0x05821000, // STR r1,[r2]
        0x05d20000, // LDRB r0,[r2]
        0x05c21000, // STRB r1,[r2]
        0x08b20011, // LDMIA r2!,{r0,r4}
        0x08a20012, // STMIA r2!,{r1,r4}
        0x0e000a10, // VMOV s0,r0
        0x0e100a10  // VMOV r0,s0
    };
    struct Result {
        std::array<u32,16> regs{};std::array<u32,64> vfp{};
        std::array<u32,1024> words{};u32 cpsr{};u64 ticks{};
        bool operator==(const Result&) const = default;
    };
    unsigned cases=0;
    for(u32 raw:instructions) for(unsigned cond=0;cond<15;++cond)
        for(unsigned flags=0;flags<16;++flags) for(bool step:{false,true}) {
        std::array<Result,2> results;
        for(unsigned mode=0;mode<2;++mode) {
            auto& f=*fixtures[mode];auto& cpu=*f.cpu;
            f.words.fill(0xeafffffe);f.words[0]=(cond<<28)|raw;
            f.words[512]=0x12345678;f.words[513]=0x87654321;
            cpu.ClearInstructionCache();cpu.SetCPSR((flags<<28)|0x10);
            for(unsigned r=0;r<15;++r)cpu.SetReg(r,0x80000000u+r);
            cpu.SetReg(2,0x1800);cpu.SetPC(0x1000);
            for(unsigned r=0;r<64;++r)cpu.SetVFPReg(r,0x3f800000+r);
            if(step) {
                const auto before=f.timing.GetTimer(0)->GetDowncount();cpu.Step();
                results[mode].ticks=before-f.timing.GetTimer(0)->GetDowncount();
            } else {
                BasicBlock block{};block.start_pc=0x1000;
                DecodeRecordSelfTestAccess::Decode(cpu,block,0x1000);
                for(unsigned i=0;i<=block.inst_count;++i) {
                    const auto& inst=block.instructions[i];
                    const u16 expected=static_cast<u16>(inst.GetOpcode())+
                        ((mode&&inst.cond==14)?static_cast<u16>(Opcode::OpcodeCount):0);
                    if(inst.dispatch_index!=DecodeRecordSelfTestAccess::Encoded(expected)) {std::cerr<<"AL dispatch index mismatch\n";return 1;}
                }
                results[mode].ticks=DecodeRecordSelfTestAccess::ExecuteOnce(cpu,block);
            }
            auto& result=results[mode];
            for(unsigned r=0;r<16;++r)result.regs[r]=cpu.GetReg(r);
            for(unsigned r=0;r<64;++r)result.vfp[r]=cpu.GetVFPReg(r);
            result.cpsr=cpu.GetCPSR();result.words=f.words;
        }
        if(results[0]!=results[1]) {
            std::cerr<<"AL dispatch differential mismatch raw="<<std::hex<<raw
                     <<" cond="<<cond<<" flags="<<flags<<" step="<<step<<'\n';return 1;
        }
        ++cases;
    }
    // A32 memory transfers with Rn=r1, Rm=r0 and Rt=r2. Precompute the
    // expected offsets independently of the shifter, including -INT32_MIN.
    struct Transfer { u32 opcode, r2, word; };
    constexpr Transfer transfers[] = {
        {0xe6112000, 0x7654fedc, 0x7654fedc}, // LDR
        {0xe6012000, 0x12345678, 0x12345678}, // STR
        {0xe6512000, 0x000000dc, 0x7654fedc}, // LDRB
        {0xe6412000, 0x12345678, 0x7654fe78}, // STRB
        {0xe01120b0, 0x0000fedc, 0x7654fedc}, // LDRH
        {0xe00120b0, 0x12345678, 0x76545678}, // STRH
        {0xe01120d0, 0xffffffdc, 0x7654fedc}, // LDRSB
        {0xe01120f0, 0xfffffedc, 0x7654fedc}, // LDRSH
        {0xe00120d0, 0x7654fedc, 0x7654fedc}, // LDRD
        {0xe00120f0, 0x12345678, 0x12345678}, // STRD
    };
    struct Offset { u32 bits, source, shifted; };
    constexpr Offset offsets[] = {
        {0, 4, 4}, {0, 0x80000000, 0x80000000}, // LSL #0
        {0x100, 3, 12}, {0x100, 0x20000000, 0x80000000}, // LSL #2
        {0x120, 0x80000000, 0x20000000}, // LSR #2
        {0x140, 0x80000000, 0xe0000000}, // ASR #2
        {0x060, 8, 0x80000004}, // RRX, C=1
    };
    unsigned memory_cases = 0;
    for (auto& fixture : fixtures) {
        auto& cpu = *fixture->cpu;
        auto timer = fixture->timing.GetTimer(0);
        for (const auto& op : transfers) for (const auto& off : offsets) {
            if (off.bits && !(op.opcode & 0x04000000)) continue; // unscaled transfers
            for (bool add : {false, true}) for (u32 mode : {0u, 0x01000000u, 0x01200000u}) {
                const u32 raw = op.opcode | off.bits | mode | (u32(add) << 23);
                const u32 delta = add ? off.shifted : 0u - off.shifted;
                const u32 base = mode ? 0x1800u - delta : 0x1800u;
                const u32 writeback = mode == 0x01000000 ? base : base + delta;
                fixture->words[0] = raw;
                fixture->words[512] = 0x7654fedc;
                fixture->words[513] = 0x87654321;
                auto expected = fixture->words;
                expected[512] = op.word;
                if (op.opcode == 0xe00120f0) expected[513] = 0xabcdef01;
                cpu.SetCPSR(0xb0000010);
                cpu.SetPC(0x1000);
                cpu.SetReg(0, off.source);
                cpu.SetReg(1, base);
                cpu.SetReg(2, 0x12345678);
                cpu.SetReg(3, 0xabcdef01);
                const auto before = timer->GetDowncount();
                cpu.Step();
                if (fixture->words != expected || cpu.GetReg(0) != off.source ||
                    cpu.GetReg(1) != writeback || cpu.GetReg(2) != op.r2 ||
                    cpu.GetReg(3) != (op.opcode == 0xe00120d0 ? 0x87654321u : 0xabcdef01u) ||
                    cpu.GetPC() != 0x1004 || cpu.GetCPSR() != 0xb0000010 ||
                    before - timer->GetDowncount() != static_cast<s64>(Core::TicksForInstruction(false, raw))) {
                    std::cerr << "Register transfer mismatch raw=" << std::hex << raw
                              << " base=" << base << " rm=" << off.source << std::dec << '\n';
                    return 1;
                }
                ++memory_cases;
            }
        }
    }
    std::cout << memory_cases << " register-offset memory/writeback/flags/PC/tick cases passed\n";
    // A conditional instruction must still materialize pending lazy flags;
    // an AL entry must bypass the gate without discarding that pending state.
    for(unsigned cond=0;cond<15;++cond) for(u32 a:{0u,1u,0x80000000u,0xffffffffu}) {
        std::array<Result,2> results;
        for(unsigned mode=0;mode<2;++mode) {
            auto& f=*fixtures[mode];auto& cpu=*f.cpu;
            f.words.fill(0xeafffffe);f.words[0]=(cond<<28)|0x01a00001;
            cpu.SetCPSR(0x10);cpu.SetPC(0x1000);cpu.SetReg(0,17);cpu.SetReg(1,42);
            BasicBlock block{};block.start_pc=0x1000;
            DecodeRecordSelfTestAccess::Decode(cpu,block,0x1000);
            DecodeRecordSelfTestAccess::PendingCompare(cpu,a,1);
            results[mode].ticks=DecodeRecordSelfTestAccess::ExecuteOnce(cpu,block);
            results[mode].regs[0]=cpu.GetReg(0);results[mode].cpsr=cpu.GetCPSR();
        }
        if(results[0]!=results[1]) {std::cerr<<"AL pending flags mismatch\n";return 1;}
        ++cases;
    }
    // Hot-loop opcode rewrites must refresh the dispatch index, including
    // synthetic records not emitted by the ordinary final decode pass.
    for(unsigned mode=0;mode<2;++mode) for(Opcode opcode:{Opcode::ThumbFusedSubsBcc,
            Opcode::ThumbFusedCmpRegBcc,Opcode::FusedSubsBcc}) {
        BasicBlock block{};block.start_pc=0x1000;block.inst_count=1;
        auto& inst=block.instructions[0];inst.SetOpcode(opcode);inst.cond=14;
        inst.fused.branch_cond=1;inst.fused.branch_target=0x1000;
        DecodeRecordSelfTestAccess::Reoptimize(*fixtures[mode]->cpu,block);
        if(inst.GetOpcode()==opcode || inst.dispatch_index!=DecodeRecordSelfTestAccess::Encoded(
            static_cast<u16>(inst.GetOpcode())+(mode?static_cast<u16>(Opcode::OpcodeCount):0))) {
            std::cerr<<"AL hot rewrite index mismatch\n";return 1;
        }
        ++cases;
    }
    std::cout<<"AL dispatch differential cases="<<cases<<"; 20-byte records retained\n";
    return 0;
}
