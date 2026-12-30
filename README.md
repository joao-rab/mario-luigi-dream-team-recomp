# Mario & Luigi: Dream Team Bros. Plus

This PC kit uses [Zakuro Plus](https://github.com/joao-rab/zakuro-plus) and [3dsrecomp](https://github.com/fearkov/3dsrecomp). Supply a decrypted European copy of the game (00040000000D9000). No ROM, update, keys or saves are included.

## RecompLauncher

Use the Windows ZIP, Linux AppImage or Linux tarball. Choose the base game in Easy Setup (.3ds, .cci, .cxi or .cia). Preparation keeps a copy in the launcher's data folder and builds the native library. It can download a checksum-verified Zig compiler if no compiler is available.

For the optional EUR 1.1 update (v1024), place your decrypted update in the data folder as game/update.cia and run preparation again. Repeat preparation after changing the update or code mods. Save states require the matching version.

## Standalone

On Windows, extract the entire ZIP. Run MarioLuigiDreamTeam-Setup.exe to choose the game, optional update and destination. Keep the files directory beside the setup. Alternatively, prepare the portable program from a terminal.

```powershell
.\MarioLuigiDreamTeam.exe --prepare --game="C:\Games\Dream Team.3ds"
.\MarioLuigiDreamTeam.exe
```

On Linux, run the AppImage or use AppRun from the extracted tarball. The default data folder is $XDG_DATA_HOME/mario-luigi-dream-team-recomp or ~/.local/share/mario-luigi-dream-team-recomp.

```sh
./AppRun --prepare --game="/path/to/Dream Team.3ds"
./AppRun
```

Run --prepare without --game to rebuild from the retained copy. RECOMPLAUNCHER_DATA selects the data folder for launcher-managed installs. Settings, saves, states, textures and logs stay under that folder.

## Settings

- Display lets you choose the frame rate. Higher rates are experimental.
- Mods lets you walk with the D-pad and open the map with L. This is enabled by default on both EUR versions.
- On EUR 1.1, the field camera offers Original, 1.5 (half the offset) and 2 (full offset). Disable external camera cheats before using it.

## Build from source

The source is distributed as patches against pinned repositories. From the root of this kit, in a Unix shell with Rust 1.100.1 and the native build dependencies installed, run

```sh
git clone https://github.com/joao-rab/zakuro-plus.git ../dreamteam-runtime
git -C ../dreamteam-runtime checkout f98c245ae99291e6ed6522e001089dc5491a1e56
git -C ../dreamteam-runtime apply "$PWD/kit/zakuro-local.patch"
git -C ../dreamteam-runtime apply "$PWD/kit/recomplauncher.patch"
(cd ../dreamteam-runtime && cargo +1.100.1 build --release --locked -p zakuro-standalone)
```

The [workflow](.github/workflows/build.yml) contains the Linux dependencies, Windows cross-compiler steps and packaging commands. The Windows GUI installer also uses 3dsrecomp at 730fbac3b104a904d1a3d2faab8b3c903fad7a09 with kit/3dsrecomp-local.patch. The portable program has its own preparation path.

Pushes that change the kit, launcher manifest or workflow build test artifacts. A version tag such as v1.0 or a manual versioned run stages a draft release after both platforms pass the synthetic preparation tests.
