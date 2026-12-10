# Pilotwings Recomp

An unofficial PC port of the SNES game **Pilotwings (USA)**, made by static recompilation: the
game's 65816 code is translated to C and compiled into a native Windows program. The SNES
graphics (PPU), DMA and sound (SPC700 + DSP) chips are provided by an enhanced copy of
[LakeSnes](https://github.com/angelo-wf/LakeSnes) (MIT). The cartridge's DSP-1 maths
coprocessor is emulated in high level (`src/snes/dsp1.c`, written for this port).

**No game data is included.** You need your own ROM dump. The build turns it into
`Pilotwings.exe` on your PC; `gen/` and `build/` contain code derived from the ROM, so don't share them.

![Widescreen flight in the light plane](docs/screenshots/widescreen_flight.png)
![Widescreen skydiving](docs/screenshots/widescreen_skydiving.png)
![The settings menu (F2 or L3 + R3)](docs/screenshots/settings_menu.png)

## Features
- Native x64 executable (OpenGL 3.3), the game logic runs as recompiled C
- **True widescreen** 16:10 / 16:9 during flights (lessons, bonus stages and the attract
  demo): the Mode 7 ground, the sky and horizon, the instrument panel and the 3D objects
  (rings, targets, pylons, balloons, other planes...) all reach the screen edges. The title
  screen and its spinning-logo intro are widescreen too. The menus, briefings and score
  screens are 2D screens built for 4:3, so they stay in the centre. Ground, sky/panel and
  objects can each be turned off on the *Widescreen* page
- **Window modes**: windowed, borderless fullscreen, exclusive fullscreen (pick the display
  mode), window size presets
- **Render resolution** up to 4K (Native / 720p / 1080p / 1440p / 2160p): the game and the
  screen effects are drawn at that resolution and scaled to the window
- **60-120 Hz displays**: the game runs at its native 60 fps, as on the console. Frame pacing
  locks to 60/120/180/240 Hz displays, and black frame insertion is available on 120 Hz+
- **Antialiasing** (Off / 2x / 4x, default off): the Mode 7 ground is sampled 4 or 16 times
  per pixel and averaged, so runway markings and coastlines lose their jagged edges and the
  distant ground stops shimmering
- **Smooth water** (on by default): the sea is drawn as one flat colour that fades into a
  lighter haze towards the horizon, instead of the noisy two-tone dither
- **CRT shaders**: CRT aperture grille, slot mask, shadow mask (with curvature), scanlines, LCD
  grid, composite video, with adjustable scanlines, mask, curvature, bloom, vignette and
  phosphor persistence. Upscaling filters, colour profile, brightness/contrast/saturation/gamma
- Aspect ratio 4:3 (original TV) / square pixels / stretch, integer scaling, blurred-game border
- **Remove sprite limit**, **fast CPU** option (less slowdown)
- **Invert up/down in flight** option (Up climbs); the original uses joystick-style pitch
- **Vehicle engine shake** off by default: the game nudges your plane / vehicle sprite by 1 px
  every other frame to fake engine vibration, which looks like jitter on modern displays.
  Turn it on in *Widescreen & enhancements* for the original look
- Keyboard + any SDL-supported gamepad (Xbox, PlayStation, Switch Pro...), all rebindable in game,
  two keys per button, analog stick as D-pad
- Save states (F5 / F7), screenshots (F12), fast forward (hold Tab)
- **Extras**: the box, the cartridge and the manual in 3D (*Settings > Extras > View box /
  View cartridge / View manual*). Turn them around, zoom in, leaf through all 24 pages of the
  manual
- Louder output: Volume 100 is twice the console's level, with a soft limiter so loud peaks
  don't clip (the game mixes well below full scale)

## Building
You need:
- Windows 10/11 x64
- **Visual Studio 2022 Build Tools** (free, or any Visual Studio 2022 edition): in the
  installer pick *Desktop development with C++* and make sure **C++ CMake tools for Windows**
  and **C++ Clang tools for Windows** are ticked
- **Python 3.8+** from python.org (tick *Add python.exe to PATH* when installing)
- Your own **Pilotwings (USA)** ROM (SHA-1 `fe941ba251acf329f028a1603a43562db2c75e51`;
  headered .smc files are accepted)

### With the builder
Run **Builder.exe** (`builder\build_builder.bat` makes it), choose your ROM, click **Build**,
then **Play**. By default the game is built into the folder Builder.exe is in; **Browse...**
picks another one. The output folder gets `Pilotwings.exe`, `SDL2.dll`, the `extras\` folder
(pictures and model for the 3D viewer) and a `pilotwings.ini` that points at your ROM.

### From the command line
```
build_game.bat "C:\path\to\Pilotwings (USA).sfc" "C:\Games\Pilotwings"
```
does the same as the builder. For development, `build.bat "C:\path\to\Pilotwings (USA).sfc"`
builds `build\Release\Pilotwings.exe` and `pw_selftest.exe` in place and remembers the ROM path
(`rom_path.txt`). While you play, the game notes any code it had to interpret in
`entries_found.txt`; building again picks those up and recompiles them too.

## Playing
Run `Pilotwings.exe` (or `build\Release\Pilotwings.exe` after `build.bat`). It finds the ROM from
`pilotwings.ini`, the command line, or a file picker on first start. At start-up a note says how
to open the settings: F2, or L3 + R3 on a gamepad.

| Action | Keyboard | Gamepad |
|---|---|---|
| Nose down / lean forward (Up) | Up | D-pad / left stick |
| Nose up / lean back (Down) | Down | D-pad / left stick |
| Turn left / right | Left / Right | D-pad / left stick |
| Throttle up / parachute / flare (A) | X | B |
| Throttle down / brake (B) | Z | A |
| Change view / missile (L / R) | Q / W | LB / RB |
| Start / pause | Enter | Start |
| Title screen cursor (Select) | Right Shift | Back |
| Settings menu (open / close) | F2 (or Esc) | L3 + R3 (click both sticks), or Guide |
| Fullscreen toggle | F11 or Alt+Enter | |
| Save / load state | F5 / F7 | |
| Fast forward | hold Tab | |
| Screenshot | F12 (saved to `screenshots\`) | |

The settings menu is a 4:3 panel (centred on widescreen windows). It pauses the game and holds every option, plus save/load state,
**Restart game** (a full power cycle) and **Close game**, both with a confirmation.
In the menu: arrows / D-pad to move, Enter / A to select, Left/Right to change a value,
Esc / Backspace / B to go back. The *Controls* page lists what each input does in the game,
with a controller column and a keyboard column to rebind it (Left/Right picks the column, Enter / A
changes it, Del / X clears it). The triggers can be used too, and an input that is already taken is
swapped. Other keys are on the *Hotkeys* page; F2 and Esc always open the menu. Settings are saved to `pilotwings.ini` next to
the exe; delete it to get the defaults back (exclusive fullscreen at the desktop resolution,
16:9 widescreen, VSync on, no CRT effect, antialiasing off, smooth water).

The menu uses the game's own menu font: the 8x16 letters, digits and punctuation are read at
startup from your ROM (an uncompressed 4bpp sheet at file offset `$66000`) and drawn with the
game's white-to-grey shading. Nothing from the game is stored in the source.
Moving the cursor plays the game's menu cursor sound (sound command `$80`) and choosing an
option plays its confirm sound (`$60`). They are made by the game's own sound driver on a
scratch copy of the sound chip (not during a flight, where the engine sound would leak in)
and saved as `menusound.bin`, so later starts have them from the first frame.

### The 3D viewer (Extras)
| Action | Mouse | Keyboard | Gamepad |
|---|---|---|---|
| Rotate | left-drag | arrow keys (Up / Down in the manual) | right stick |
| Pan | right-drag | | left stick |
| Zoom | wheel | + / - | triggers, D-pad Up / Down |
| Turn a page (manual) | click the left / right half, back / forward buttons | Left / Right, Page Up / Down, Space | LB / RB, D-pad Left / Right, A |
| Reset the view | | R or Home | Y |
| Show / hide the controls table | click *Controls* | C | X |
| Back to the menu | | Esc, F2 or Backspace | B, Start, L3 + R3 |

Its files are in `extras\` next to the exe (or the source tree's `extras\` when run from
`build\Release`). `tools\prepare_extras.py` makes them from `box art\`: the six box faces from
`box art\upscale\`, the manual's 24 page scans taken as they are from `box art\manual.pdf`, and
the cartridge from `box art\cartridge\snes_cartridge.blend`. That .blend is read directly (no
Blender needed): `tools\blendfile.py` parses its SDNA, the mesh is triangulated with smooth
normals and tangents (`cart.mesh`), its packed colour / normal / occlusion-roughness textures
are extracted, and `box art\cartridge\label.png` replaces the model's placeholder label. It
needs Python 3.14+ (the .blend is zstd-compressed), Pillow, numpy and pypdf. The viewer decodes
the JPEGs with Windows' WIC and draws with OpenGL: 4x multisampled, depth-tested, normal-mapped.

## How it works
- `tools/recomp.py` walks the code from the reset/NMI/IRQ vectors (plus the entry points in
  `config/entries.txt`), tracks the 8/16-bit register modes, and emits every basic block as a C
  function in `gen/`. `src/rt.c` dispatches the blocks and runs anything not recompiled on
  LakeSnes's interpreter, logging its address for the next build.
- `pw_selftest.exe "path\to\rom.sfc"` runs every recompiled block against the interpreter from
  random CPU states and compares registers, flags and memory.
- **DSP-1.** Pilotwings uses the DSP-1 for its 3D maths (Mode 7 matrices, projecting
  objects, rotations). `src/snes/dsp1.c` implements its command set with the fixed-point
  algorithms reverse-engineered by the emulation community, on the cartridge's
  `$30-$3F:8000-FFFF` ports.
- **Widescreen.** The PPU draws extra columns on each side. A flight is on screen when bit 7 of
  WRAM `$12` is set (`$80` flying, `$88` crashing); only then may the side columns show the layers and sprites. The instrument
  panel (top 47 lines, BG2/BG3) is detected from its scroll split and its edge columns are
  repeated outwards; the sky and the Mode 7 ground are simply drawn wider. The game drops 3D
  objects whose projected X is off the 256-px screen: the hooks in
  `config/imm_overrides.txt` (`00864B`, `0086EE`, `0086F5`, `0086FA`, `0097B7`) let through
  those that land in the side areas.
- **Horizon panorama.** The mountains (BG2) are a 1536-px ring that the game streams into its
  512-px map one column per frame, just left of the view, so map columns in the side areas can
  be stale. For side pixels the PPU reads the map entry from the game's full panorama table in
  WRAM (`7E:3000`, position in `$1FF0`) instead.
- **Sprite limits.** Only sprites in the original 256-px area count toward the console's
  32-sprite / 34-sliver line budget; ones in the side areas are drawn on top, so they can't
  push out on-screen sprites.
- **Frame pacing.** On 60/120 Hz displays a game frame runs every N refreshes, but never ahead
  of the real clock (in case vsync stops blocking), and stalls are dropped, not caught up.
- **Raster IRQ timing.** Recompiled code takes interrupts between blocks, a little later than
  the console. When the game sets an H/V IRQ for a point on the current line that has just
  passed, it fires at once (`snes_lateIrqCheck` in `src/snes/snes.c`); without that, Pilotwings
  sometimes misses its ground (Mode 7) switch while diving. The check runs only once the line
  ($4209/$420A) is written: the game writes the dot first, and that half-set timer (new dot,
  old line) could look passed with the fast CPU setting, switching on the ground at the top of
  the view, so the sky and distant mountains disappeared. `--cpufast` in test mode turns on
  the fast CPU setting.
- **Antialiasing and smooth water.** For each pixel whose top layer is the Mode 7 ground,
  `ppu_mode7Filtered` (in `src/snes/ppu.c`) samples the map at N x N points spread inside
  the pixel, using the line's matrix, and averages the colours. Colours are carried in 1/16
  steps of the console's 5-bit values through colour math, so averages and the haze gradient
  don't band. The sea is Mode 7 tile 0 (the fill tile outside the map): when that tile uses
  at most four blue palette entries, those entries are drawn as the tile's average colour,
  lightened by distance. Distance comes from the texel step across the line.
- **Hidden HUD sprites.** In flight the game hides the altimeter gauge by parking its sprites
  at x = -32, which is off a 4:3 screen but inside the widescreen side area, so sprites at
  exactly that position are skipped.
- **Title screen.** The title picture is a Mode 7 logo on an empty map, with clouds and sea
  made of a 256-px strip of 64x64 sprites. Outside flight, Mode 7 lines draw into the side
  areas, and the strip's sprites also draw 256 px to the left and right (as do the sea
  sprites on the text lines below it), but only on lines where sprites reach both the left
  and the right edge, i.e. where the strip is. Outside flight no other sprite draws in the
  side areas: the lesson map parks its labels off-screen before sliding them in. Every Mode 1
  screen stays 4:3.
- Test mode (no window): `Pilotwings.exe rom.sfc --test --defaults --out=t/x --frames=N
  --dump=f1,f2 --press=START@500+4,B@1000+600`. `--aa=0|1|2` and `--water=0|1` set
  antialiasing and smooth water. `--trace=FROM-TO` logs I/O writes with the instruction address,
  `--watchw=LO-HI` adds WRAM writes to the trace, `--pclog=PC@ADDR,...` logs registers and
  WRAM words whenever PC is reached, and `--watchsfx` logs sound commands.
  `--loadstate=PATH` / `--savestate=FRAME:PATH` start from or write a save state.
  `--view=box|cart|manual[:LEAVESx100][@yaw,pitch,zoom][#]` renders the 3D viewer to
  `<out>_view.bmp` (`--viewsize=WxH`, default 1600x900; `#` opens the controls table).

## Known limitations
- Tested headless through the title, the attract demo, the lesson menus, the light plane and
  skydiving. The hang glider, rocket belt, helicopter stage and bonus stages haven't been
  played through on this port yet. If something draws wrong in the side areas, turn off
  that part on the *Widescreen* page.
- The game updates its height and pitch only every one to four frames, so climbing and diving
  are less smooth than turning and flying ahead.

## License
The code written for this port is released under the [MIT License](LICENSE). LakeSnes is MIT
licensed (`third_party/LakeSnes/LICENSE.txt`) and SDL2 uses the zlib license
(`third_party/SDL2/COPYING.txt`).

Pilotwings, its code, graphics and sound, and the box, manual and cartridge pictures in
`extras/` belong to Nintendo and are not covered by this license. This project is not
affiliated with or endorsed by Nintendo. No ROM is included: you need your own dump.
