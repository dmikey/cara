// GPL-2.0-or-later. New actual scalar-path regression checks; no ROM or GPU.
// Included after the existing state serialization helpers, without rerunning
// their closed shader-stream suite.
namespace {
struct CompletionReferenceHooks final : VideoCore::RasterizerInterface {
    unsigned calls = 0;
    int toggle = -1;
    bool draw_overflow = false;
    void PrePicaRegisterWrite(u32, u32, u32) override {
        ++calls;
        if (toggle >= 0 && calls == 1) Cara::gpu_completion_policy.render = toggle != 0;
        if (draw_overflow) {
            Cara::gpu_completion_policy.render = true;
            g_state.experimental_p3d_work.fifth_ns = UINT64_MAX - 100;
        }
    }
    void AddTriangle(const Shader::OutputVertex&, const Shader::OutputVertex&, const Shader::OutputVertex&) override {}
    void DrawTriangles() override {} void NotifyPicaRegisterChanged(u32) override {}
    void FlushAll() override {} void FlushRegion(PAddr,u32) override {} void InvalidateRegion(PAddr,u32) override {}
    void FlushAndInvalidateRegion(PAddr,u32) override {}
};
}
bool RunCompletionPolicyReferenceSelfTest(std::string& result) {
    if (g_debug_context || RepeatStateEnabled() || CommandProfileEnabled() || PostIRQProfileEnabled() ||
        Cara::GuestGPUTrace::active.load(std::memory_order_relaxed)) {
        result = "FAIL completion-reference test requires observers disabled"; return false;
    }
    const auto original = ShaderStreamSaved::Take();
    const auto original_policy = Cara::gpu_completion_policy;
    SCOPE_EXIT({ original.Restore(); Cara::gpu_completion_policy = original_policy; });
    unsigned cases = 0;
    try {
        const auto require = [](bool ok, const char* message) { if (!ok) throw std::runtime_error(message); };
        const auto check = [&](u32 id, u32 mask, bool render, int toggle, u64 fifth, bool draw_overflow) {
            std::string expected, expected_error;
            unsigned expected_hooks = 0;
            bool expected_render = false;
            for (bool reuse : {false, true}) {
                original.Restore();
                std::fill(std::begin(g_state.regs.reg_array), std::end(g_state.regs.reg_array), 0);
                g_state.regs.vs.program.offset = 0;
                g_state.regs.pipeline.gs_unit_exclusive_configuration.Assign(1);
                g_state.regs.pipeline.num_vertices = 3;
                g_state.experimental_p3d_work.fifth_ns = fifth;
                Cara::gpu_completion_policy = {render, true, false};
                CompletionReferenceHooks hooks; hooks.toggle = toggle; hooks.draw_overflow = draw_overflow;
                const auto* policy = reuse ? &Cara::gpu_completion_policy : nullptr;
                std::string error;
                try {
                    for (u32 value : {0x12345678u, 0x80000000u, 0x7fc12345u})
                        WritePicaReg(id, value, mask, &hooks, false, policy);
                } catch (const std::overflow_error& e) { error = e.what(); }
                const auto actual = WholeShaderStreamPicaBytes();
                if (!reuse) {
                    expected = actual; expected_error = error; expected_hooks = hooks.calls;
                    expected_render = Cara::gpu_completion_policy.render;
                } else {
                    require(actual == expected, "complete PICA state differs");
                    require(error == expected_error, "exception/partial command charge differs");
                    require(hooks.calls == expected_hooks, "hook count/order differs");
                    require(Cara::gpu_completion_policy.render == expected_render, "live policy differs");
                }
                if (draw_overflow) require(error == "Experimental P3D counter overflow" && hooks.calls == 1,
                                          "draw timing must throw before reaching a renderer");
                if (id == Regs::NUM_REGS) require(hooks.calls == 0 && g_state.experimental_p3d_work.fifth_ns == fifth,
                                               "invalid register accounted or hooked");
                if (fifth == UINT64_MAX - 111 && render && id < Regs::NUM_REGS)
                    require(hooks.calls == 0 && error == "Experimental P3D counter overflow",
                            "command overflow did not precede the original hook/store");
            }
            ++cases;
        };
        for (u32 mask = 0; mask != 16; ++mask)
            for (bool render : {false, true})
                for (int toggle : {-1, 0, 1})
                    check(PICA_REG_INDEX(vs.program.set_word[0]), mask, render, toggle, 4096, false);
        for (bool render : {false, true}) {
            check(Regs::NUM_REGS, 15, render, -1, 4096, false);
            check(PICA_REG_INDEX(vs.program.set_word[0]), 15, render, -1, UINT64_MAX - 111, false);
            for (u32 id : {PICA_REG_INDEX(pipeline.trigger_draw), PICA_REG_INDEX(pipeline.trigger_draw_indexed)})
                check(id, 15, render, 1, 4096, true);
        }
        result = "PASS completion-reference actual scalar cases=" + std::to_string(cases) +
                 " whole-PICA/live-policy/hooks/command-and-draw-overflow; no ROM/GPU";
        return true;
    } catch (const std::exception& e) { result = std::string("FAIL completion-reference: ") + e.what(); return false; }
}
