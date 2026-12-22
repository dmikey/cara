// Exercise a relative MOV from an iPad crash, including extreme address register values.
#include <climits>
#include <cstdio>
#include "video_core/shader/shader_interpreter.h"

int main() {
    using namespace Pica;
    using namespace Pica::Shader;
    ShaderSetup setup{};
    UnitState state{};
    InterpreterEngine engine;
    engine.SetupBatch(setup, 0);
    setup.program_code[0] = 0x4e54001d; // MOV r2, c32[a0.y]
    setup.program_code[1] = 0x88000000; // END
    setup.swizzle_data[29] = 0x8006dc8f;
    for (int i = 0; i < 96; ++i)
        setup.uniforms.f[i] = Common::Vec4<float24>::AssignToAll(float24::FromFloat32(i + 2));
    for (const auto [offset, expected] : {std::pair{INT_MIN,34}, {INT_MAX,34}, {-129,34},
             {-128,34}, {-33,1}, {-32,2}, {-1,33}, {0,34}, {63,97}, {64,1}, {96,2},
             {127,33}, {128,34}}) {
        state.address_registers[1] = offset;
        engine.Run(setup, state);
        for (int lane = 0; lane < 4; ++lane) {
            if (state.registers.temporary[2][lane].ToFloat32() != expected) {
                std::fprintf(stderr, "Wrong result for offset %d, lane %d\n", offset, lane);
                return 1;
            }
        }
    }
}

#ifdef CARA_STANDALONE_SHADER_TEST
#include "common/logging/log.h"
Pica::Shader::UnitState::UnitState(GSEmitter* emitter) : emitter_ptr(emitter) {}
void Pica::Shader::GSEmitter::Emit(Common::Vec4<Pica::float24> (&)[16]) { std::abort(); }
void Log::FmtLogMessageImpl(Log::Class, Log::Level, const char*, unsigned int, const char*,
                            const char*, const fmt::format_args&) { std::abort(); }
#endif
