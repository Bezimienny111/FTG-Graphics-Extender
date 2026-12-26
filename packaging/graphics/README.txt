FTG Graphics Extender 1.0.0-beta.17

This package includes Borderless Fix, UI scaling, renderer selection, an FPS counter and map effects.

The DLL selects the executable profile at startup. The supported x86
executables both report version 1.3.0. Their SHA-256 hashes start with
4DDC08B9 for Steam and 8B889C71 for GOG.

Extract ddraw.dll, FTGRestart.exe and FTGWindow.ini beside FTG.exe.
When upgrading, keep your existing INI file. If you already use a
DirectDraw wrapper, keep a backup of that DLL and your settings before
replacing them.

Use windowed mode for Borderless Fix, DX11 or Vulkan. In a campaign,
click Menu > Options > Graphics > Renderer to cycle through DirectDraw,
DX11 and Vulkan. Restart FTG to apply the change. To select Vulkan before
launch, set Renderer=Vulkan under [Graphics] in FTGWindow.ini.

Save your campaign before using Graphics > Restart Game > Restart Now.
Restarting ends your session without saving. Cancel keeps the game open.
FTGRestart.exe waits for FTG to close before reopening it with the original
arguments. Reload your campaign manually. If the helper is missing,
restart FTG manually or restore FTGRestart.exe from this package.

DirectDraw remains the default. Vulkan requires a 32-bit Vulkan driver.
Vulkan prefers Mailbox when supported. Set VulkanMailbox=0 for FIFO.
The FPS counter includes frames submitted but replaced before display.
If Vulkan startup fails, the extender tries DX11, then DirectDraw.
Exclusive fullscreen uses DirectDraw. Check FTGWindow.log for the active
renderer. Windowed DX11 and Vulkan support a 32-bit desktop.
With DirectDraw selected in a borderless window, DirectDraw16=1 (the default)
uses a 16-bit game surface and GDI on a 32-bit desktop. Native 16-bit mode
is kept when available. Use DirectDraw16=0 in [Graphics] to opt out.
The setting has no effect on DX11, Vulkan, framed windows or fullscreen.
If native DirectDraw reports a 16-bit color error, enable Reduced color mode
(16-bit) in the compatibility settings for FTG.exe. Borderless=0 restores
the window frame on the next launch.

In a campaign, open Menu > Options. The Graphics panel appears beside the
game options. Adjust UI Scale and Top Bar Scale or open Map Effects.
Changes apply immediately and are saved in FTGWindow.ini. Choose Back to
return to Graphics. A scale of 100% uses the game's original UI size.

Use < and > for Map, Nature, Borders, Life and Style. Hover over labels
or controls to read hints. Snow & Frost spreads melting across 18 campaign days.
On pause only the current day's transition can finish. Terrain colors fade
when the winter palette was seen before the thaw. Gameplay is unchanged.
On Style, click the profile name to cycle Player, Classic, Enhanced,
Old Atlas, Royal and Natural. Player starts with your existing [Graphics]
settings. Adjustments to built-in styles survive a restart and reset when
you switch profiles. Return to Player to restore your personal choices.
Style also offers optional DX11/Vulkan lighting, bloom, sharpening, high
clouds and ocean light. These five switches default to off.

Rivers, Sea Depth, Borders, City Smoke, Fires and Wake start enabled.
On Nature, enable Rain / Snow for regional weather. Natural enables it
automatically. Player keeps your existing Precipitation setting (default 0).
Dry spells, showers and downpours follow the campaign date, region, area
and climate. Pausing freezes the forecast while particles keep moving.
The add-on reads db\Map\provinces.txt from the active mod or base game.
Missing records use approximate groups. Desert and sea stay free of rain.
Snow & Frost controls the separate ground effect.

Nature also includes autumn foliage and sea ice. Borders can highlight
your country, occupation and selection. War Front marks visible fighting,
sieges or cross-border control. Dust and wakes show recent visible changes
of province. Life adds city lights, siege fires, battle flashes and gulls.
Weather and particle motion are decorative. Ocean light requires a mapped sea province.

Shallows (coastal foam), Sun Glints, Shadows, Parchment, Relief and
Snow & Frost start enabled. Water Waves and Map Clouds start disabled.
Glints and shadows can be enabled separately from waves and clouds.
When a DX11 or Vulkan filter is active the GPU can combine the map and
effects after the game draws its interface. This uses more memory. If
transparent overlays or screenshots look wrong, set GpuComposite=0 under
[Graphics] and restart. DirectDraw keeps CPU composition.
Vulkan can cache filter inputs on a discrete GPU. Startup logs report the
selected path. skippedLocks and originalUploads count avoided surface
locks and original map uploads. vkAcquire measures image acquisition.
Mist, sandstorms and precipitation use the GPU on supported DX11 and Vulkan
devices. DirectDraw keeps CPU weather. Terrain masks and static colors are
cached across frames.
The map reuses unchanged land shading when scrolling and caches terrain
beyond the screen edges. FrameDelayMs=1 in [Graphics] reduces the wait
after an active single-player campaign HUD draw. Shorter waits may increase
CPU usage. Set FrameDelayMs=10 and restart to restore the original wait.
Network games and background windows retain the original wait.
A background job prepares effects from a snapshot. Newly visible terrain
may briefly appear without effects when scrolling or zooming.
Map timing averages are written to FTGWindow.log every 10 seconds with
unchanged effect settings. The gpu mask includes 32 for mist, 64 for dust
and 128 for precipitation on the GPU. The prepare and composite fields
break down map overlay time. vkFence and vkUpload cover waiting and CPU
staging in Vulkan. zoneUploads counts mask transfers per log interval.
The afterMap and afterPresent fields measure
the gaps before presentation and before the next map draw, respectively.
The frameWait field shows measured campaign waits. The threadCPU and wall
fields show CPU and elapsed milliseconds per map pass. Set PerformanceLog=0
in [Graphics] to disable these reports.
Province effects, shallows and land effects need a compatible map\id.tbl and terrain names.
Relief is procedural. Snow follows the province's current winter flag.
Do not overwrite a full FTG Extender installation with this standalone DLL.

Show FPS toggles the campaign counter below the resource bar immediately.
ShowFPS=1 is the default. DX11, Vulkan and the RGB565 GDI path count
successful presentations. Native DirectDraw counts campaign HUD redraws.
The counter sits 72 pixels from the right and drops below overlapping flags.

Source and GPLv3 license: https://github.com/Bezimienny111/FTG-Graphics-Extender
