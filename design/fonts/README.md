# Fonts

| File | What | Source | SHA-256 |
| --- | --- | --- | --- |
| `InterVariable.ttf` | Inter 4.1, variable (axes `wght` 100–900 and `opsz` 14–32; OpenType features include `tnum` for tabular numerals) | Release v4.1 of `rsms/inter` on GitHub, archive `Inter-4.1.zip` (SHA-256 `9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e`) | `4989b125924991b90d05b2d16e0e388c48f7d5bb8b30539bbf9c755278d0ccaf` |
| `OFL.txt` | The font's licence: SIL Open Font License 1.1 (`LICENSE.txt` of the release) | same archive | |

The plugin embeds the font (P6.5) and the prototype loads it (P1.3); the type styles in `design/tokens.json` set size,
line height, weight, optical size and tabular numerals. Only the upright font is kept, because the interface uses no
italics. The licence notices list the font once the plugin embeds it (`tools/licenses/notices.yaml`).
