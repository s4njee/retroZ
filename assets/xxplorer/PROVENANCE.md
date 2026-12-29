# xxplorer design tokens

`tokens.json` is an unmodified copy of the xxplorer design system's tokens, the source of the
library's colors, type, spacing, radii and sizes (`docs/library-plan.md`, decision 2). Its theme is
dark, with a red accent.

| File | Source | Version | SHA-256 |
|---|---|---|---|
| `tokens.json` | The *xxplorer* design system artifact (`project/tokens.json`), read from xxplorer's own theme | tokens of 2026-12-23, copied 2026-12-27 | `cefb45445885301e0b2ee12f54621eec500e0a90628f9e7369c611d1baaccef8` |

`tools/gen-xxplorer-tokens.py` turns it into `src/library/ui/Tokens.h`; the `xxplorer_tokens` test
fails if the header is out of date. To update the tokens, replace `tokens.json`, update this table
and run the script.

The console glyphs and the star in `src/library/ui/Icons.cpp` are additions for retroZ, drawn to
the system's icon rules (a 24-unit grid and a round 2-unit stroke). The console glyphs depict
hardware and controllers using original paths. The other icons come from the design system.
The copied tokens and icons have a recorded source and need a redistribution grant from the
design system's owner before the licensing review can be closed.

## Xcalibur Inter

The three TTF files in `assets/fonts/xcalibur-inter/` identify their family as **Xcalibur Inter**
and their version as `4.001;git-66647c0bb`. Their copyright and OFL 1.1 notice match the
[Inter source revision's license](https://github.com/rsms/inter/blob/66647c0bb/LICENSE.txt),
which declares no Reserved Font Name. Distribute the copied fonts under OFL 1.1 with their
copyright and license text. [SIL's OFL bundling guidance](https://openfontlicense.org/ofl-faq/)
