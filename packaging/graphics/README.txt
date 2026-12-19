FTG Graphics Extender 1.0.0-beta.2

This package includes Borderless Fix, UI scaling and the water and cloud effects.

The DLL selects the executable profile at startup. The supported x86
executables both report version 1.3.0. Their SHA-256 hashes start with
4DDC08B9 for Steam and 8B889C71 for GOG.

Extract ddraw.dll and FTGWindow.ini beside FTG.exe. If you already use a
DirectDraw wrapper, keep a backup of that DLL and your settings before
replacing them.

Use windowed mode in FTG for Borderless Fix. If the game reports a 16-bit
color error, enable Reduced color mode (16-bit) in the compatibility settings
for FTG.exe. Borderless=0 restores the window frame on the next launch.

In a campaign, open Menu > Options. The Graphics panel appears beside the
game options. Adjust UI Scale and Top Bar Scale or toggle Water Waves and
Map Clouds independently. Graphics settings apply immediately and are saved
to FTGWindow.ini. A scale of 100% uses the game's original UI size.
The water and cloud switches are off in the supplied INI.

Source and GPLv3 license: https://github.com/Bezimienny111/FTG-Graphics-Extender/tree/v1.0.0-beta.2
