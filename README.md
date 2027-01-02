# Mario & Luigi: Dream Team Bros. Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support%20me-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/joaorab)

> **AI disclosure** — This kit was developed with the help of artificial intelligence (AI).

Build a native Windows or Linux version of *Mario & Luigi: Dream Team Bros.* from your own decrypted Nintendo 3DS game. [3dsrecomp](https://github.com/fearkov/3dsrecomp) translates the game's ARM instructions into C. Your PC compiles that code into a native library, and [zakuro-plus](https://github.com/joao-rab/zakuro-plus) provides the runtime, graphics, sound and controls.

This kit supports the **European release** (`00040000000D9000`) and the optional **EUR 1.1 update** (`v1024`). It contains no ROM, update, keys or save files.

[Requirements](#requirements) · [Installing](#installing) · [RecompLauncher](#recomplauncher) · [Linux](#linux-x86-64) · [Install folder](#the-install-folder) · [Frame rate](#frame-rate-and-cpu-clock) · [Mods](#mods) · [Shortcuts](#shortcuts) · [Controls](#controls) · [Fast forward](#fast-forward) · [Textures](#textures) · [Cheats](#cheats) · [Saves](#saves-and-save-states) · [Command line](#command-line) · [Building](#building-from-source) · [Credits](#credits)

## Requirements

| Item | What you need |
| --- | --- |
| System | Windows 10 or 11 x64, or Linux x86-64 with glibc 2.35 or newer |
| Graphics | A Vulkan-capable GPU and current drivers for hardware rendering and custom textures |
| Game | A decrypted EUR copy in `.3ds`, `.cci` or `.cxi` format. Portable preparation also accepts decrypted `.cia` files. |
| Update | Optional decrypted EUR 1.1 CIA, title ID `0004000E000D9000`, version 1024 |
| Compiler | GCC, Clang or Zig. Setup can download a checksum-verified copy of Zig for the build. |
| Storage | Room for the compiled library and temporary build files |

## Installing

1. Download the Windows x64 ZIP from [Releases](https://github.com/joao-rab/mario-luigi-dream-team-recomp/releases) or use the artifact from a successful [PC kits run](https://github.com/joao-rab/mario-luigi-dream-team-recomp/actions/workflows/build.yml). Extract the full package. If you downloaded an Actions artifact, extract the ZIP inside it as well.
2. Open **MarioLuigiDreamTeam.exe**. On first launch it opens the graphical setup. Keep `SDL3.dll`, the licenses and the `files` folder beside it. The helper `files/3dsrecomp.exe` runs automatically. The language menu in the upper right changes the setup language.
3. Fill in the fields below and click **Install**. The build log shows the current step.
4. Click **Play** or open `MarioLuigiDreamTeam.exe` in the finished installation. That copy starts the game directly. If you installed to another folder, the original extracted copy still opens setup.

| Setup field | What to select |
| --- | --- |
| Game | Your decrypted EUR base game |
| Update | The EUR 1.1 CIA, or leave blank for the base version |
| C compiler | Leave blank for automatic setup, or choose `gcc.exe`, `clang.exe` or `zig.exe` |
| Install folder | A writable folder dedicated to Dream Team. The default is `MarioLuigiDreamTeam2`. |

### Updating and recompiling

To upgrade, extract the new package and run its `MarioLuigiDreamTeam.exe --setup` with the existing installation as the destination. Close the game first. To recompile with the installed version, run `MarioLuigiDreamTeam.exe --setup` in the installation folder. **Select the update again if you want to keep playing 1.1.** Leaving that field empty plays without the update. **The game reads your ROM and the update where they are**: the setup copies neither; it writes their paths in `data\zakuro\settings.toml`. Don't move or delete them; if you do, opening the game brings the setup back.

Back up your saves before switching versions. The runtime records hints in `recompiled/` while you play. A later build of the same game version can use those hints.

## RecompLauncher

On Windows the launcher runs the same executable with `--prepare`, bypassing the graphical installer. Open the extracted Windows package or Linux build in [RecompLauncher](https://recomplauncher.com) and choose **Easy Setup**. Select your decrypted EUR base game. The program keeps a copy in `game/game.3ds` and builds a native library under the launcher's data folder.

For update 1.1, place your decrypted update at `game/update.cia` in that data folder and run preparation again. Rebuild from the launcher after adding or removing an update or executable mod.

The [manifest](recomplauncher.json) exposes screen layout, fullscreen, VSync, internal resolution and volume. Adjust FPS and the built-in mods in the game's **Settings** menu.

## Linux x86-64

Use the AppImage or extract the `.tar.gz` package and run `./AppRun`. Both use the same portable program. Replace `vX.Y` with the version you downloaded.

```bash
chmod +x MarioLuigiDreamTeam-vX.Y-linux-x64.AppImage
./MarioLuigiDreamTeam-vX.Y-linux-x64.AppImage --prepare --game="/path/to/Dream Team.3ds"
./MarioLuigiDreamTeam-vX.Y-linux-x64.AppImage
```

Install the ALSA runtime for sound and a Vulkan driver for GPU rendering. If FUSE is unavailable, use the tarball or add `--appimage-extract-and-run` immediately after the AppImage filename.

Standalone Linux builds keep data under `${XDG_DATA_HOME:-$HOME/.local/share}/mario-luigi-dream-team-recomp`. Set `RECOMPLAUNCHER_DATA` to override this location.

## The install folder

```text
MarioLuigiDreamTeam2/
├── MarioLuigiDreamTeam.exe         Windows game and graphical setup
├── files/3dsrecomp.exe             Graphical setup helper on Windows
├── SDL3.dll                        Controller support on Windows
├── game/                           RecompLauncher only: its copy of the game and optional update.cia
├── recompiled/                     00040000000D9000.dll (.so on Linux) and build hints
├── saves/                          In-game saves
├── states/00040000000D9000/        Save states
├── cheats/00040000000D9000.txt     Optional Citra-format cheats
├── mods/00040000000D9000/          Game mods
├── textures/                       Custom textures
├── texture-dump/                   Dumped textures
├── logs/                           Runtime logs
└── data/zakuro/settings.toml       Settings
```

Some folders appear only after you use the corresponding feature. Portable preparation writes `prepared-version` when the build succeeds.

## Frame rate and CPU clock

Open **Settings → Display → Frame rate** to select 30, 60, 90 or 120 FPS. Start at 60 FPS. The higher settings are experimental and may affect timing in battles, minigames and cutscenes. Try 30 FPS if a sequence stalls. Disable separate FPS cheats.

**VSync** offers Off, Classic and No queue. Classic presents frames in order. No queue displays the most recent frame when the driver supports it. You can also adjust the internal resolution during play.

**Settings → System → CPU clock** changes how much work the virtual 3DS CPU can do between refreshes. The default is 100%.

## Mods

Open **Settings → Mods** while playing. The program saves your choices per game.

| Option | Availability | Effect |
| --- | --- | --- |
| D-pad movement | Base and 1.1 | Walk with the D-pad and press L to open the map. Enabled by default. Switch it off to restore the original controls. |
| Field camera | EUR 1.1 | **Original** keeps the game's framing. **1,5** moves the camera halfway back. **2** uses the full displacement from the island scene. |

The camera mod moves the camera and its target together and adjusts object visibility at the screen edges. The numbers describe the presets, not optical zoom ratios. Disable older external camera cheats before using it. The built-in D-pad setting takes precedence over the original kit's D-pad codes.

## Shortcuts

Press **Esc** or **F1** to open the menu. Choose **Settings → Display → Language** to change the interface language.

| Key | Controller | Action |
| --- | --- | --- |
| Esc / F1 | Home | Open or close the menu |
| F2 | — | Save to the selected slot |
| F3 | — | Select the next slot |
| F4 | — | Load the selected slot |
| F5 | — | Toggle custom textures |
| Tab | R3 | Toggle fast forward |
| F7 | — | Swap the screens in the touch screen over the top one layout |
| F8 | — | Show or hide the touch screen over the top one |
| F9 | — | Cycle screen layouts |
| F10 | — | Toggle texture dumping |
| F11 | — | Toggle fullscreen |
| M | — | Toggle mute without changing the volume level |

### Touch screen over the top one

Press F9 until the touch screen appears over the top one, or press F8 while only the top screen is showing. F8 then hides and shows it. F7 swaps the two, so the touch screen is the big one and the top screen sits in the corner. Set its size (10% to 60% of the top screen's width) and corner under **Settings → Display**. The mouse works as the stylus on it.

### Help and bug reports

Open **Esc → Help** for game and runtime details, credits and a link to the [Dream Team project](https://github.com/joao-rab/mario-luigi-dream-team-recomp). **Copy info for a report** copies diagnostic details and the end of the log to the clipboard. Review the text for personal information before pasting it into an issue. **Report a bug** opens the issue tracker. **Open the logs folder** opens the local logs.

### Changing shortcuts

Open **Settings → Shortcuts**, select a keyboard or controller binding and press the new key or button combination. Press Esc to cancel. Use **Default shortcuts** to reset the bindings.

## Controls

Open **Settings → Controls** to remap the 3DS buttons. Check **Held now** to see what the game receives. In menus, navigate with the D-pad or left stick, confirm with A, go back with B and switch tabs with L and R. Use **Swap confirm and cancel** to reverse A and B in menus.

## Fast forward

Press **Tab** or **R3** to toggle fast forward. Adjust **Settings → System → Fast forward limit** to change the default 200% cap. Actual speed depends on your hardware.

## Textures

1. Enable GPU rendering under **Settings → Graphics**.
2. Copy the contents of a Citra or Azahar texture pack's `load/textures/00040000000D9000/` folder into `textures/`.
3. Enable **Settings → Textures → Use custom textures** or press F5.

To start a new pack, press F10 to dump textures as they appear. Look for the resulting images in `texture-dump/`.

## Cheats

The release includes no player cheat files. Frame rate, D-pad movement and the field camera are built in. Use **Esc → Cheats** to manage Citra-format codes. Close the game before editing `cheats/00040000000D9000.txt`. Each entry starts with a name in square brackets followed by the code lines. Add `*citra_enabled` under the name to enable it on startup. Check that each code matches your game version.

## Saves and save states

Back up `saves/` before updating. F2 saves a snapshot, F3 cycles through slots 1–9 and F4 loads the selected slot. Save states contain running code. Use matching game versions and prefer an in-game save after recompiling.

For installation problems, copy the setup log before closing the window. For gameplay problems, check `logs/zakuro.log` and `logs/zakuro.previous.log`. Remove personal paths before sharing logs.

## Command line

To prepare a portable Windows installation without the graphical setup, open PowerShell in the extracted package.

```powershell
.\MarioLuigiDreamTeam.exe --prepare --game="C:\Games\Dream Team.3ds"
.\MarioLuigiDreamTeam.exe
```

| Argument | Effect |
| --- | --- |
| `--setup` | Reopen the graphical installer on Windows (use this flag alone) |
| `--prepare` | Build the library or reuse the retained copy when no game path is supplied |
| `--game=PATH` | Select a game file |
| `--data-dir PATH` | Select the data directory for this run |
| `--fullscreen` | Start in fullscreen |
| `--interpreter` | Run the interpreter for debugging |
| `--fast-forward N` | Set the fast-forward multiplier for this session |

## Building from source

Install Rust 1.100.1. On Ubuntu, install build-essential, pkg-config, libasound2-dev and libudev-dev. Run these commands from the kit root in a Unix shell.

```sh
git clone https://github.com/joao-rab/zakuro-plus.git ../dreamteam-runtime
git -C ../dreamteam-runtime checkout a33312642aa05aef5c9a20f17690c90880cb8412
git -C ../dreamteam-runtime apply "$PWD/kit/zakuro-local.patch"
git -C ../dreamteam-runtime apply "$PWD/kit/recomplauncher.patch"
(cd ../dreamteam-runtime && cargo +1.100.1 build --release --locked -p zakuro-standalone)
```

The [workflow](.github/workflows/build.yml) contains the Linux dependencies, Windows cross-compiler steps and packaging commands. For the unified Windows build, replace the last Cargo command above with the following commands on Linux with MinGW-w64 and the Rust Windows GNU target installed.

```sh
git -C ../dreamteam-runtime apply "$PWD/kit/setup/standalone.patch"
sh kit/setup/build_setup.sh ../dreamteam-runtime ../dreamteam-target v1.0
```

The Windows GUI installer also uses 3dsrecomp at 730fbac3b104a904d1a3d2faab8b3c903fad7a09 with kit/3dsrecomp-local.patch. The portable program has its own preparation path.

Pushes that change the kit, launcher manifest or workflow build test artifacts. A version tag such as v1.0 or a manual versioned run stages a draft release after both platforms pass the synthetic preparation tests.

The build produces `zakuro-standalone`. Packaging renames it to `MarioLuigiDreamTeam`. See [kit/linux/package.sh](kit/linux/package.sh) for Linux packaging and [kit/setup](kit/setup) for the Windows installer. [kit/test-prepare.py](kit/test-prepare.py) exercises the packaged program with synthetic input files.

## Credits

| Project | Contribution |
| --- | --- |
| [Zakuro Plus](https://github.com/joao-rab/zakuro-plus) | Standalone preparation and game profiles |
| [fearkov · Zakuro](https://github.com/fearkov/zakuro) | 3DS runtime, rendering, audio, controls and save states |
| [fearkov · 3dsrecomp](https://github.com/fearkov/3dsrecomp) | Static ARM-to-C recompiler |
| [RecompLauncher](https://recomplauncher.com) | Launcher and Easy Setup |
| [SDL](https://libsdl.org/) | Controller support on Windows |
| [Zig](https://ziglang.org/) | Optional C compiler |
| Citra / [Azahar](https://github.com/azahar-emu/azahar) | Texture pack and cheat formats |

## License

See the [GNU GPL v3 license](LICENSE) for the kit and the notices for [zakuro-plus](files/Zakuro-LICENSE.txt) and [SDL](files/SDL3-LICENSE.txt).

*Mario & Luigi: Dream Team Bros.* belongs to Nintendo. Use your own copy and keep game files, saves and generated libraries private.
