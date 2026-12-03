# The Xbox backend

The platform layer for the original Xbox is `runtime/platform/xbox/`: `xbox_gl.c` for the
graphics, on OpenGL ES 1.1 through the port nxdk-gles11, and `xbox_system.c` for
everything else, partly on nxdk's port of SDL 2. It was written against xemu and has not
run on a real console yet.

## Package

The Xbox has a package platform of its own, `xbox` (5), little-endian, but most of it is
what other platforms already have:

- A vertex is the PC's (position, texture coordinates, colour as bytes r, g, b, a), which
  the graphics chip reads as it is.
- Textures are the Dreamcast's: RGB565 for images without alpha, ARGB1555 for alpha that
  is fully on or off, ARGB4444 for the rest, padded to powers of two (at most 1024) and
  stored row by row. The port hands 16-bit pixels to the chip without changing them, and
  its `GL_UNSIGNED_SHORT_4_4_4_4` and `5_5_5_1` are the chip's A4R4G4B4 and A1R5G5B5, so
  the pixels go in as they are. The port swizzles them into its own memory on loading.
- Sounds are 16-bit PCM, music a WAV file at 48000 Hz, the rate the console plays at.
- The binding codes are SDL's game controller buttons and axes, which are Godot's
  `JoyButton` and `JoyAxis` by number.

## Graphics

- The chip transforms, clips and fogs by itself; the GL state of a draw (blending, alpha
  test for punch-through, depth, culling, fog, texture) is only changed where it differs
  from the one before.
- The chip reads vertices from physically contiguous memory, which the package is not.
  The port copies the vertices of each draw into a ring of such memory. The Makefile
  makes that ring 8 MB instead of the port's 2, because it has to hold two frames.
- The exporter's triangle strips are often short, a few vertices each. A draw per strip
  made frames late in the island of the airplane demo (37 to 50 frames per second in
  xemu, a picture that jerked). The strips of a surface are therefore turned into one list
  of triangles every frame and drawn at once: about 1 ms of drawing per frame there,
  and 60 frames per second.
- Quads, the ones on the screen and the particles, are collected and drawn together while
  the state stays the same: a line of text is one draw.
- Translucent surfaces are held back and drawn after the solid ones, the far ones first,
  without writing the depth, as on the PC and the Wii.
- Fog is the chip's own: linear for depth fog, and its exponential fog, which is Godot's
  `1 - exp(-density * depth)`.
- The picture is 640 x 480 at 32 bits; the frame waits for the vertical blank.
- pbkit puts a finished picture on the screen only in its interrupt routine, at the
  vertical blank. When the blank comes while its DPC runs with the interrupts held back,
  the DPC counts the picture as shown although it never was. In xemu that lost one
  picture in 28, very regularly, and the screen stayed on the one before: a moving 2D
  world jumped back and then forward (measured from pictures of the window while the
  camera, logged in the game, moved by the same step every frame). After the flip the
  layer checks which buffer the screen shows (`PCRTC_START`) and puts the picture there
  itself when it is not the one just drawn.
- Each draw's vertices start on a page of their own in the port's staging ring, and the
  ring starts again at the front only after `glFinish` (the port starts again by itself
  without waiting for the chip). The MonoGame Homebrew Toolkit's Xbox layer does this
  because in xemu a draw got stale vertices when two draws shared a page; here it was
  taken over as it is, the jumping above had the other cause.
- Culling is switched on and off once at the start: the port's start state says it is
  off without telling the chip, so a scene of quads only, which never switches it, had
  it on, and mirrored sprites went missing.

## Sound, input, files

- The sounds are mixed in software, as on the PSP, in a thread of the platform layer that
  hands the blocks to nxdk's AC97 driver: 16-bit stereo at 48000 Hz in blocks of 1024
  frames, two kept waiting behind the one that plays (43 ms). Music is read from its file
  in the same thread while it plays.
- SDL's sound device is not used. nxdk's driver reports a block as played only once both
  outputs, the analog one and S/PDIF, have played it, and xemu does not run the S/PDIF
  output: SDL got its first block out and then waited forever, so there was no sound. The
  thread reads the analog output's registers instead (the block it plays, the last block
  it was given, whether it has run dry) and gives it the next block when fewer than two
  are waiting. The MonoGame Homebrew Toolkit's Xbox layer does the same.
- The first pad that is plugged in is the pad, through SDL's game controller. The white
  and the black button are the shoulder buttons. Rumble goes through SDL and is asked for
  again every 30 seconds, as SDL ends it after a minute at most.
- nxdk makes the folder of the program drive D:, on a disc and on the hard disk alike;
  the packages are in `D:\data`. Paths on the Xbox are separated by backslashes; the
  platform layer turns the core's slashes round, and `main.c` reads `boot.txt` through it
  too.
- A saved game is a file `<name>.sav` in `E:\UDATA\RetroRuntime` on the hard disk.
- The language is the one the console is set to in its dashboard.
- The program does not end by itself, as Xbox games do not.
- nxdk's C library prints no floating-point numbers. That only touches what the runtime
  prints for tests, and the log of a test build (`LOG=1`) formats with stb_sprintf, which
  the port has built in.

## Compiler

nxdk compiles with clang for a Windows-like target, and clang then poses as Microsoft's
compiler (`_MSC_VER`, `_WIN32`). Box2D would want Microsoft's headers and Windows' threads
for that, so it is compiled without the two and takes its fallbacks for an unknown
system, which run without threads.

## What was checked

In xemu 0.8.139: the feature scene reports `features: ok`; the main menu and the
airplane demo are drawn as on the PC (sky, textures, translucency, text), and the
airplane demo keeps 60 frames per second around the island with the strips drawn as one
list. The sound was listened to in the Neon League title and race, and it plays;
the output's registers showed it playing on at 48000 Hz without running dry. All other
demos (2D test, both platformers, racing, island, ball roll, stunt track, Highway Pursuit,
Starter Kit Racing, Spelunky's title) start and are drawn as on the PC, at 58 to 60
frames per second.
