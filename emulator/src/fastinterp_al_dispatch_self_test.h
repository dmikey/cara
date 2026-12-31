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
