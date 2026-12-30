ViS Ultrawide Mod 0.4.2
=======================
Removes the black bars at the sides of "Village in the Shade" on ultrawide
screens. The game shows more of the world instead of stretching the picture.
It also adds two zoomed-out levels to the game's zoom key (2 on the keyboard).

Made for the Steam version, Ver. 1.33 (build 27130486), on Windows.
Tested at 21:9 (3440x1440) and 32:9 (5120x1440).


INSTALL
-------
1. Close the game.
2. In Steam, right-click Village in the Shade > Manage > Browse local files.
3. Copy everything in this zip into that folder, next to village.exe.
   If a winmm.dll is already there, stop: it belongs to another mod.
4. Start the game and pick your screen's resolution in its settings.

Updating from 0.3.4 or older: the mod used to be called ViS Widescreen Mod.
Delete every file starting with ViSWidescreen, or this version won't turn on.


UNINSTALL
---------
Close the game and delete these files from the game folder:
  winmm.dll   (leave it if another .asi mod needs it)
  ViSUltrawide.asi
  ViSUltrawide.ini
  ViSUltrawide.log
  ViSUltrawide_README.txt
  ViSUltrawide_LICENSE.txt
  ViSUltrawide_THIRDPARTY.txt
No game files are changed, and the mod never touches your saves.


SETTINGS
--------
Open ViSUltrawide.ini in Notepad. Changes apply the next time you start the
game.

  Enabled           1 = on, 0 = off.
  WideWorld         Show more of the world at the sides.
  RemoveBlackPanel  Remove the black panel over the sides.
  ExtendShades      Extend cutscene strips, HUD shading and menu backgrounds.
  WorldHeight       Height in pixels the world is drawn at. 0 = the game's own
                    1080. Higher should be sharper but slower. Untested.
  MaxAspect         Widest picture to show, for example 2.389 for 21:9 on a
                    32:9 screen. 0 = no limit.
  ExtraZoom         Extra zoomed-out levels for the zoom key, separated by
                    commas. Lower = farther out. The game's own levels are
                    1.2, 1.35 and 1.5. 0 = no extra levels.
  KeepZoom          Go back to your zoom level after cutscenes. The unmodded
                    game stays at 1.2.


OTHER MODS
----------
Works alongside Canopy, tested with Bubble Canopy for 1.33. Canopy uses
dinput8.dll and this mod uses winmm.dll, so they don't clash. Individual
Canopy mods have not been tested. Mods that also change the camera or zoom
may show the edges of an area.


KNOWN LIMITS
------------
- The title and save screens keep their side bars. The bars hide stray artwork.
- The end-of-day summary keeps side bars too, as its background is only 16:9.
- A few full-screen pictures in story scenes stay 16:9, as they were painted
  that way. You may see the world on either side of them.
- Levels too far out for your screen's shape are skipped, as the game doesn't
  load enough of the world for them. The limit is about 0.67 at 21:9 and 1.0
  at 32:9, so 32:9 screens get one extra level by default instead of two.
- Icons and menus stay in the middle 16:9 part of the screen.
- Moving the map as far left or right as it goes shows a plain strip.
- Shops, videos and later areas have not all been checked.


IF SOMETHING GOES WRONG
-----------------------
- Look at ViSUltrawide.log in the game folder. If there is no such file, the
  mod isn't being loaded: check that winmm.dll is next to village.exe.
- "This game version isn't supported" means a game update changed something the
  mod needs. The game then runs as if the mod weren't there.
- If the log mentions ViSWidescreen.asi, delete that file. It is an older
  version of this mod.
- When reporting a problem, include the log and a screenshot. Copy the log
  before restarting the game, because each start replaces it.


LINUX AND STEAM DECK (untested)
-------------------------------
Set this as the game's launch option in Steam:
  WINEDLLOVERRIDES="winmm=n,b" %command%
Together with Canopy:
  WINEDLLOVERRIDES="dinput8,winmm=n,b" %command%


LICENCE
-------
Copyright (c) 2026 ViS Ultrawide Mod contributors
ViSUltrawide.asi is free software under the GNU General Public License,
version 3 or later. You may use, change and share it. If you share it, or a
changed version, you must also offer its source code under the same licence.
As an extra permission, it may be combined with Village in the Shade.
It comes with no warranty. Full text: ViSUltrawide_LICENSE.txt.
The source code is in ViSUltrawide-0.4.2-source.zip, offered in the same place
as this download.


CREDITS
-------
winmm.dll is Ultimate ASI Loader v10.1.4 by ThirteenAG, renamed.
The mod also uses SafetyHook by cursey and Zydis by Florian Bernd and Joel
Hoener. Their licences are in ViSUltrawide_THIRDPARTY.txt.
This is an unofficial mod, not connected to Nippon Ichi Software or NIS America.
