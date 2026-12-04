# Blackbird design tokens

`tokens.json` is an unmodified copy of the Blackbird design system's tokens, the source of the
Blackbird GUI theme's colors, type, spacing, radii and shadows (`docs/themes-plan.md`,
decision 5).

| File | Source | Version | SHA-256 |
|---|---|---|---|
| `tokens.json` | The *Blackbird* design system artifact (`project/tokens.json`), built from the rTorrent frontend design | artifact version `1796337897-076a`, tokens version 2, copied 2026-12-03 | `b54825f32b5be605ba0c1d3321aef82eb030650fbe1f2b3773ad3f84e64c4882` |

`tools/gen-blackbird-tokens.py` turns it into `src/gui/themes/BlackbirdTokens.h`; the `blackbird_tokens`
test fails if the header is out of date. To update the tokens, replace `tokens.json`, update
this table and run the script.

The system names red `#e5484d`, blue `#2f9dff` and green `#3fb950` as alternate accents
without their companion colors. The script derives those (the tints, a readable ink and the
text on the fill), as its docstring describes.

Components the design system doesn't have yet (a slider, a radio button, a scroll bar and a
list row) are built in retroZ from these tokens until the system adds them
(`docs/themes-plan.md`, S11.4.2).
