# Build and first run — step by step

Takes about 30–60 minutes the first time (mostly installing Visual Studio).
**Expected outcome of the first run:** the game starts, gets through early startup, and stops with a
Lockhart message naming the next Xbox piece to implement (most likely audio, graphics or storage).
That is success at this stage — it means everything before it worked. Send back `lockhart.log`.

---

## 1. Install the tools (once)

1. **Visual Studio 2022 Community** — https://visualstudio.microsoft.com/vs/community/
   In the installer tick **"Desktop development with C++"** (this includes CMake and the Windows SDK).
2. **Git for Windows** (if you don't have it) — https://git-scm.com/download/win
3. **Python 3** (only needed if you want to run the tools in `tools\`) — optional.

## 2. Install what the game needs from Windows (once)

Open **Terminal (Admin)** and run:

```bat
winget install Microsoft.GameInput
winget install Microsoft.VCRedist.2015+.x64
```

Then install the **Xbox app** from the Microsoft Store and sign in once. That installs
*Gaming Services*, which provides `xgameruntime.dll` — the game can't start without it.

Make sure Windows' page file is on "System managed" (Settings → System → About → Advanced system
settings → Performance → Settings → Advanced → Virtual memory). The game reserves a lot of memory.

## 3. Get and build Lockhart

Open **"x64 Native Tools Command Prompt for VS 2022"** (Start menu), then:

```bat
cd %USERPROFILE%
git clone https://github.com/MacAttack1/lockhart.git
cd lockhart
cmake -S . -B build -A x64
cmake --build build --config Release
```

The result is in `build\out\`: `lockhart.exe` and a `shims\` folder with 13 DLLs.

**If the build fails:** copy the first ~30 lines that contain `error` and send them. Don't try to fix
them by hand — they'll be quick for me to fix from the exact messages.

## 4. Self-test (no game needed)

```bat
build\out\lockhart.exe selftest
```

Every line should say **PASS**. This checks the memory emulation (the trickiest part) on your actual
Windows. If anything says FAIL, stop here and send the output plus `build\out\lockhart.log`.

## 5. Prepare a copy of the game

Copy your dump to a new folder, e.g. `D:\GTA6_Lockhart`. **Never work on the original.**
The folder must contain `game_scarlett_master.exe`.

```bat
build\out\lockhart.exe install D:\GTA6_Lockhart
build\out\lockhart.exe check D:\GTA6_Lockhart
```

`install` moves any original Xbox DLLs in the copy into `_xbox_originals\` and puts Lockhart's in.
`check` lists anything Windows or Lockhart can't provide. Save its output — send it either way.

- **"PROBLEM Gaming Runtime"** → step 2 (Xbox app) wasn't completed.
- **"PROBLEM GameInput"** → run `winget install Microsoft.GameInput` as admin.
- **MISSING functions in MSVCP140/VCRUNTIME140** → run the VC++ redistributable install from step 2.
- **MISSING api-ms-win-… / ext-ms-win-…** → note it; that's a Windows API set I'll provide a fallback for.

## 6. First run

```bat
build\out\lockhart.exe run D:\GTA6_Lockhart
```

Wait until it exits (a Lockhart message box or a crash). Then send:

1. the text printed in the console
2. `D:\GTA6_Lockhart\lockhart.log`
3. `D:\GTA6_Lockhart\lockhart_crash.dmp` **only if** it exists and I ask for it (it can be large)

### Optional second run — see further ahead

```bat
build\out\lockhart.exe run D:\GTA6_Lockhart --continue
```

Unimplemented functions then return 0 instead of stopping. The game will crash soon after, but the
log shows every Xbox function it touched on the way, which saves several rounds of back-and-forth.
Send that log too (rename the first one first, e.g. `lockhart-run1.log`, because each run replaces it).

## Reading the log yourself

- `UNIMPLEMENTED dll!Function called from game+0x…` — the next function to write.
- `PROBE Interface method #N` — the game used a method of an Xbox interface we only stand in for.
- `EXCEPTION ACCESS_VIOLATION at game+0x…` — a crash; the stack lines under it show how it got there.
- `EXCEPTION … BREAKPOINT … game+0x2215f…` — the game ran out of memory (its own out-of-memory
  assert). Close other programs and check the page file setting.
- `xgameruntime: InitializeApiImpl… FAILED` — the PC Gaming Runtime refused the game; send the log.
