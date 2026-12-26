# FTG Graphics Extender 1.0.0-beta.17

Windows x86 for For the Glory 1.3.0.0 on Steam and GOG. The same DLL supports both editions. See README.txt for the supported executable fingerprints and renderer requirements.

## Regional weather

Open **Menu > Options > Graphics > Map Effects > Nature > Rain / Snow**. The Natural preset enables precipitation. Player preserves the existing setting. Fresh Player profiles start with precipitation off.

- Local showers and heavier rain now alternate with dry spells. Areas within one region share a weather front, with local differences.
- Climate and campaign date influence the intensity. Southern and northern continental seasons are reversed. Rain turns to snow with winter cover.
- The forecast stops on pause. Wind and particles continue to animate. The ground thaw can finish the current day's transition.
- DX11 and Vulkan use the existing weather mask. DirectDraw uses the same forecast on the CPU. The add-on does not modify the game's weather rules or save files.

## Other changes since beta.2

- Select DirectDraw, DX11 or Vulkan in the game. Restart after switching renderer. Save before using Restart Game.
- Browse five map effect pages with tooltips. Return to Player to restore personal settings.
- Seasonal snow melts over 18 campaign days. Ocean light uses a sea mask. The map renderer reuses unchanged areas and GPU data.
- The optional FPS display counts submitted frames. Performance depends on settings, resolution and hardware.

## Install or upgrade

Close FTG. Back up any existing wrapper and configuration. Extract ddraw.dll and FTGRestart.exe together beside FTG.exe. For a fresh install also copy FTGWindow.ini. Keep your existing INI when upgrading. Use windowed mode for DX11 or Vulkan.

To roll back, close FTG and restore the previous files. The game executable stays unchanged.

## Distribution

The installable archive is FTG-Graphics-Extender-1.0.0-beta.17.zip. The matching source archive is FTG-Graphics-Extender-1.0.0-beta.17-source.zip. Both have separate SHA-256 files. See LICENSE for GPLv3 terms.
