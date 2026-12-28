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
the system's icon rules (a 24-unit grid and a round 2-unit stroke). The other icons there are the
system's own.
