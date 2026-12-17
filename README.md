# FH2 Radio Wheel

A hold-to-open radio wheel for Forza Horizon 2 on Azimuth. Offline free roam requires Azimuth 1.0.4 and FH2 Mod Platform 2.9.2 or newer.

![Radio Wheel controls. Hold LB to open, aim with the right stick to preview, and release to keep the station.](docs/graphics/radio-wheel.png)

> **FH2MP compatibility is experimental.** FH2MP support is not guaranteed until its launcher adopts FH2 Mod Platform 2.9.3 or newer. The launcher's 2.9.2 build falls back to text labels, and its HUD can miss the wheel layer during startup. When the wheel opens online, the game runs at normal speed with the standard audio mix.

## Installation and controls

1. Place `FH2RadioWheel.dll` in the Azimuth installation's `fh2-mods` folder, next to the other mod DLLs. Launch FH2 and enter free roam.
2. Hold **LB** for about 200 ms. Aim with the **right stick** to hear a station, then release LB to keep it. Radio Off is at the bottom. A quick tap retains the button's stock action.
3. Switch the activator to **D-pad Left** or change the simulation speed under **Pause → MODS → YOUR MODS → FH2 Radio Wheel**. The default is **25%**, with **50%** and **75%** available. The same page lets you disable GitHub update checks on the next launch.

The wheel uses FH2's native station logos over a lightly blurred and dimmed background. The active station has a yellow ring. The selected logo stays fixed while the live track and artist fade in together. Native logos require the Platform 2.9.3 HUD interface. Platform 2.9.2 uses text labels. The playable list follows unlocked stock stations and discovers up to eight custom stations from RadioManager on Platform 2.9.3. With XboxMusicRadio installed and Xbox Music available in the game's station list, the wheel can preview and select it too. This uses the Platform 2.9.3 HUD interface. Race support is planned.

During offline slow motion, the wheel lowers the pitch of supported gameplay audio and applies a low-pass filter. Radio plays at normal pitch. Releasing the button restores the gameplay mix.

## Build from source

Use a Windows x64 toolchain with CMake 3.21 or newer. The release DLL is built with LLVM-MinGW and Ninja. CMake fetches the pinned FH2 Mod Platform headers.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix dist/install
```

The install target produces `dist/install/fh2-mods/FH2RadioWheel.dll`. The loader is provided by [FH2 Mod Platform](https://github.com/Trinculo54/fh2-mod-platform).
