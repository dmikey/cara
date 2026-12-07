# Cara — Nintendo 3DS emulator

<img src="docs/artwork/cara-citrus-readme.png" alt="Cara citrus app icon" width="104" align="right">

Cara is an open-source Nintendo 3DS emulator core and emulator shell. Its goal
is to make a portable 3DS core available for reuse in Delta, alongside a
standalone iPhone and iPad app. Cara is Apple-first, with development and
testing centered on Apple hardware and a core designed to work across platforms.

Cara builds on the mobile-focused Citra MMJ fork and uses Azahar’s FastInterp
to run games on iPhone and iPad without CPU JIT. The project is under active
development, and compatibility and performance vary by game.

Cara aims to improve speed while preserving emulation correctness and
stability. Guest behavior guides timing and compatibility decisions, and
measurements on real hardware guide host-side choices. We prioritize engine
fixes and check their effects on gameplay, rendering, and saves.

[Build instructions](docs/build.md) ·
[Documentation](#documentation) ·
[Report an issue](https://github.com/dmikey/cara/issues) ·
[Build status](https://github.com/dmikey/cara/actions/workflows/build.yml)

## Features

- Load games from Files, with touch controls and customizable controller skins.
- GPU-accelerated graphics and stereo audio.
- Save states with per-game slots.
- Sync in-game saves through a selected iCloud Drive folder.
- Optional adaptive guest CPU clock for demanding scenes.

Game ROMs, Nintendo firmware, and keys are not included.

## Graphics

| Backend | Role in Cara |
| --- | --- |
| **Metal** | The native graphics direction for Apple devices, with a renderer in development and testing on Apple hardware. |
| **OpenGL ES** | The established hardware-accelerated path for the iPhone and iPad app and a reference for renderer compatibility. |
| **Vulkan** | A planned backend for broader cross-platform support. |

Cara’s renderer work moves vertex processing and packed input decoding onto
the GPU, keeps eligible texture conversions and presentation GPU-resident, and
reuses prepared indices, uploads, and shader stages. Metal development also
includes grouping compatible draws, reusing decoded textures and GPU fills,
and loading cached shader translations off the draw thread. Surface ownership
tracking keeps guest reads coherent when rendering and copies overlap.

## FastInterp and handheld roadmap

FastInterp decodes guest instructions into reusable blocks and dispatches them
to precompiled handlers. Block chaining, predecoded operands, and fast paths
for mapped RAM and ARM condition flags reduce work in the interpreter loop.
Cara integrates this with guest timing, save states, and memory-coherence
checks for GPU-visible memory.

FastInterp already handles guest ARM and Thumb instructions. The Rockchip
handheld roadmap builds on that support by expanding Thumb correctness tests
and tuning decoding, dispatch, and memory access for low-power ARM Linux
devices. Rockchip devices are a development target.

## Building

The iOS build requires macOS, Xcode, Python 3, CMake, and Ninja. Emulator and
dependency source is bundled in this repository.

```sh
python3 tools/prepare.py
python3 tools/build.py ios --renderer gles3
python3 tools/audit_no_jit.py ios --renderer gles3
```

See the [build guide](docs/build.md) for tool versions, output paths, and signing
requirements.

## Documentation

- [Save states](docs/save-states.md)
- [Adaptive CPU clock](docs/adaptive-clock.md)
- [Performance measurements](docs/performance.md)
- [Core architecture and rendering](docs/technology.md)
- [FastInterp](docs/fastinterp.md)
- [Testing and validation](docs/validation.md)

## Contributing

Bug reports, compatibility testing, documentation, and code contributions are
welcome. Please check [existing issues](https://github.com/dmikey/cara/issues)
before opening a report.

For game issues, include the Cara revision or build, device model, OS version,
graphics backend, game title and region, relevant settings, and steps to
reproduce. Include logs when available and keep game ROMs, keys, and firmware
out of reports.

For code changes, describe the problem and how you tested the fix. Performance
changes should include comparable before-and-after results and checks for
rendering and emulation correctness. See the [validation guide](docs/validation.md).

## Credits and license

Cara builds on the work of:

- **[Citra](https://github.com/citra-emu)** and its contributors, for the original
  emulator and core emulation work.
- **[Citra MMJ](https://github.com/weihuoya/citra)**, maintained by
  [weihuoya](https://github.com/weihuoya), for the mobile-focused fork that forms
  Cara's source foundation.
- **[Azahar](https://github.com/azahar-emu/azahar)** and its contributors, including
  [warmenhoven](https://github.com/warmenhoven), for
  [FastInterp](https://github.com/azahar-emu/azahar/pull/2376) and adapted core improvements.
- **Hamish Milne and other Citra contributors**, for the original save-state work
  restored from MMJ and adapted for Cara.

Cara is licensed under **GPL-2.0-or-later**. Upstream copyright notices are
preserved, and third-party libraries retain their respective licenses.
See [LICENSE](LICENSE), [NOTICE](NOTICE),
[source revisions](emulator/VENDORED_SOURCE.json), and
[FastInterp provenance](docs/fastinterp-upstream.json).

Cara is not affiliated with Nintendo.
