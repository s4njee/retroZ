# FFmpeg, in retroz-video

`retroz-video` is the optional library that plays the videos in retroZ's library. It holds parts of
[FFmpeg](https://ffmpeg.org) 9.1, unmodified, under the GNU Lesser General Public License, version
2.1 or later ([license](COPYING.LGPL-2.1)). FFmpeg is the work of its
[contributors](https://git.ffmpeg.org/ffmpeg.git), not of retroZ's.

- **Source:** <https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz>, SHA-256
  `1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433`. FFmpeg isn't in this
  repository; the script below downloads it and checks it.
- **How it is built:** [`tools/build-video-runtime.sh`](../../tools/build-video-runtime.sh) in
  [retroZ's source](https://github.com/s4njee/retroZ) has every option. Only the MP4 reader and the
  H.264, AAC and MP3 decoders are in it, with none of FFmpeg's GPL or non-free parts; the script
  stops if FFmpeg says its license is another. The code around it is
  [`src/library/RetrozVideo.c`](../../src/library/RetrozVideo.c).
- **Using your own:** retroZ opens the library when it starts, so a changed one can take its place:
  run the script with your changes and put the result where the old one was. That is
  `Contents/Frameworks/` in the Mac app, `usr/lib/retroz/` in the AppImage, and otherwise beside
  retroZ's program. A signed Mac app has to be signed again after that. Without the library, retroZ
  shows pictures instead of videos.

The license is about copyright. H.264 also has patents in some countries, which it doesn't cover.
