# FTG Graphics Extender

A Windows graphics add-on for **For the Glory: A Europa Universalis Game**. Play in a centered borderless window, enlarge the interface without zooming the map, and add animated waves and drifting clouds. One DLL supports both the Steam and GOG builds listed below. The add-on leaves the game executable and save files unchanged.

**[Download 1.0.0-beta.2 for Windows](https://github.com/Bezimienny111/FTG-Graphics-Extender/releases/download/v1.0.0-beta.2/FTG-Graphics-Extender-1.0.0-beta.2.zip)** · [Release notes and checksum](https://github.com/Bezimienny111/FTG-Graphics-Extender/releases/tag/v1.0.0-beta.2)

[![Steam campaign at 2560 × 1440 with an enlarged province panel, map tooltip and animated map effects enabled](docs/images/campaign.png)](docs/images/campaign.png)

*Steam at 2560 × 1440 with the interface set to 170%. Click the screenshot to view it at full size.*

## Install

**Upgrading from beta.1?** Close the game and replace only `ddraw.dll` to keep your current `FTGWindow.ini` settings.

1. Close the game. Open the installation folder containing `FTG.exe`.
2. Back up any existing `ddraw.dll` and `FTGWindow.ini`, including files from FTG Borderless Fix. The two add-ons use the same DLL name. Use only one at a time.
3. Extract `ddraw.dll` and `FTGWindow.ini` from the [release ZIP](https://github.com/Bezimienny111/FTG-Graphics-Extender/releases/tag/v1.0.0-beta.2) next to `FTG.exe`. GitHub's automatic source archives require compilation.
4. Choose **windowed mode** in For the Glory. For a borderless window that fills the screen, set the game resolution to your desktop resolution.
5. Start a campaign and open **Menu → Options**. In the **Graphics** panel beside the game options, adjust **UI Scale** and **Top Bar Scale** separately. Both start at 100%. Turn on **Water Waves** and **Map Clouds** under **Map Effects** to see the animated map.

## Adjust the interface

The two scales change in 10% steps from 100% to 200%. The available space on screen limits the effective scale. Try 170% for the panels and 140% for the top bar if you want larger text with extra room for the date.

| In-game settings | Right-click menu |
| :---: | :---: |
| ![Game speed options and the separate Graphics panel with both map effects enabled](docs/images/options.png) | ![Scaled diplomacy context menu showing available and disabled actions](docs/images/context-menu.png) |

![GOG game objective popup at 200% showing the enlarged text and Start Game button](docs/images/gog-popup.png)

*GOG at 200%. The game objective window and its button scale together.*

Changes made in **Options** apply during play and are saved in [FTGWindow.ini](packaging/graphics/FTGWindow.ini). To edit the file manually, close the game first.

| Section | Setting | Default | What it controls |
| --- | --- | ---: | --- |
| Window | `Borderless` | 1 | Centers the game and hides the window frame. Set to 0 to restore the frame on the next launch. |
| Window | `UIScale` | 100 | Size of panels, messages, tooltips and context menus, in percent. |
| Window | `TopBarScale` | 100 | Size of the date and resource bar, in percent. |
| Graphics | `AnimatedWater` | 0 | Set to 1 to animate the water, including while paused. |
| Graphics | `MapClouds` | 0 | Set to 1 to show drifting clouds and shadows. |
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

Use Visual Studio 2022 with the Desktop development with C++ workload and a Windows SDK. Launch PowerShell from an **x86 Native Tools Command Prompt** and run the following from the repository root. Replace the sample paths with your own.

```powershell
.\tools\BuildGraphicsRelease.ps1 -SteamExe "C:\Games\Steam\FTG.exe" -GogExe "C:\Games\GOG\FTG.exe"
```

The script builds the x86 DLL, runs the self-tests and checks each supplied executable. Both paths are optional for local builds. Supply both for release verification. The installable ZIP is written to `build/graphics-release/`.

## Credits and license

Derived from [FTG Borderless Fix](https://github.com/Bezimienny111/FTGBorderlessfix) by Bezimienny111. The extender source is distributed under the [GNU General Public License v3](LICENSE). Game content shown in the screenshots belongs to its respective owners.
