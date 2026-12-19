#pragma once
#include <atomic>
#include <cstddef>

namespace Cara::Recording {
using AudioTap = void (*)(const void*, size_t, unsigned);
inline std::atomic<AudioTap> audio_tap{};
void Toggle();
void Stop();
bool Active();
void DrawFPS(int width, int height, bool wide, int fps, int speed, int clock);
void Present(int width, int height, bool wide = false);
}
