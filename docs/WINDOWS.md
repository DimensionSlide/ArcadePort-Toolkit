# Windows build, the window, and standalone copies

The toolkit cross-compiles with mingw-w64. Game data is never part of the
repository. A packed exe is a private copy and must stay out of git.

## Build the toolkit

On a machine with mingw-w64, zlib for mingw, and the SDL2 mingw development
files (SDL2-devel-2.30.x-mingw):

```sh
export PKG_CONFIG_PATH=/path/to/SDL2/x86_64-w64-mingw32/lib/pkgconfig
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
      -DCMAKE_BUILD_TYPE=Release -DARCADEPORT_STATIC_SDL2=ON
cmake --build build-win --target arcadeport arcadeport-pack
```

With `-DARCADEPORT_STATIC_SDL2=ON` SDL2 (from `libSDL2.a`), libgcc and
winpthread are linked into `arcadeport.exe` (about 1.9 MB, stripped). The exe
then imports only Windows system DLLs (kernel32, user32, gdi32, winmm, imm32,
ole32, oleaut32, setupapi, shell32, version, advapi32, msvcrt) and needs no
`SDL2.dll`. Audio still goes through SDL's WASAPI driver and drawing through
SDL's Direct3D/OpenGL renderers; both are inside the static library.
Without the option the exe links `SDL2.dll`, which must sit next to it.

`arcadeport.exe --demo` paints one synthetic frame and exits.

## Play from your own zip

The zip is the MAME romset you already own: `offroad`, `offroadt` or
`offroadt2p`, with the usual MAME file names inside.

```sh
arcadeport.exe C:\path\to\offroad.zip
```

Or open the window and use Game > Load zip, or drop the zip on the window.

Keyboard defaults: Left and Right steer, Z is gas, X is nitro, 5 is coin,
1 and 2 are start, F11 shows or hides the FPS display. A pad uses the left
stick to steer, the right trigger for gas and A for nitro.

## The window

- It is a normal resizable window: drag any edge or corner, maximize and
  restore. The smallest size is one 1x picture plus the menu bar
  (320 x 262 client pixels).
- While you drag the border of a restored window, the border itself is
  locked to 4:3: the area under the 22 px menu bar keeps exactly the
  320x240 shape, so the picture grows and shrinks with the window and fills
  it edge to edge with no bars. On Windows this is done in WM_SIZING (the
  edge or corner you drag decides which side follows; on a corner the larger
  side wins), and the picture is repainted live during the drag. On other
  systems the window is snapped to 4:3 once the resize settles.
- Maximized or fullscreen, the window size belongs to the OS: the 4:3
  picture is centred with clean bars. Aero Snap layouts are left alone too.
- Scaling is nearest-neighbour, so pixels stay sharp. Video > Integer scale
  (off by default) switches to the largest whole-number scale that fits, so
  every game pixel is the same size, with bars where needed.
- Video > Window size Nx snaps the window to exactly N times the picture
  (1x to 4x) plus the menu bar.
- The menu bar and the FPS display are drawn at native pixels on top, so
  they stay sharp at any size. The FPS display sits in the top-right corner
  of the picture (2x text, 1x when the picture itself is 1x). The app is
  DPI aware on scaled Windows desktops, so Windows does not blur it.

Everything is saved in an ini next to the exe, named after the exe
(`arcadeport.exe` → `arcadeport.ini`, `SuperOffRoad.exe` → `SuperOffRoad.ini`).
Window keys: `win_w`, `win_h` (the restored size), `maximized`, `integer_scale`,
plus `scale`, `fullscreen`, `vsync`, `crt`, `volume`, `mute`, `sensitivity`, `service`, `player`, `show_fps` and the four key bindings. A
maximized window reopens maximized and Restore returns to the saved size.

Save data, the 93C46 EEPROM (operator settings, bookkeeping) and the
battery RAM (high scores), is written to `<set>.nv` next to the exe
(`offroad.nv`, `offroadt.nv`) on exit, on Reset, before another zip is loaded,
and every 30 seconds. Headless runs (`--frames`) never read or write it, so
their output stays comparable with MAME.

## ArcadePort Builder (Windows GUI)

`ArcadePortBuilder.exe` is built next to `arcadeport.exe` by the mingw build (target
`ArcadePortBuilder`). Since Phase 7b it embeds nothing: Port reads the clean,
ROM-free `arcadeport.exe`, and the compatibility view reads `compat.zz`, both
from the folder that holds `ArcadePortBuilder.exe`, so keep the three files
together. It uses the same `packcore.c` as the command line packer. Both exes
carry Windows VERSIONINFO (CompanyName DimensionSlide, ProductName ArcadePort
Toolkit).

1. Drag your MAME zip onto the window (or Browse..., or drop the zip on the
   builder's icon in Explorer).
2. It reads the zip directory and checks every ROM name, size and CRC
   against the MAME set: game title, board family, ROM check. Other zips get
   a plain explanation of what is supported and why.
3. Target: Windows (.exe standalone). PlayStation, Sega Saturn, Dreamcast
   and Nintendo 64 are shown as coming soon.
4. Output folder (default `ported` beside the builder) and file name (from the game,
   e.g. `SuperOffRoad.exe`).
5. Port writes the standalone exe plus `<name> README.txt`; Open output folder
   and Play are then one click away.

`ArcadePortBuilder.exe <zip> [--out <folder>] --port` does the same without clicks.
If `SDL2.dll` sits beside the builder (a dynamically linked build) it is copied
next to the new exe.

## Make a standalone copy from the command line

```sh
arcadeport-pack [--name FILE] [--emit-c] [offroad|offroadt|offroadt2p|auto] <your.zip> <outdir> <runtime>
arcadeport-pack --identify <your.zip>
arcadeport-pack offroad.zip  SuperOffRoad-win64         build-win/arcadeport.exe
arcadeport-pack offroadt.zip SuperOffRoadTrackPak-win64 build-win/arcadeport.exe
```

Leave out the set (or write `auto`) to identify it from the zip, as the builder
does. `--identify` only prints the check.

The packer runs on the build host (the Linux build packs Windows exes too;
the runtime argument decides the target). It loads the zip with the same
CRC-checked loader as the window (a CRC mismatch stops it), then writes:

- `<outdir>/SuperOffRoad.exe` (or `SuperOffRoadTrackPak.exe`, `SuperOffRoadTrackPak2P.exe`, or `--name`): a copy of the runtime with the
  game image appended. The image is an `APG1` block (machine id, the five
  ROM regions as loaded, and the EEPROM image from the zip), followed by an
  8-byte trailer: block size (uint32, little endian) and `APGX`.
- `<name> README.txt` for the person who runs it.
- `SDL2.dll`, copied only if one sits next to a dynamically linked runtime.
- `boot.c` only with `--emit-c`: the translated master entry, for study.

At start-up the runtime looks for the trailer at the end of its own file. If
it is there it loads the image, titles the window with the game name
("Super Off-Road", "Super Off-Road Track-Pak"), and boots straight in; no
zip is opened. Game > Load zip is removed and dropped files are ignored;
Reset, Pause and Quit stay. Ini, log and `.nv` save are next to the exe, so
the folder is portable; keep it somewhere writable.

This is an embedded ROM payload run by the same interpreter as the zip
path (Z80 x2 and 80186 cores). It is not a static recompilation. A packed
exe gives byte-identical frames and audio to loading the same zip.

The output contains copyrighted ROM data. It is for your own use: never
commit it (`*.exe`, `*.zip`, `packed/` are gitignored) and never post it.

## Headless runs

From the directory that contains the exe (the log is written there):

```sh
arcadeport --machine offroadt --frames 300 --dump-frames frames --trace C:\path\to\offroadt.zip
SuperOffRoad.exe --frames 3000 --dump-frames fr --script "f150-160:coin1,f200-205:start1,f900-:gas1" --dump-wav out.wav
```

Frames are `frames/frame_NNNN.ppm` (320x240, P6); `--dump-wav` writes 44.1 kHz
mono. The log lists every ROM found or missing and whether its CRC matches
the MAME set. `tools/frame_compare.py` compares two frames.
