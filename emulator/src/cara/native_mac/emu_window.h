// Modified for Cara on 2026-11-12; see NOTICE for attribution.
// Copyright 2016 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <memory>
#include "stylus.h"
struct _SDL_GameController;
#include "core/frontend/input.h"
#include "cara/presentation_guard.h"
#include "cara/native_mac/keyboard_latch.h"
#include <utility>
#include "core/frontend/emu_window.h"

namespace Common { class HostRenderQueue; }
struct SDL_Window;

class EmuWindow_SDL2 : public Frontend::EmuWindow {
public:
    explicit EmuWindow_SDL2(bool fullscreen);
    ~EmuWindow_SDL2();

    void SwapBuffers() override;
    void SetStylus(bool enabled) {
        ReleaseStylus();
        stylus_enabled = enabled;
        next_pad_check = 0;
    }
    u32 GetIntegerOutputScale() const override { return integer_output_scale; }
    bool ShouldPresentFrame() override;
    void SetPresentationOptions(u32 output_scale, bool adaptive_frame_skip);
    void ResetPresentationPacing() { presentation_guard.Reset(); }

    enum class StateCommand {
        None,
        Save,
        Load,
    };
    StateCommand TakeStateCommand();
    void StateCompleted(bool saved, unsigned slot);
    void CapturePreview(const std::string& path);
    bool TakeBenchmarkStop();
    void BeginBenchmark();
    // Drain normal work, or join/reclaim a failed context before core teardown.
    bool PrepareForCoreShutdown() noexcept;
    void StartCommandQueue();
    bool StopCommandQueue() noexcept;
    bool IsOwnedContextCurrent() const noexcept;

    /// Polls window events
    void PollEvents() override;

    /// Makes the graphics context current for the caller thread
    void MakeCurrent() override;

    /// Releases the GL context from the caller thread
    void DoneCurrent() override;

    /// Whether the window is still open, and a close request hasn't yet been sent
    bool IsOpen() const;

private:
    void PollStylus();
    void ReleaseStylus();
    Cara::Stylus stylus;
    _SDL_GameController* stylus_pad = nullptr;
    u32 stylus_tick = 0, next_pad_check = 0;
    bool stylus_enabled = false;
    void NativeFrameDiagnostics();
    // Explicit diagnostic benchmark guard; interactive windows retain their behavior.
    void ValidateDiagnosticGeometry(const char* boundary, bool record = false) const;
    std::unique_ptr<Input::ButtonDevice> swap_button;
    unsigned binding_revision = ~0u;
    bool swap_held = false;
    int game_fps = -1, speed_percent = 0, clock_percent = 100;
    unsigned layout_revision = ~0u;
    bool moving_inset = false;
    int grab_x = 0, grab_y = 0;
    bool diagnostic_window_locked = false;
    int diagnostic_drawable_width = 0;
    int diagnostic_drawable_height = 0;
    bool diagnostic_touch = false;
    u32 diagnostic_touch_release = 0;
    u32 diagnostic_touch_deadline = 0;

    /// Called by PollEvents when a key is pressed or released.
    void OnKeyEvent(int key, u8 state);

    /// Called by PollEvents when the mouse moves.
    void OnMouseMotion(s32 x, s32 y);

    /// Called by PollEvents when a mouse button is pressed or released
    void OnMouseButton(u32 button, u8 state, s32 x, s32 y);

    /// Translates pixel position (0..1) to pixel positions
    std::pair<unsigned, unsigned> TouchToPixelPos(float touch_x, float touch_y) const;

    /// Called by PollEvents when a finger starts touching the touchscreen
    void OnFingerDown(float x, float y);

    /// Called by PollEvents when a finger moves while touching the touchscreen
    void OnFingerMotion(float x, float y);

    /// Called by PollEvents when a finger stops touching the touchscreen
    void OnFingerUp();

    /// Called by PollEvents when any event that may cause the window to be resized occurs
    void OnResize();

    /// Called when user passes the fullscreen parameter flag
    void Fullscreen();

    /// Called when a configuration change affects the minimal size of the window
    void OnMinimalClientAreaChangeRequest(std::pair<u32, u32> minimal_size);

    void UpdateDisplayRefreshRate();

    Cara::KeyboardLatch keyboard_latch;
    Cara::PresentationGuard presentation_guard;
    unsigned display_refresh_rate = 60;
    u32 integer_output_scale = 0;
    bool adaptive_frame_skip = false;

    /// Is the window still open?
    bool is_open = true;

    /// Internal SDL2 render window
    SDL_Window* render_window;

    using SDL_GLContext = void*;

    /// The OpenGL context associated with the window
    SDL_GLContext window_context;
    // The worker owns actual GL calls; window events stay on the SDL owner.
    std::unique_ptr<Common::HostRenderQueue> render_queue;
    bool render_queue_failed = false;

    /// Keeps track of how often to update the title bar during gameplay
    u32 last_time = 0;
};
