#pragma once
#include <atomic>
#include <cstddef>
#include <string>

namespace Cara::Recording {
using AudioTap = void (*)(const void*, size_t, unsigned);
inline std::atomic<AudioTap> audio_tap{};
void Toggle();
void Stop();
bool Active();
struct Pointer { bool visible, down; int x, y; };
void DrawPointer(Pointer pointer);
void DrawFPS(int width, int height, bool wide, int fps, int speed, int clock);
void CapturePreview(const std::string& path, int width, int height);
void Present(int width, int height, bool wide = false);
}
