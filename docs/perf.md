# Emulator performance

## Sega Saturn

Beetle Saturn is the default. It draws on the CPU and supports Saturn's internal
backup memory and its backup cartridge. Kronos draws using OpenGL. Select it with
`retroz --core kronos path/to/game.cue` when it is available for your platform.

The original Saturn fixture sets up backup memory and loops on the SH-2. On Linux
x86-64 translated on an Apple M1 Max, Beetle Saturn v1.29.0 `ccba526` ran 180
frames headless in 4.60 seconds after loading, about 39 fps. The test uses synthetic
timing and memory writes. Titles with active graphics and sound need their own
measurements.

On the same translated host, Kronos v2.7.0 `6709c1d` ran 180 frames at 14 fps with
Mesa's llvmpipe software renderer. It spent about 25 seconds initializing OpenGL
and loading the disc. This measures the software-rendered development VM. Kronos's
speed on a hardware OpenGL driver remains to be measured.

To measure Beetle Saturn on a Linux machine with the project test fixtures:

```bash
python3 tools/make-test-roms.py build/test-roms
export XDG_DATA_HOME=$(mktemp -d)
mkdir -p "$XDG_DATA_HOME/retroZ/retroZ/system"
cp build/test-roms/saturn-system/*.bin "$XDG_DATA_HOME/retroZ/retroZ/system/"
retroz --headless --frames 180 --verbose build/test-roms/saturn.m3u
```

Use a dedicated `XDG_DATA_HOME` when running the fixture, since it supplies its own
small test BIOS programs under the filenames the cores expect.

## Dreamcast states

On ARM64 Linux, Flycast's original Dreamcast fixture serialized 28,050,696 bytes.
The deflated retroZ file was 29,666 bytes. Saving took 164 ms and loading it on the
next launch took 128 ms. This fixture leaves most emulated memory blank, so games
with more active memory will produce larger files.
