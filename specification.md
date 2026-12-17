# FH2 Radio Wheel specification

Status: Approved. The first milestone is an offline free-roam playtest.

## Player experience

Add an original FH2-styled radial station selector for Forza Horizon 2 on Windows through FH2 Mod Platform. Use the supplied screenshot as a reference for the circular layout, visual focus, and center information. The ring uses FH2's native station logos and discovers custom station logos from the game's overriding radio HUD. The game's Radio Off icon occupies six o'clock. A dim backdrop, muted inactive stations, and a yellow outline around the highlighted station keep the selection legible. The ring stays circular and centered across aspect ratios.

Hold LB by default, or select D-pad Left on the mod settings page. A quick tap performs the configured button's stock action once. Start with a 200 ms hold threshold. While open, aim the right stick to highlight and audibly preview a station through the game radio. Returning the stick to center keeps the last highlight. Release to keep the highlighted station, without retuning if the preview already applied. Opening and releasing without changing selection leaves the radio as it was. Radio Off is a selectable entry. The center uses the highlighted station's full native FH2 logo, with the station name as a fallback for older loaders. The logo stays in place. The track and artist fade in together in fixed rows once the game reports them for the selected station.

## Milestones

| Capability | First in-game test | Public release |
|---|---|---|
| Gameplay | Offline free roam at the dedicated Azimuth test installation | Free roam and races, offline and online |
| Simulation | Offline slowdown, default 0.25× | Offline slowdown, default 0.25×; full simulation speed online |
| Speed setting | 0.25×, 0.50×, 0.75× if supported | Same. If variable scaling is unsafe, use fixed 0.25× and omit the selector |
| Backdrop | Dimming is sufficient | Light in-game background blur |
| Stations | Available stock stations and Radio Off | Stock stations, Radio Off, and RadioManager custom stations |
| Selection | Right-stick preview and release to keep | Same interaction in all supported modes |


## Technical design

### Platform, settings, and packaging

- Build a native Windows x64 DLL with CMake and MSVC. Use the published FH2 Mod Platform SDK, and pin the exact upstream revision. The test installation contains Azimuth 1.0.4 (SHA-256 `56D2C9CB6CCF3AE1836DEE9676B64285F3A247EFA2D12CF02C6C742696B3B092`). Its current log reports FH2 Mod Platform 2.9.2, API 12, loaded as `DWrite.dll`. Probe the actual HUD and pad interfaces and their limits at runtime. Start with features supported by the installed loader and document any minimum version change before shipping.
- Register through `fh2mod_init` and `FH2ModInfo`. Register the activation selector and, if supported, the offline speed selector on the mod's YOUR MODS page. Persist choices through platform configuration. Apply binding and speed changes on the next hold. Report missing capabilities with actionable platform log messages.
- Set `github_repo` to `suderek22/FH2-RadioWheel`. Use the platform's background GitHub Releases check with a persistent opt-out. Keep the release tag, CMake version, registered version, and Windows resource version synchronized from one semantic version. Compile a Windows `VERSIONINFO` resource with numeric file/product versions, corresponding string versions, and `suderek` in the Details-tab copyright and company fields.
- Package a DLL for `fh2-mods` and any required mod assets, with installation instructions for the required loader. Work in the local repository checkout on `initial-dev`. Use normal Git commits and pushes to that branch, with no Copilot or Codex coauthor trailers.

### Controller and wheel state

- Use the platform's raw digital button reading and world/HUD state where available. The published pad interface exposes digital masks and latched capture but no analog axes. Its modifier pass-through also means a modifier layer alone cannot suppress the activation button. Verify an input adapter that reads the game-selected controller before filtering and consumes the wheel-owned input before gameplay actions are dispatched. Prefer any supported platform extension that exposes these capabilities. For a build-specific adapter, identify and validate the input path on each supported executable before enabling it.
- Track idle, pending hold, open, and rearm after cancellation. Keep steering, throttle, brakes, and pause available. Suppress right-stick camera axes while the wheel is open and rearm them after neutral so camera motion does not jump on release. Gate the activation action until tap versus hold is resolved. Dispatch the stock action once for a tap using the verified native path.
- Evaluate stick magnitude against a radial dead zone and map its direction to evenly spaced sectors. Add angular hysteresis at sector boundaries. Use a monotonic wall clock for hold detection so simulation slowdown cannot affect input timing.
- A release in valid gameplay keeps the current preview or applies the final highlight if it was queued. Store the entry station and restore it on cancellation when the same radio context remains valid. If the context has changed, discard queued requests and leave the new context in control. Focus loss, disconnect, pause, loss of gameplay context, session transitions, and unload cancel the hold. Reentry requires a fresh press. Route radio and time mutations through the appropriate game thread.

### HUD, station selection, and time

- Use the platform HUD canvas for wheel geometry, images, text, dimming, and selection state. Register it during initialization and follow the HUD visibility and lease rules. For release, investigate a native post-processing effect first. If unavailable, prototype a render pass on the gameplay scene before HUD composition. Blur the scene while keeping wheel icons and text sharp. Validate capture order, frame cost, resize and device reset, and coexistence with other render mods. Cancel active selection if the HUD is lost or the mod cannot acquire it.
- Prefer the live radio station list and native direct-tune action so station IDs, unlocks, availability, and radio transitions follow the game. Use local `RadioInfo_*.xml` as a reference for station identifiers and display data. Discover and verify the actual runtime radio path before implementing tuning. Send preview tuning when the stable highlight changes. Coalesce pending changes during rapid stick motion so the newest selection wins. On release, avoid a duplicate tune and honor the final highlight even if its preview was queued. For RadioManager, verify how appended stations, display names, icons and playback metadata appear in the live radio path. Read these through the game or a documented integration surface and use initials if an icon is unavailable. Test with and without RadioManager and with changes to the custom station list.
- Look for a game-owned simulation time multiplier that preserves responsive input, HUD and radio playback. Acquire it only when the HUD and control capture are ready. Save the existing value, restore it on every exit path, and avoid overwriting a value another system has taken ownership of. Exercise interruption paths before enabling the feature by default. Inspect the publicly distributed Danger Signs DLL offline as a reference for discovering the time-scale path. Validate any candidate independently on the test executable. Keep time scaling offline. For release, positively identify offline play before any time write and skip all time scaling during online or unknown session states. Restore any held override on transition out of offline play. Verify that online free roam and races retain the same wheel and preview behavior.
- Treat analog input capture, direct station tuning, and simulation time scaling as release gates. If analog capture or native tuning cannot be validated on a build, disable wheel activation there and log the cause. Offline test builds also require a verified restorable time scale. Online activation requires a verified session and gameplay state and works independently of the time adapter. No executable offsets or audio timing behavior have been verified in game during specification work.

## Work plan and acceptance

1. After approval, validate the controller input path, native radio enumeration and tuning, and restorable time scale in the offline test installation. Review the Danger Signs binary during this phase. Keep game-specific adapters tied to verified executable fingerprints.
2. Build the first in-game test. Verify both activators, one stock action per quick tap, stick dead zone and sector boundaries, audible browsing, final selection, Radio Off, and restoration of time and camera input. Test all available slowdown settings and verify normal radio playback throughout.
3. Exercise interruption paths with an active preview and slowdown. Check pause, disconnect, focus loss, mode changes, and unload. Verify that each path ends capture and restores prior state when its original context still exists.
4. Add blur, race HUD support, online support, and RadioManager compatibility for release. Exercise offline and online free roam and races, including transitions into online play while a slowdown is active. Verify zero time scaling online, stock and custom station previews, and correct blur at supported resolutions and aspect ratios.
5. Verify the Release build loads through FH2 Mod Platform. Inspect DLL Details in Windows and check release version comparison and opt-out, including when GitHub is unreachable. Build the install archive and push commits to `initial-dev`. Creating a public GitHub release is a separate publication step.


## References

- [FH2 Mod Platform API](https://github.com/Trinculo54/fh2-mod-platform/blob/4668520592b68220e5b86eb7c2f0152e9f032b87/docs/api.md)
- [HUD canvas](https://github.com/Trinculo54/fh2-mod-platform/blob/4668520592b68220e5b86eb7c2f0152e9f032b87/docs/hud-layer-preview.md)
- [Controller input](https://github.com/Trinculo54/fh2-mod-platform/blob/4668520592b68220e5b86eb7c2f0152e9f032b87/include/fh2mod_pad.h)
- [FH2 game integration notes](https://github.com/Trinculo54/fh2-mod-platform/blob/4668520592b68220e5b86eb7c2f0152e9f032b87/docs/game-notes.md)
- [RadioManager](https://github.com/Trinculo54/RadioManager)
- [FH2 Danger Signs](https://github.com/Philipp55112/fh2-danger-signs)
