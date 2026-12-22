# Icons

All icons are 24 × 24 line icons (2 px stroke, round caps and joins, `currentColor`), so the interface tints them with
the theme's colours. `design/tokens.json` (`icons`) names every icon the interface uses and is the only list of them;
`tools/design/generate_tokens.py` checks that each named file exists and is a 24 × 24 SVG.

| Folder | Source | Licence |
| --- | --- | --- |
| `lucide/` | Lucide 1.95.0 (`lucide-icons/lucide` on GitHub, release archive `lucide-icons-1.95.0.zip`, SHA-256 `e8ecadd3e9a14a5dbc90b9f4696a83ac78ce9a27586df7b8839da2909aa871d3`, as published with the release); only the icons named in `tokens.json`, unchanged | `lucide/LICENSE`: ISC; icons derived from Feather also under MIT (listed in the licence) |
| `sideman/` | Sideman's own instrument icons for Strings (an upright violin), Brass (a trumpet) and Percussion (a pair of maracas), which Lucide does not have; drawn on Lucide's grid and stroke so they sit beside its icons | Sideman's licence (proprietary) |

To add an icon, copy it unchanged from the same Lucide release into `lucide/`, name it in `tokens.json` and run
`python3 tools/design/generate_tokens.py`. The licence notices list Lucide once the plugin embeds the icons
(`tools/licenses/notices.yaml`, P6.5).
