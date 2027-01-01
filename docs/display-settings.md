# Display settings across Cara

Use the iPad and iPhone controls as the reference for separating internal
rendering from LCD presentation. Both controls appear under Display. Game
texture filtering changes the guest materials and is independent of either
display scaling control.

| Control | iPad and iPhone | Android | macOS |
| --- | --- | --- | --- |
| Internal resolution | 1× through 4×, with 1× by default | 1× through 4×, with 1× by default | 1× through 4×, with 1× by default |
| Display scaling | Native (Fit), Lossless 2×, Lossless 4× | Same choices in the library and during play | Same choices in desktop preferences |
| Lossless output sizing | Keeps the skin’s LCD rectangles | Keeps the selected screen layout and touch rectangles | Centers the LCDs at whole multiples that fit the desktop window |

At 2× internal resolution, the upper LCD renders at 800×480. The lower
LCD renders at 640×480. The option increases the work done on each guest
frame. Lossless presentation scales the completed screens and does not
increase the guest render resolution.

On iPhone and iPad, open **Settings → Display** for defaults or **Game settings → Display**
for one game. Tap the current value to choose **3D resolution** or **Screen scaling**.
In private [Cara Motion](cara-motion.md) builds, **Smooth motion** also appears at
the top of the library Display menu. Motion honors the same resolution, scaling
and texture settings as ordinary play. Reopen the game to apply changes.
If the display misses extra frames, try reducing the 3D resolution.

Under **Texture filtering**, **Original** keeps each game's sampler.
**Sharp** and **Smooth** override ordinary color-texture minification and
magnification. Shadow samplers retain their original settings.
The choice can be set for one game or globally and takes effect when reopening
the game. On devices that support anisotropic filtering, **Angled textures**
can independently be set to Off, 2×, 4×, or 8×, up to the device's limit.
It applies only to ordinary 2D game textures and leaves shadows and cube maps
alone. Off is the default and adds no extra sampler calls. Higher values can
increase texture-sampling work and memory traffic. These settings do
not add detail to low-resolution artwork. For actual texture
detail, use a compatible replacement pack. At 4× width and height, an RGBA8
replacement occupies 16 times the base-level bytes of its 1× counterpart;
its complete mip chain adds roughly one third again. Internal resolution and
pack resolution are independent, and 4× rendering can be slower even when
the replacement pack is disabled.

On an M4 iPad the GLES driver reported the anisotropic extension and a 16×
maximum, so Cara selected the requested 8× preset. Matched 960-refresh Luigi
file-select replays at 1× internal resolution had identical guest draw counts,
pixel-identical captures of both screens at refresh 600, and no GL errors.
Off/8× p50 was 16.718/16.718 ms; p99 was 27.435/27.815 ms. The file-select
scene does not show oblique surfaces, so this test confirms safe operation,
not a visible image-quality improvement in gameplay.

When a replacement texture is used with guest mipmapping, Cara derives mip
levels from the replacement image. It regenerates them after a replacement
upload or level-count increase. Guest mip surfaces cannot supply the pixels
for a replacement and are not scanned for that texture. At internal scales
above 1×, the mip dimensions and format follow the scaled target that actually
receives the replacement blit.

The isolated M4 iPad QA build completed 960 Luigi refreshes at each of 1× and
4×, using CaraInterp and a fixed 100% guest CPU clock. Both captured screens at
refresh 600 showed the same file-select content and reported no GL error.
The 4× run used 828 MiB of physical footprint versus 752 MiB at 1×. Whole-run
p50/p99 refresh times were 27.08/31.12 ms at 4× and 16.70/29.35 ms at 1×.
These are **not matched speed measurements**: the 1× run was first and paid a
1.09 s cold shader hitch, while the later 4× run reused warmed shaders. The
test did not load an in-game replacement texture pack; replacement mipmap
behavior was checked separately with a small desktop GL image-change test.

On GLES, when both destination LCD rectangles already use whole multiples
of the current render size, Android samples them directly. Otherwise it
first expands both LCDs with nearest-neighbor filtering in a reusable GPU
renderbuffer, then fits the two regions independently, using nearest
filtering at integral output sizes and linear filtering for fractional fit.
The scale decision uses the same helper as iOS. The intermediate is owned
by the render context before Android's optional presentation mailbox.

## RG Slide verification

The Android Atlas preview booted Bravely Second with JIT. Switching
among Native (Fit), Lossless 2×, and Lossless 4× in-game kept both LCDs
visible at the same bounds. In the 1280×960 capture, the sampled upper
LCD span was x=168–1111 and the sampled lower span was x=420–910 under
all three modes. This exercises fractional fitting. A separate boot
reported `renderer=atlas` and `resolution=2` in the renderer trace,
with both LCDs visible through save selection. Both GLES APK variants
built successfully. [Android CI](https://github.com/dmikey/cara/actions/runs/45434794905)

The preview also opened the settings from the library, offered the same
three labels, and persisted Lossless 2× as `lossless_output_scale = 2`.
An in-game settings check verified the Accuracy switch reapplied when
the dialog was reopened and the Advanced list showed the timing controls.
