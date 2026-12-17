# FH2 Radio Wheel

A hold-to-open radio wheel for Forza Horizon 2 on Azimuth. This build supports offline and FH2MP online free roam on Azimuth 1.0.4 with FH2 Mod Platform 2.9.2 or newer.

## Playtest

1. Place `FH2RadioWheel.dll` in the Azimuth installation's `fh2-mods` folder, next to the other mod DLLs. Launch FH2 and enter free roam. For online play, launch through FH2MP.
2. Hold **LB** for about 200 ms. Aim with the **right stick** to hear a station, then release LB to keep it. Radio Off is at the bottom. A quick tap retains the button's stock action.
3. Switch the activator to **D-pad Left** or change the simulation speed under **Pause → MODS → YOUR MODS → FH2 Radio Wheel**. The default is **25%**, with **50%** and **75%** available. The same page lets you disable GitHub update checks on the next launch.

The test wheel uses FH2's native station logos over a lightly blurred and dimmed background. The active station has a yellow ring. The selected logo stays fixed while the live track and artist fade in together. Native logos require the Platform 2.9.3 HUD interface. Platform 2.9.2 uses text labels. The playable list follows unlocked stock stations and discovers up to eight custom stations from RadioManager on Platform 2.9.3. The public release scope in [specification.md](specification.md) also includes race support.

During offline slow motion, the wheel lowers the pitch of supported gameplay audio and applies a low-pass filter. Radio plays at normal pitch. In FH2MP, the wheel uses normal simulation speed and the standard audio mix. Releasing the button restores the gameplay mix.

## Build from source

Use a Windows x64 toolchain with CMake 3.21 or newer. The first playtest was built with LLVM-MinGW and Ninja. CMake fetches the pinned FH2 Mod Platform headers.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix dist/install
```

The install target produces `dist/install/fh2-mods/FH2RadioWheel.dll`. The loader is provided by [FH2 Mod Platform](https://github.com/Trinculo54/fh2-mod-platform).
