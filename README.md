# TinyAndBigVR

**English** · [Português (Brasil)](docs/pt-BR.md)

Cut rock with a sweep of your right hand, pull it closer with your left, then attach a rocket and send it flying. TinyAndBigVR is a first-person PCVR mod for [Tiny and Big: Grandpa's Leftovers](https://store.steampowered.com/app/205910/). It uses OpenXR to render a separate view for each eye and track the headset and both controllers in six degrees of freedom.

> **Experimental source preview.** You need to build the mod on Windows. Testing so far used the installed Steam game with simulated headset and controller input. Physical headset testing is pending. There is no prebuilt installer.

[Download source ZIP](https://github.com/rafasr0/TinyAndBigVR/archive/refs/heads/main.zip) · [Build and play](#build-and-play) · [Controls](#touch-controls) · [Comfort](#comfort-and-teleport) · [Test coverage](#test-coverage)

## What you need

| Component | Requirement |
| --- | --- |
| Game | The Windows x64 Steam edition, build **514136**, installed on your PC. The launcher checks the executable and stops on other builds. |
| Graphics | An NVIDIA GPU with `WGL_NV_DX_interop2`. OpenGL and the OpenXR runtime must use the same GPU. |
| VR | A PC OpenXR runtime with Direct3D 11, positional tracking and two motion controllers. The target setup is Quest 3 over Virtual Desktop with Touch controllers. Runtime compatibility is still unverified on hardware. |
| Build tools | [Python 3.12](https://www.python.org/downloads/windows/) and [LLVM-MinGW for Windows x64](https://github.com/mstorsjo/llvm-mingw/releases). Put the toolchain's `bin` directory on your PATH so `clang`, `clang++` and `llvm-ar` are available. |
| Storage | Allow about 3 GB for the working copy and dependencies, plus extra space for optional test captures. |

## Build and play

1. Extract the source ZIP into a writable folder **outside the Steam library and the game directory**. Open PowerShell in the folder containing this README.
2. Run `python scripts/build.py`. The build downloads Lua 5.1.5 and the Khronos OpenXR loader into `local/deps`, checks the archive hashes and compiles the mod. After a source update, the launcher also checks whether the native game module needs rebuilding.
3. Connect the headset to the PC. Run `.\Testar-Quest.cmd` to try a separate test room before launching the game. Lean sideways to check that the ruler stays put. Try both triggers and B, then hold Y for 1.6 seconds or press Esc to leave the test.
4. Sign in to Steam and close any other copy of the game. Run `.\Jogar-VR.cmd` to open the VR menu. Point with either hand and squeeze the trigger, or use the left stick and A. Press X to move the menu in front of you.
5. Choose **Levels → Cliff** for a quick laser test. Look for a pale rock to your right. **New campaign** starts with the opening film and the tutorial, where you collect your tools as you play.

**Different Steam library?** The launcher checks `D:\SteamLibrary` and Steam under `Program Files (x86)`. For another library, set the path to the directory containing `assets` and `bin64` in the same PowerShell window you use to launch the mod.

```powershell
$env:TINYVR_GAME = 'E:\SteamLibrary\steamapps\common\TinyAndBig'
.\Jogar-VR.cmd
```

**OpenXR unavailable?** Run `.\Verificar-OpenXR.cmd` to check the active runtime. If you see error `-51`, connect the headset and check the runtime selection in Virtual Desktop Streamer. If you use SteamVR, start it first. The mod leaves the system's runtime selection unchanged.

**Steam client not detected?** Open Steam, wait until your library loads, then run `.\Jogar-VR.cmd` again. The launcher checks for a running, signed-in Steam client before opening the game. The standalone headset test works without Steam.

## Touch controls

| Input | Action |
| --- | --- |
| Left stick / right stick | Walk or aim a teleport / snap turn |
| A | Jump, confirm a teleport or menu item, or advance a marked line of dialogue |
| Right trigger | Aim, hold to set the first point, move your hand and release to cut |
| Left trigger | Hold to hook a rock, then pull your hand back or walk backwards |
| B | Tap to attach a rocket, then hold for thrust. In a menu, go back. |
| X | Recenter your view, the menu or the cinema screen |
| Y | Tap to pause or resume. Hold for 1.6 seconds to quit. |
| Both thumbstick buttons | Hold for 0.7 seconds to return to the last checkpoint |

The level selector includes six campaign levels, seven retro challenges, the opening and the epilogue. Cutscenes play on a screen fixed in VR space. **Settings → Level intros** controls introductions when selecting a level.

The interface starts in English. Choose **Settings → Language → Português (Brasil)** from the main or pause menu to switch the mod's labels and tips. Choose **Ajustes → Idioma → English** to switch back. Story dialogue remains in English. Exiting a headset session normally saves your preferences.

## Comfort and teleport

Open **Settings → Comfort** from the title or pause menu. Select a row to cycle its options.

| Setting | Default | Other options |
| --- | --- | --- |
| Movement | Walk | Teleport |
| Vignette | Off | Light, Medium or Strong. The edges darken while the character moves and clear when you stop. Leaning alone keeps the view clear. |
| Walk speed | Full | Medium and Slow limit stick input to 75% and 50%. Actual walking speed varies with the game's response. |
| Direction | Head | Left hand. Point the left controller where you want to walk. |

Select **Movement** until it shows **Teleport**. Hold the left stick forward and aim with the left hand. Press **A** when the arc ends in a cyan ring. A red X means the path or landing is blocked. Release the stick to cancel or to prepare another step. A still jumps when you are not aiming.

Teleport is for short steps on connected ground. It checks for gaps, obstacles, slopes and headroom, and checks the target again when you press A. Use **Walk + Full** for running jumps and sections that need continuous movement. Some scripted events may require walking through a particular spot.

The same panel controls snap turn (30°), world scale (0.64) and eye height (0.35). A lower scale makes the world feel larger. **Settings → Restore defaults** resets comfort and level intros and keeps your language selection.

## Game files and saves

The launcher prepares a separate copy in `local/runtime` using your own game files. Run the launchers from the mod folder. The repository contains only the mod source, launchers, tests and documentation. The working copy uses a separate practice save, disables Steam Cloud saves and prevents practice stats and achievements from being uploaded. Steam may count playtime.

Keep `local/runtime/default.save` and `local/preferences.json` when moving or updating the mod. Simulations use another save. If a simulation was forcibly interrupted, close the game and the launcher, then back up the entire `local` folder. If `local/practice.pending` exists, it holds the practice save. Move any simulation file out of `local/runtime/default.save` before restoring the practice save to that path. A `local/simulation.pending` marker instead means there was no practice save yet. In that case, move the simulation save and the empty marker outside `local` before playing again. Leave the Steam folder untouched.

## Test coverage

Tests on Steam build **514136** exercised stereo rendering, controller input, menus, tool interactions, all level entries, subtitles and credits. The simulator checked for supported landings at all 13 playable spawns and performed short teleports on the cliff. Some progression tests trigger exits directly. Completing every puzzle and the boss fight, comfort, physical scale, latency and sustained frame rate still need hands-on testing.

To run the simulated controller room without starting the game, use `python tests/test_device.py`. With Steam open, run `python tests/verify_campaign.py --case teleport --case comfort --case comfort_pt` to check the movement options and both menu languages in the tutorial and on the cliff. The [validation guide in Portuguese](docs/validacao.md) covers the other test cases.

For a [test report](https://github.com/rafasr0/TinyAndBigVR/issues), include the game build, mod revision, GPU, headset, runtime name, controller model and what happened. Describe whether you tested on hardware or used the simulator. Share only relevant log excerpts with personal information removed.

Independent community project. No affiliation with the game's developers, publisher or hardware vendors.
