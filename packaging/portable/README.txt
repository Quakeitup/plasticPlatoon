Plastic Platoon Demo

Extract the entire archive to a folder you can write to. Open a terminal in
that folder and run ./play-pc.sh for borderless fullscreen at your desktop
resolution. The demo includes all game data it needs. For the supported Linux
architecture and runtime requirements, see DEMO-BUILD.txt in the demo archive.

If fullscreen fails, launch in a window:
  ./play-pc.sh +set vid_fullscreen 0 +set r_mode 4
If OpenGL fails, add +set vid_renderer soft to that command. Run
./play-portable.sh to use your saved display settings on later launches.

Select New game / saves, then Medium. Walk up to the war table to start the
briefing. When the General finishes, walk through the Deploy door to begin
the campaign. After Swing Extraction and the Quartermaster, the demo end card
appears and the game returns to the main menu automatically.

WASD moves, the mouse looks, left click fires, right click aims, Space jumps,
and Esc opens the menu. F2 opens Save Game and F3 opens Load Game. See
Options & controls in the game for gamepad settings and bindings.

Send playtest feedback at https://github.com/suntank/plasticPlatoon/issues
Include the build version, your Linux distribution and graphics hardware, and
what you were doing when the problem occurred.

Settings and saves are stored in this folder's baseq2 directory. Build
instructions are in the matching source archive and at
https://github.com/suntank/plasticPlatoon. See LICENSE and ASSET-LICENSE.md
for engine and asset notices.
