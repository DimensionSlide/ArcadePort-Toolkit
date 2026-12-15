# Windows build and how to try Super Off-Road

The toolkit cross-compiles with mingw-w64. The game image is never part of
the repository. A packed exe is a private copy and must stay out of git.

## Build the toolkit

On a machine with mingw-w64, zlib for mingw, and the SDL2 mingw development
files:

```sh
export PKG_CONFIG_PATH=/path/to/SDL2/x86_64-w64-mingw32/lib/pkgconfig
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake
cmake --build build-win --target arcadeport arcadeport-pack
```

`build-win/arcadeport.exe` is the shell. `build-win/arcadeport-pack.exe`
builds a private folder. Copy `SDL2.dll` from the SDL2 mingw bin directory
next to `arcadeport.exe`.

A headless check, with no game data:

```sh
./build/arcadeport --demo
```

That paints one synthetic frame and exits. `--demo --dump frame.raw` writes
320x240 little-endian ARGB.

## Try your own zip

The zip is the MAME romset you already own: `offroad`, `offroadt`, or
`offroadt2p`. Names inside the zip are the usual MAME file names.

```sh
./build/arcadeport /path/to/offroad.zip
```

Or open the window and use Game > Load zip, or drop the zip on the window.

Keyboard defaults: Left and Right steer, Z is gas, X is nitro, 5 is coin,
1 and 2 are start on the two-player set. A pad uses the left stick to
steer, the right trigger for gas, and the A button for nitro. Controls
changes the steering sensitivity and can rebind the four keys. Video
changes scale, fullscreen, CRT strength and vsync. Audio changes volume.
Options toggles the service switch (hold nitro and press service on the
real cabinet; here they are separate). Settings are saved in
`arcadeport.ini` next to the exe.

## Make a standalone folder

```sh
./build/arcadeport-pack offroad /path/to/offroad.zip packed/offroad ./build/arcadeport
```

This writes `packed/offroad/offroad.exe` with the rotated ROMs appended,
plus `boot.c` (the translated master entry; the exe still runs the
interpreter) and `HOWTO.txt`. Run `offroad.exe`. It does not need the zip.
Do not commit `packed/`.

`offroad.exe --check` loads the embedded image, steps the CPUs briefly,
and exits. That is the check that the image is attached. It is not a
proof that the game runs.

## Dump frames without a window

From the directory that contains `arcadeport.exe` (the log is written there):

```sh
arcadeport --machine offroadt --frames 300 --dump-frames frames --trace C:\path\to\offroadt.zip
```

`offroad` uses `--machine offroad`. Each frame is `frames/frame_NNNN.ppm` (320x240, P6). `arcadeport.log` lists every ROM that was found or missing, whether its CRC matches the MAME set, and, when the picture is still blank, the master PC, slave PC and 80186 CS:IP. Dropping the zip on the window does the same load and writes the same log.

```sh
python3 tools/frame_compare.py frames/frame_0299.ppm other.ppm
```

## What you should expect

The window opens. With a real zip the CPUs do run, but this phase does
not boot the game. EEPROM reads are stuck high, the AY chip does not make
tones, video-port writes are not delayed to the next pixel, and the 80186
does not take its external interrupts or run DMA. Attract mode, the title,
and audio are not expected. If the screen stays black or the window stops
updating, that matches the current progress log.

## Frame compare, later

`tools/frame_compare.py` compares two raw frames, or two 320x240 PNGs when
Pillow is installed:

```sh
python3 tools/frame_compare.py a.raw b.raw
```

A MAME snapshot is not the same file. To take one later:

```sh
mame offroad -window -snapsize 320x240 -snapshot_directory snaps
```

Crop it to the 320x240 raster before comparing. Until EEPROM, timing and
the 80186 interrupts match, the diff will not be zero. The harness is
here so that comparison has a place to land.
