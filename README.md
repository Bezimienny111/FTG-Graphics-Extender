# FTG Graphics Extender

A Windows graphics add-on for **For the Glory: A Europa Universalis Game**. Play in a centered borderless window, enlarge the interface without zooming the map, and adjust coastal foam, sunlight, cloud shadows, parchment, relief and seasonal snow. One DLL supports both the Steam and GOG builds listed below. The add-on leaves the game executable and save files unchanged.

**[Earlier release 1.0.0-beta.2 for Windows (DirectDraw only)](https://github.com/Bezimienny111/FTG-Graphics-Extender/releases/download/v1.0.0-beta.2/FTG-Graphics-Extender-1.0.0-beta.2.zip)** · [Release notes and checksum](https://github.com/Bezimienny111/FTG-Graphics-Extender/releases/tag/v1.0.0-beta.2)

[![Steam campaign at 2560 × 1440 with an enlarged province panel, map tooltip and animated map effects enabled](docs/images/campaign.png)](docs/images/campaign.png)

*Steam at 2560 × 1440 with the interface set to 170%. Click the screenshot to view it at full size.*

## Beta.17 for Windows

Use `FTG-Graphics-Extender-1.0.0-beta.17.zip` for installation. The separate source archive contains the build files. See [release notes](packaging/graphics/RELEASE.md) for the changes and upgrade instructions.

## Install

**Upgrading to beta.17?** Close FTG and copy `ddraw.dll` and `FTGRestart.exe` from the same package. Keep your current `FTGWindow.ini` to preserve settings.

1. Close the game. Open the installation folder containing `FTG.exe`.
2. Back up any existing `ddraw.dll` and `FTGWindow.ini`, including files from FTG Borderless Fix. The two add-ons use the same DLL name. Use only one at a time.
3. Extract `ddraw.dll`, `FTGRestart.exe` and `FTGWindow.ini` from the beta.17 ZIP next to `FTG.exe`. Releases before beta.9 do not include the restart helper. GitHub's automatic source archives require compilation.
4. Choose **windowed mode** in For the Glory. For a borderless window that fills the screen, set the game resolution to your desktop resolution.
5. Start a campaign and open **Menu → Options**. In the **Graphics** panel beside the game options, adjust **UI Scale** and **Top Bar Scale** separately. Both start at 100%. Open **Map Effects** to toggle individual effects. Choose **Back** to return to display settings.

## Choose the renderer (development build)

In a campaign, click **Menu → Options → Graphics → Renderer** to cycle through DirectDraw, DX11 and Vulkan. Restart FTG to apply the change. To select a GPU renderer before the first launch, set `Renderer=DX11` or `Renderer=Vulkan` under `[Graphics]` in `FTGWindow.ini` and choose windowed mode in FTG. Older INI files keep the DirectDraw default.

DX11 and Vulkan present the game's 16-bit image on a 32-bit desktop. Both keep DirectDraw for bitmap storage and mode enumeration. Vulkan requires a 32-bit Vulkan driver with Win32 presentation and RGB565 blit support. If Vulkan initialization fails, the extender tries DX11. If DX11 also fails or the game uses exclusive fullscreen, it keeps system DirectDraw. Check the `Renderer` line in `FTGWindow.log` for the active selection. To revert, set `Renderer=DirectDraw` and restart.

For windowed **DirectDraw** with **Borderless=1**, the extender keeps native 16-bit mode when available. Otherwise it creates a 16-bit RGB565 game surface and presents it through GDI. This leaves desktop colors and Windows compatibility settings unchanged. Set `DirectDraw16=0` under `[Graphics]` and restart to use system DirectDraw directly. Framed windows, exclusive fullscreen and fallback from a GPU renderer keep their previous behavior.

## Restart from a campaign

Save your campaign before restarting. In **Menu → Options → Graphics**, change **Renderer**, then click **Restart Game** and **Restart Now**. **Cancel** returns to the panel without closing the game. Your saved settings stay in effect. Restarting ends the current session, including multiplayer, without an automatic save. Load your campaign manually after launch.

Keep `FTGRestart.exe` next to `FTG.exe`. The helper waits for the current process to exit before opening the same game with its original launch arguments. If the helper is missing or the game does not close in time, no new instance is launched.

## Campaign map

Use **Menu → Options → Graphics → Map Effects**. The arrows change pages. **Back** returns to Graphics. Changes take effect during play and are saved immediately in `FTGWindow.ini`.

| Page | Controls |
| --- | --- |
| Map | Waves, glints, shallows, clouds, shadows, parchment, relief, snow and frost |
| Nature | Rivers, sea depth, mist, autumn foliage, sandstorms, rain and snow, sea ice |
| Borders | Border shade, home glow, war front, occupation, selection, embossing |
| Life | Smoke, lights, marching dust, fleet wakes, sieges, battle flashes, fires, gulls |
| Style | Preset button and DX11/Vulkan filters for lighting, bloom, sharpening, high clouds and ocean light |

Hover over a label or control for a description. **Player** is the default profile and uses the existing 34 effect switches and `MapStyle` color grade in `[Graphics]`. Click the profile name to cycle through Player, Classic, Enhanced, Old Atlas, Royal and Natural. Classic starts with all effects off. Built-in styles save their adjustments under `[MapPreset]` until you change styles. Restarting resumes the active profile. Returning to Player restores your personal settings. On upgrade, missing settings enable river flow, sea depth, border shade, city smoke, loot fire and fleet wakes. All five GPU filters start off.

Snow & Frost spreads a full thaw across 18 campaign days. On pause the current day's transition can finish. At high speed a real-time limit slows the fade. On the terrain map the add-on blends recognized terrain colors toward their normal shades when the winter palette was visible before the thaw. This does not change seasonal penalties or the game's own terrain sprites. Snowflakes fade in and out with cloud cover.

**Regional weather** is optional. Enable **Nature > Rain / Snow** or choose **Natural**. The forecast combines seven-day regional trends with four-day local variations. Dry spells, showers and downpours follow the campaign date. During a pause the forecast stays fixed while clouds and particles continue to move. The same date and province data give the same forecast after a reload. The snow fraction follows the existing winter transition.

The extender reads region, area and climate from the active mod's `db/Map/provinces.txt`, falling back to the base file. Northern and southern continental seasons are reversed. Tropical regions are wetter and polar climates are drier. Sea, river and desert pixels receive no rain. Missing records use approximate groups of province IDs. Weather is cosmetic and does not change movement, attrition or saves.

Autumn follows the game date. Fog, sand, precipitation, waves and bird motion are decorative. War Front marks visible borders with combat, siege or cross-border control. It does not read diplomatic war declarations. Dust and wakes last up to two seconds after a visible unit changes province. The position and direction come from province anchors. They approximate movement. Ocean Light requires a valid map and a sea province. Its terrain mask excludes rivers and land regardless of country color.

On DX11 and Vulkan, mist, desert dust and precipitation use the GPU when supported. A shared terrain mask keeps water, desert and winter weather separate. The renderer reuses it on stationary views and updates the exposed part when scrolling. DirectDraw and unsupported paths use CPU weather. The GPU follows the same weather pattern with floating-point blending. Weather is applied after the CPU map effects, so the appearance can vary slightly.

The optional GPU pass compares the final RGB565 pixels against a map snapshot to skip overlaid labels, units and menus. DX11 uses a pixel shader. Vulkan uses a compute shader with a direct transfer path when disabled or unavailable. The timing log records requested filter bits in `gpu` (1 lighting, 2 bloom, 4 sharpen, 8 high clouds, 16 ocean light, 32 mist, 64 sandstorms, 128 precipitation). The last three bits identify weather routed to the GPU.

When a DX11 or Vulkan filter is already active, the shader can combine the shaded map with the final frame. It compares the final pixels with the original terrain and leaves mismatches untouched. Repeated frames can skip the extra terrain surface lock. The original snapshot is uploaded again when the camera or terrain changes. This uses additional memory and can change the appearance of semi-transparent overlays and in-game screenshots. Set `GpuComposite=0` under `[Graphics]` and restart to use CPU composition. DirectDraw, RGB555, missing resources and sessions without active GPU filters use CPU composition.

On discrete Vulkan devices the renderer can cache filter inputs in device-local memory. The upload fence releases the staging buffer once the transfer finishes. The shader and display commands continue on the same queue. Allocation failure falls back to the host buffer. The startup log reports the selected path.

A background job shades a snapshot in horizontal bands. CPU composition shares matching source rows with the last completed frame. GPU composition compares contiguous snapshots on the worker. World-aligned strips cache the coast and terrain around the view. When scrolling, the worker also reuses shaded land where the overlapping source colors still match. At one megapixel and above, the foreground copy uses four independent strips. The game uses the latest completed result where its source still matches the live pixels. On a stationary map, animated effects update at intervals of at least 30 ms and purely static effects at intervals of at least 250 ms. This schedule applies only to effects. Newly exposed areas can briefly show the original terrain when scrolling or changing zoom.

Vulkan prefers Mailbox when available. Queued frames can be replaced before display, so the FPS counter can exceed the physical refresh rate. Use `VulkanMailbox=0` and restart to keep FIFO. See the [Vulkan presentation modes](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentModeKHR.html).

**Campaign frame delay.** After a single-player campaign HUD draw in the foreground, the extender requests a 1 ms wait before processing messages. The original request is 10 ms. The two builds have separate signatures. A mismatch leaves the original wait intact. Background windows, network games and the options panel retain the original delay. Shorter waits can increase CPU usage. Set `FrameDelayMs=10` in `[Graphics]` and restart to restore the original loop. This setting also applies with effects off.

The timing log counts skipped map locks in `skippedLocks` and original terrain uploads in `originalUploads`. The `vkAcquire` field measures the CPU wait to acquire a swapchain image.

The timing log splits overlay work into `prepare` (map and province snapshot) and `composite` (surface lock, capture and overlay). `vkFence` reports the CPU wait for the Vulkan upload buffer and `vkUpload` covers CPU staging work. Both are part of presentation. `zoneUploads` counts terrain mask transfers per reporting window. These timings overlap with background jobs and should not be added to them.

In this development build, `FTGWindow.log` records average map timings after 10 seconds with the same effects. `native` measures FTG's original map copy, `overlay` measures work on the game thread, `background` measures a separate effect job, and `present` measures presentation calls through the proxy. `afterMap` covers the gap from the overlay to the next presentation call. `afterPresent` covers the gap between the last presentation and the next map copy. Both gaps can include time spent waiting. `frameWait` reports the elapsed time and sample count for intercepted campaign waits. A zero count means there are no measurements. `threadCPU` and `wall` show the render thread's processor time and elapsed time per map pass, averaged over the reporting interval. The values overlap and have different sample counts. Native DirectDraw has no proxy presentation samples. Six effects start enabled. Water Waves and Map Clouds remain optional. Sun Glints work with waves off, and Soft Shadows work with clouds off.

Province effects, shallows, parchment, relief and snow use the selected mod's `map/id.tbl` or the base map. Missing or unsupported map data can leave those effects unavailable. The shoreline is estimated from province boundaries. The slopes are procedural and appear on terrain marked as mountain, hill or highland. Snow follows FTG's current winter flag for each land province. Custom terrain names can remain unshaded.

## Campaign FPS counter

**Graphics → Show FPS** toggles the counter below the top right of the resource bar without restarting. The counter updates about once a second. DX11, Vulkan and the borderless RGB565 path count successful presentations, including partial screen updates. Native DirectDraw estimates the rate from campaign HUD redraws. These figures measure different events and do not measure simulation speed.

## Adjust the interface

The two scales change in 10% steps from 100% to 200%. The available space on screen limits the effective scale. Try 170% for the panels and 140% for the top bar if you want larger text with extra room for the date.

| In-game settings | Right-click menu |
| :---: | :---: |
| ![Game speed options and the separate Graphics panel with map effects enabled](docs/images/options.png) | ![Scaled diplomacy context menu showing available and disabled actions](docs/images/context-menu.png) |

![GOG game objective popup at 200% showing the enlarged text and Start Game button](docs/images/gog-popup.png)

*GOG at 200%. The game objective window and its button scale together.*

Scale and map effect changes apply during play and are saved in [FTGWindow.ini](packaging/graphics/FTGWindow.ini). To edit the file manually, close the game first.

| Section | Setting | Default | What it controls |
| --- | --- | ---: | --- |
| Window | `Borderless` | 1 | Centers the game and hides the window frame. Set to 0 to restore the frame on the next launch. |
| Window | `UIScale` | 100 | Size of panels, messages, tooltips and context menus, in percent. |
| Window | `TopBarScale` | 100 | Size of the date and resource bar, in percent. |
| Graphics | `Renderer` | DirectDraw | DirectDraw, DX11 or Vulkan. Takes effect on restart. |
| Graphics | `DirectDraw16` | 1 | Use 16-bit surfaces with borderless DirectDraw. Set to 0 for native DirectDraw. |
| Graphics | `VulkanMailbox` | 1 | Prefer Mailbox on Vulkan. Set to 0 for FIFO. |
| Graphics | `FrameDelayMs` | 1 | Foreground single-player wait, 1–10 ms. 10 restores FTG's original behavior. Restart required. |
| Graphics | `PerformanceLog` | 1 | Write map timings to FTGWindow.log. Set to 0 to disable. |
| Graphics | `ShowFPS` | 1 | Show the campaign FPS counter. Set to 0 to hide it. |
| Graphics | `AnimatedWater` | 0 | Set to 1 to animate the water, including while paused. |
| Graphics | `MapClouds` | 0 | Show drifting clouds. |
| Graphics | `CoastFoam` | 1 | Add shallow water and animated coastal foam. |
| Graphics | `SunGlints` | 1 | Add brief warm glints to water. |
| Graphics | `CloudShadows` | 1 | Apply soft moving shadows. |
| Graphics | `Parchment` | 1 | Add paper grain on land. |
| Graphics | `Relief` | 1 | Shade mountain and hill slopes. |
| Graphics | `SeasonalSnow` | 1 | Add frost and snow in winter provinces. |
| Graphics | `Precipitation` | 0 | Enable regional rain and snow on the Nature page. |
| Graphics | `WaveStrength` | 125 | Wave brightness from 10 to 200 percent. |
| Graphics | `WaveDuration` | 8 | Average wave lifetime from 3 to 30 seconds. Higher values slow the effect. |

## Compatibility and troubleshooting

The DLL selects a profile on startup. Both supported 32-bit executables report version 1.3.0. Use `Get-FileHash .\FTG.exe` in PowerShell to check which build you have.

| Edition | SHA-256 of FTG.exe |
| --- | --- |
| Steam | `4DDC08B92E21B53FDF4F96375417EF5F95785092554C2EC96CB1555480429FA1` |
| GOG | `8B889C71810ED8F072A990D8F7B0BBAE2C0357EFBCEF37DC88B8319F4AFFA35C` |

- **No new options** — Check that the DLL is beside the executable and inspect `FTGWindow.log` in the same folder. An unknown or modified executable can fail the compatibility checks.
- **16-bit color error** — Open the properties of `FTG.exe`. Under **Compatibility**, enable **Reduced color mode** and select **16-bit**.
- **Unexpected text or window alignment** — This is a beta. Please [report the issue](https://github.com/Bezimienny111/FTG-Graphics-Extender/issues) with your edition, resolution, both scale values and a screenshot. For overlapping messages, include the order in which the windows appeared.

**Uninstall** by closing the game and removing the two files you installed. Restore any files you backed up.

## Build from source

The Vulkan shader build uses Node.js and `@webgpu/glslang`. Install the compiler with `npm install --no-save @webgpu/glslang` in the project directory if the local Vulkan dependencies do not already include it. Runtime builds embed the shaders.

Use Visual Studio 2022 with the Desktop development with C++ workload and a Windows SDK including fxc.exe. Install Vulkan SDK or pass `-VulkanInclude` with the path to the folder containing `vulkan/vulkan.hpp` (tested with Vulkan-Headers 1.3.290.0). The game only needs a Vulkan driver when Vulkan is selected. Launch PowerShell from an **x86 Native Tools Command Prompt** and run the following from the repository root. Replace the sample paths with your own.

```powershell
.\tools\BuildGraphicsRelease.ps1 -SteamExe "C:\Games\Steam\FTG.exe" -GogExe "C:\Games\GOG\FTG.exe"
```

The script builds the x86 DLL, runs the self-tests and checks each supplied executable. For packaging without running tests, pass `-BuildOnly`. Both paths are optional for local builds. Supply both for release verification. The installable ZIP and its SHA-256 checksum are written to `build/graphics-beta17/`.

## Credits and license

Derived from [FTG Borderless Fix](https://github.com/Bezimienny111/FTGBorderlessfix) by Bezimienny111. The extender source is distributed under the [GNU General Public License v3](LICENSE). Game content shown in the screenshots belongs to its respective owners.
