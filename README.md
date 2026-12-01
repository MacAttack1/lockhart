# Lockhart

Run the Xbox Series X|S build of GTA VI from **your own dump** on a Windows PC, tuned for a
mid-range laptop (target: Intel i7-11800H + RTX 3060 Laptop 6 GB).

Lockhart is named after the Xbox Series S codename: the game ships memory settings for both
Series X ("Anaconda") and Series S ("Lockhart"), and the Series S profile is the one that fits a
6 GB GPU.

> This repo contains only Lockhart's own code. No game files, ever — `.gitignore` blocks them.
> You need your own decrypted dump.

## How it works

The game executable is a normal 64-bit Windows program (`game_scarlett_master.exe`, PE32+, x64).
Of its 587 imported functions, 477 come from ordinary Windows DLLs and run as-is. The other
**110** live in 12 Xbox-only DLLs. Lockhart builds a replacement for each one under the
**same file name** (`xmem.dll`, `d3d12_xs.dll`, …). Dropped into the game folder, Windows' own
loader picks them up, so there's no custom loader to break.

Every replacement function starts as a stub. When the game calls one that isn't written yet,
Lockhart logs it and stops with a message naming it — that's the next thing to implement.
See [`docs/import-map.md`](docs/import-map.md) for the full list and progress.

| Area | Xbox DLL | Plan |
|---|---|---|
| Graphics | `d3d12_xs.dll` | Xbox D3D12 → PC D3D12, shader translation + on-disk cache |
| Memory | `xmem.dll` | Physical-page API on top of VirtualAlloc, budgeted for 6 GB VRAM |
| Storage | `XCRDAPI.dll` | Xbox DirectStorage → reads from pre-converted data |
| Textures | `xg_xs.dll` | Textures converted ahead of time to PC layouts |
| Ray tracing | `XboxBvhBuilder.dll` | Off on the laptop profile |
| Upscaling | `amd_fidelityfx_loader_xbox.dll` | PC FidelityFX (FSR) |
| Audio | `chad.dll`, `xapu.dll`, `AcpHal.dll` | Software audio |
| Video | `Bink2Scarlett.dll` | Skipped for now |
| Online | `libHttpClient.GDK.dll` | Offline |
| Input | `GameInput.dll` | Forwards to PC GameInput ✅ |

## Build (on the laptop)

Needs **Visual Studio 2022** with "Desktop development with C++" (includes CMake).

```bat
cmake -S . -B build -A x64
cmake --build build --config Release
```

Output lands in `build\out\`: `lockhart.exe` plus `shims\*.dll`.

## Use

Work on a **copy** of your dump, not the original.

```bat
build\out\lockhart.exe install D:\GTA6_Copy     :: copies Lockhart's DLLs in; original Xbox DLLs go to _xbox_originals\
build\out\lockhart.exe check   D:\GTA6_Copy     :: lists anything Windows or Lockhart can't provide yet
build\out\lockhart.exe run     D:\GTA6_Copy     :: starts the game; see lockhart.log in the game folder
```

`run --continue` makes unimplemented functions return 0 instead of stopping, to see further
ahead (expect a crash soon after).

## Tools

```bat
python tools\pe_inspect.py   <game exe> report.txt   :: headers, sections, TLS, imports
python tools\gen_import_map.py <game exe>            :: regenerate import map + shim stubs
```

To implement a function, add a `.cpp` file in its shim folder:

```cpp
#include "stub_runtime.h"
LH_EXPORT(lh_XMemFree, "XMemFree")
extern "C" void lh_XMemFree(void* p, uint64_t attributes) { /* ... */ }
```

then re-run `gen_import_map.py` and rebuild. The generator routes that export to your code and
stops generating its stub.

## Roadmap

1. **First light** — game process starts with all DLLs found; log shows the first Xbox call. ← *now*
2. **Memory** (`xmem`) and **storage** (`XCRDAPI`) — get through boot to asset loading.
3. **Data converter** — one-time pass over the game data: Xbox textures → PC format, sized for 6 GB.
4. **Graphics** (`d3d12_xs`) — device, command lists, shader translation with a persistent cache.
5. **Audio, input, video** — playable.
6. **Laptop tuning** — Series S profile, FSR, frame pacing, stutter hunting.
