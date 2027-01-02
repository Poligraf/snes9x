Snes9x 1.63 for Pandory DX  (SNES emulator, https://github.com/snes9xgit/snes9x)
Test build: the emulator has run on the device; drawing on a second core has not yet.
If anything looks wrong, put an empty file named nodrawthread next to this file.

ADD YOUR GAMES
  Put them in <card>/roms_sfc/  (.sfc .smc .fig .swc .bs .st, or a .zip holding one; not .7z)
  <card>/pandory/snes9x/roms/ works too. Subfolders are not searched.

CONTROLS                    Player 1        Player 2
  Directions                arrows          PageUp PageDown Home End
  Button 1  (SNES Y)        A               K        ISSD: run
  Button 2  (SNES B)        B               L        ISSD: short pass
  Button 3  (SNES A)        C               M        ISSD: long pass, accept
  Button 4  (SNES X)        D               N        ISSD: shoot
  Buttons 5, 6 (SNES L, R)  E, F            O, P
  Start                     1               2
  Select                    I or 5          9 or 6
  Menu                      Select (I) + Start      Select (9) + Start     (or 1 and 2 together)
  Quit                      hold Select (I), then button 4 (player 2: 9, then N)
  No Select button? Tap Start for Start, HOLD Start (over half a second) for Select.
  Turn that off with "Hold Start = Select" in the menu if a game needs Start held down.
  In the menus: button 1 or 3 chooses, button 2 goes back.
  To leave: menu, then "Quit", or hold Select or Start (1) and press button 4.
  USB pad (game chosen with it in EmulationStation):
  Xbox button or Back + Start = menu, Back + button 4 (Y) = quit.
  Start reaches the game when you let go of it.
  Two players pressing Start at the same moment opens the menu.
  Other layout: edit controls.ini (made on the first start).

MENU
  Fast forward (off, 2x, 3x) for slow games such as RPGs. The corner shows the speed really reached.
  Save/load state (4 slots), frame skip, picture (full screen or 512x448), smoothing, volume, show speed,
  reset, choose another game, quit.
  Volume starts at 1 of 10 because the system mixer may be at its maximum.

FILES IT MAKES
  saves/        battery saves (.srm), clock (.rtc), states (.s0-.s3)
  snes9x.ini    menu settings        controls.ini    keys
  snes9x.log    what happened; please send it back after testing. A file named "nolog" turns it off.
  A file named "nothread" draws without the picture thread (try it if the screen stays black).
  options.ini   (optional) Snes9x core options, one per line, e.g. snes9x_overclock_superfx=100%

Not supported: more than two players, mouse and light gun games, BS-X or Sufami Turbo BIOS carts (untested).

Built with Linaro GCC 6.3.1 (static libstdc++), against SDL 2.0.7. Snes9x licence: non-commercial use only, see LICENSE.txt.
