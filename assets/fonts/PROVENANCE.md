# Fonts

The high-resolution GUI themes and the library draw text with these fonts. They are built into the binary
(`cmake/Fonts.cmake`), so every platform and every test draws with the same files.

| Directory | Font | Source | Version | License |
|---|---|---|---|---|
| `plex-sans/` | IBM Plex Sans Regular, Medium and SemiBold (`fonts/complete/ttf/`) | https://github.com/IBM/plex | tag `@ibm/plex-sans@1.1.0` (font version 3.005) | SIL Open Font License 1.1 (`plex-sans/LICENSE.txt`) |
| `xcalibur-inter/` | Xcalibur Inter Regular, Medium and SemiBold: static cuts of Inter's variable font at weights 440, 530 and 600, renamed | the xxplorer design system (`crates/gui/blackbird/assets/fonts/` in its repository), made from https://github.com/rsms/inter | copied 2026-12-27 | SIL Open Font License 1.1 (`xcalibur-inter/LICENSE.txt`) |

The files are unmodified copies of their sources. Plex Sans is the typeface of the Blackbird design
system, and Xcalibur Inter that of the xxplorer one, which the library uses.
