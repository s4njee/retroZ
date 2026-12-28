# Video spike (SX16.1)

Can retroZ afford to play scraped videos in the library's grid ([plan](library-plan.md))? Done on
2026-12-26 on an Apple M1 Max with macOS. **Answer so far: yes, on this Mac.** The clips are made
up; real ones have since been scraped, but not played here. Linux is built for size only, and Windows was skipped.

## What was run

- **The library:** FFmpeg 9.1 (checksum verified) with only the MP4 reader, H.264 and AAC, linked
  into one shared library that exports six functions. `configure` reports "LGPL version 2.1 or
  later". The test opens it at run time, as retroZ would.
- **The player:** an SDL3 window with an OpenGL 3.3 core context at 120 Hz. Each video has one
  decoding thread and a queue of four frames. Frames upload as three planes, and a shader converts
  them. The sound is decoded and thrown away.
- **The clips:** 12 generated clips of 640×480 at 30 fps, 15 seconds, 0.3 to 3.1 Mbit/s, High
  profile; one of 320×240 at 60 fps; one of 1280×720 at 30 fps; and three with heavy noise at 16 to
  42 Mbit/s, far beyond what a preview should be.

The computer was very busy with other work (a load average above 100 on 10 cores), so the timings
are pessimistic.

## Results

CPU is a share of one core. The window alone, with nothing playing, costs 9%.

| Playing | CPU | Added memory | Upload and draw, average / 99th percentile | Frames skipped |
| --- | --- | --- | --- | --- |
| 1 clip (3 runs) | 13–14% | 10–17 MB | 0.1 / 0.6 ms | 0 |
| 12 clips (3 runs) | 63% | 100 MB | 1.0 / 2.4 ms | 0–2 of 1,786 |
| 24 clips | 115% | 197 MB | 1.9 / 4.7 ms | 0 of 3,550 |
| 12 clips, 320×240 at 60 fps | 33% | 53 MB | 0.8 / 4.0 ms | 1 of 3,582 |
| 12 clips, 1280×720 | 161% | 250 MB | 2.6 / 6.4 ms | 12 of 1,751 |
| 3 clips with heavy noise | 96% | 29 MB | 0.3 / 0.9 ms | 0 of 446 |

- One preview costs about 4% of a core. Twelve cost a little over half a core.
- A clip is ready to show 7 to 12 ms after it is opened, well inside the 400 ms delay.
- Memory is about 8 MB for each 640×480 clip, not the 1.8 MB the plan first calculated from the
  queue alone.
- Colors, looping and orientation were checked by eye in a picture of the running window.

**Damaged files:** 18 were tried: cut short, empty, not a video, 12 with random bytes changed, and
three in formats the library leaves out (HEVC, MPEG-4 part 2, H.264 with 4:4:4 color). None crashed
or hung. Damaged ones played what they could; the other five were refused, and would show a still.

## Size

| System | Library | Compressed (gzip) |
| --- | --- | --- |
| macOS arm64 | 2.4 MB | 0.95 MB |
| macOS arm64, `--enable-small` | 1.5 MB | 0.68 MB |
| Linux x86_64 | 3.5 MB | 1.3 MB |
| Linux arm64 | 3.0 MB | 1.3 MB |

These are without MP3, which half of the real videos looked at use for their sound. With it, as
`tools/build-video-runtime.sh` builds it, the macOS arm64 library is 2.5 MB, and 0.98 MB
compressed. The timings above use the 2.4 MB
build. Nothing but the system's own library is needed beside it.
Windows was skipped, as the user asked.

## What it decides

- **Go,** with FFmpeg in a separate `retroz-video` library.
- **The cap for *every visible game* is 12.** The test had room for 24 here, but slower computers are
  unmeasured. Further tiles show stills.
- **Larger clips are the thing to watch:** twelve at 1280×720 cost 2.5 times as much as at 640×480.
  Skyscraper can shrink videos while scraping (`videoConvertCommand`), so the instructions should
  say how if real clips turn out to be large.

## Still to do before SX16.1 is ticked

- [ ] Repeat with real scraped clips. Eight looked at on `freya.local` were H.264 High, yuv420p,
      30 fps, about 30 seconds, 0.4 to 1.0 Mbit/s, and 640×480, 720×480 or 854×480, so the made-up
      clips were a fair stand-in. Wii's are a third larger.
- [x] Add MP3 sound, and measure the size again. *2.5 MB on macOS arm64, 3.1 MB on Linux arm64
      (1.4 MB compressed).*
- [ ] Play videos in retroZ on Linux. *`retroz-video` built with Ubuntu 24.04's GCC reads the clips in
      `tests/data/video/` there, on arm64; nothing has been shown in a window.*
- [ ] Windows: playback is untested. *`retroz-video.dll` builds on Linux with MinGW: 3.5 MB, 1.4 MB
      compressed, and it needs only what comes with Windows.*
- [ ] Run it on a slow computer, to confirm the cap of 12.
