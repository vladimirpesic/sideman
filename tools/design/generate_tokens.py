#!/usr/bin/env python3
"""Generate plugins/sideman/ui/DesignTokens.h and design/prototype/tokens.css from design/tokens.json (plan §5.5).

Before writing, the values are checked: every contrast rule of the file holds in both themes (WCAG 2 contrast, with
translucent colours composited over the theme's background), durations stay within the motion maximum, the regions
fill the default window height, sizes are ordered, text styles are sane, names are valid C++ identifiers, and every
icon is a 24 × 24 SVG file in design/.

The C++ header serves the plugin (tasks P1.2, P6.5); the style sheet serves the clickable prototype (P1.3), so both
always show the same values.

Usage: generate_tokens.py [--check]
  --check   compare the generated files with the committed ones instead of writing them (CI gate)
Exit status: 0 on success, 1 when --check finds a file out of date, 2 when tokens.json is invalid.
Standard library only (plan F-14).
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys
import xml.etree.ElementTree as ElementTree

ROOT = pathlib.Path(__file__).resolve().parents[2]
DESIGN = ROOT / "design"
SOURCE = DESIGN / "tokens.json"
OUTPUT = ROOT / "plugins" / "sideman" / "ui" / "DesignTokens.h"
OUTPUT_CSS = DESIGN / "prototype" / "tokens.css"
# CSS equivalents of the easings (the same curves as juce::Easings).
CSS_EASINGS = {"easeOutCubic": "cubic-bezier(0.33, 1, 0.68, 1)", "easeInOutCubic": "cubic-bezier(0.65, 0, 0.35, 1)"}

COLOUR = re.compile(r"#([0-9A-Fa-f]{6})([0-9A-Fa-f]{2})?")
IDENTIFIER = re.compile(r"[a-z][A-Za-z0-9]*")
CPP_KEYWORDS = {
    "alignas", "alignof", "and", "asm", "auto", "bool", "break", "case", "catch", "char", "class", "concept", "const",
    "consteval", "constexpr", "constinit", "continue", "default", "delete", "do", "double", "else", "enum", "explicit",
    "export", "extern", "false", "float", "for", "friend", "goto", "if", "inline", "int", "long", "mutable",
    "namespace", "new", "noexcept", "not", "nullptr", "operator", "or", "private", "protected", "public", "register",
    "requires", "return", "short", "signed", "sizeof", "static", "struct", "switch", "template", "this", "throw",
    "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile",
    "while", "xor",
}
THEME_COLOURS = (
    "background", "surface1", "surface2", "hairline", "textPrimary", "textSecondary", "accent", "accentHover",
    "accentPressed", "accentText", "accentFill", "accentFillHover", "accentFillPressed", "onAccent", "success",
    "warning", "danger", "scrim", "shadow", "glassHighlight",
)
EASINGS = ("easeOutCubic", "easeInOutCubic")
SVG_NAMESPACE = "{http://www.w3.org/2000/svg}"


class TokenError(Exception):
    """tokens.json, or a file it names, does not meet the rules."""


# --- Colour -------------------------------------------------------------------------------------------------------------

def parse_colour(text: str, where: str) -> tuple[int, int, int, int]:
    """#RRGGBB or #RRGGBBAA → (r, g, b, a)."""
    match = COLOUR.fullmatch(text)
    if match is None:
        raise TokenError(f"{where}: '{text}' is not #RRGGBB or #RRGGBBAA")
    rgb = int(match.group(1), 16)
    alpha = int(match.group(2), 16) if match.group(2) else 255
    return (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, alpha


def argb(colour: tuple[int, int, int, int]) -> str:
    red, green, blue, alpha = colour
    return f"0x{alpha:02X}{red:02X}{green:02X}{blue:02X}"


def composite(colour: tuple[int, int, int, int], below: tuple[int, int, int]) -> tuple[int, int, int]:
    alpha = colour[3] / 255
    return tuple(round(c * alpha + b * (1 - alpha)) for c, b in zip(colour[:3], below))  # type: ignore[return-value]


def luminance(rgb: tuple[int, int, int]) -> float:
    def channel(value: int) -> float:
        c = value / 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    red, green, blue = (channel(v) for v in rgb)
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(first: tuple[int, int, int], second: tuple[int, int, int]) -> float:
    lighter, darker = sorted((luminance(first), luminance(second)), reverse=True)
    return (lighter + 0.05) / (darker + 0.05)


# --- Checks -------------------------------------------------------------------------------------------------------------

def require(condition: bool, message: str) -> None:
    if not condition:
        raise TokenError(message)


def check_name(name: str, where: str) -> None:
    require(IDENTIFIER.fullmatch(name) is not None and name not in CPP_KEYWORDS,
            f"{where}: '{name}' is not usable as a C++ name (lower camel case, not a keyword)")


def check_themes(tokens: dict) -> dict[str, dict[str, tuple[int, int, int, int]]]:
    themes = tokens.get("themes", {})
    require(set(themes) == {"dark", "light"}, "themes: exactly 'dark' and 'light' are required")
    parsed: dict[str, dict[str, tuple[int, int, int, int]]] = {}
    for name, theme in themes.items():
        colours = theme.get("colours", {})
        require(tuple(colours) == THEME_COLOURS,
                f"themes.{name}.colours: expected the keys {', '.join(THEME_COLOURS)} in this order")
        parsed[name] = {key: parse_colour(value, f"themes.{name}.colours.{key}") for key, value in colours.items()}
        require(parsed[name]["background"][3] == 255, f"themes.{name}.colours.background must be opaque")
        for level in ("level1", "level2"):
            opacity = theme.get("shadowOpacity", {}).get(level)
            require(isinstance(opacity, (int, float)) and 0 < opacity <= 1,
                    f"themes.{name}.shadowOpacity.{level} must be in (0, 1]")
        noise = theme.get("glassNoiseOpacity")
        require(isinstance(noise, (int, float)) and 0 <= noise <= 1, f"themes.{name}.glassNoiseOpacity must be in [0, 1]")
    return parsed


def check_contrast(tokens: dict, colours: dict[str, dict[str, tuple[int, int, int, int]]]) -> list[str]:
    """Returns the failed contrast rules, one line each."""
    failures = []
    for rule in tokens.get("contrast", []):
        for theme, palette in colours.items():
            page = palette["background"][:3]
            foreground_colour = palette.get(rule["foreground"])
            require(foreground_colour is not None, f"contrast: unknown colour '{rule['foreground']}'")
            for background in rule["backgrounds"]:
                background_colour = palette.get(background)
                require(background_colour is not None, f"contrast: unknown colour '{background}'")
                below = composite(background_colour, page)
                above = composite(foreground_colour, below)
                ratio = contrast(above, below)
                if ratio < rule["minimum"]:
                    failures.append(f"{theme}: {rule['foreground']} on {background} is {ratio:.2f}:1, "
                                    f"needs {rule['minimum']}:1 ({rule['use']})")
    return failures


def check_motion(motion: dict) -> None:
    durations = motion["durations"]
    maximum = durations["maximum"]
    for name, value in durations.items():
        check_name(name, "motion.durations")
        require(isinstance(value, int) and 0 < value <= maximum, f"motion.durations.{name} must be 1…{maximum} ms")
    for name, easing in motion["easings"].items():
        check_name(name, "motion.easings")
        require(easing in EASINGS, f"motion.easings.{name}: '{easing}' is not one of {', '.join(EASINGS)}")
    require(0 < motion["spring"]["dampingRatio"] <= 1.0, "motion.spring.dampingRatio must be in (0, 1]")
    require(0 < motion["spring"]["response"] <= maximum, f"motion.spring.response must be 1…{maximum} ms")


def check_layout(tokens: dict) -> None:
    layout = tokens["layout"]
    window = layout["window"]
    require(window["minimumWidth"] <= window["defaultWidth"] <= window["maximumWidth"]
            and window["minimumHeight"] <= window["defaultHeight"] <= window["maximumHeight"],
            "layout.window: minimum ≤ default ≤ maximum must hold for width and height")
    regions = layout["regions"]
    total = sum(regions[name] for name in ("header", "listen", "describe", "generate", "takes"))
    require(total == window["defaultHeight"],
            f"layout.regions: the regions add up to {total} px, the default window height is {window['defaultHeight']}")
    require(regions["takesShort"] <= regions["takes"], "layout.regions.takesShort must not exceed takes")
    breakpoints = layout["breakpoints"]
    require(window["minimumWidth"] < breakpoints["narrowWidth"] < breakpoints["wideWidth"] <= window["maximumWidth"],
            "layout.breakpoints: minimum width < narrowWidth < wideWidth ≤ maximum width")
    require(layout["scale"]["minimum"] < 1.0 < layout["scale"]["maximum"], "layout.scale must include 1.0")
    for group in ("radius", "spacing"):
        values = list(tokens[group].values())
        require(values == sorted(values) and len(set(values)) == len(values), f"{group}: values must increase")
    require(layout["hitTarget"] >= 24, "layout.hitTarget must be at least 24 px")


def check_type(tokens: dict) -> None:
    font = DESIGN / tokens["type"]["file"]
    require(font.is_file(), f"type.file: {font.relative_to(ROOT)} does not exist")
    low, high = tokens["type"]["opticalSizeRange"]
    require(0 < low < high, "type.opticalSizeRange must be [low, high]")
    for name, style in tokens["type"]["styles"].items():
        check_name(name, "type.styles")
        require(style["lineHeight"] >= style["size"] > 0, f"type.styles.{name}: lineHeight must be ≥ size > 0")
        require(100 <= style["weight"] <= 900, f"type.styles.{name}: weight must be 100…900")


def check_icons(tokens: dict) -> dict[str, str]:
    """Returns icon name → file name, after checking every file."""
    files: dict[str, str] = {}
    paths_by_file: dict[str, str] = {}
    for name, relative in tokens["icons"].items():
        check_name(name, "icons")
        path = DESIGN / relative
        require(path.is_file(), f"icons.{name}: {path.relative_to(ROOT)} does not exist")
        try:
            root = ElementTree.parse(path).getroot()
        except ElementTree.ParseError as error:
            raise TokenError(f"icons.{name}: {relative} is not valid XML: {error}") from error
        require(root.tag == f"{SVG_NAMESPACE}svg" and root.get("viewBox") == "0 0 24 24",
                f"icons.{name}: {relative} must be an SVG with viewBox '0 0 24 24'")
        file_name = path.name
        require(paths_by_file.get(file_name, relative) == relative,
                f"icons.{name}: {file_name} also names a different file ({paths_by_file.get(file_name)})")
        paths_by_file[file_name] = relative
        files[name] = file_name
    return files


# --- Output -------------------------------------------------------------------------------------------------------------

def number(value: float) -> str:
    text = repr(float(value))
    return f"{text}f"


def render(tokens: dict, colours: dict[str, dict[str, tuple[int, int, int, int]]], icons: dict[str, str]) -> str:
    lines = [
        "// Generated by tools/design/generate_tokens.py from design/tokens.json (plan §5.5). Do not edit: change the",
        "// JSON and run the generator. Colours are 0xAARRGGBB; sizes in pixels at 100 % scale; times in milliseconds.",
        "// clang-format off",
        "#pragma once",
        "",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        "namespace sideman::ui::tokens",
        "{",
        "struct ColourScheme",
        "{",
    ]
    lines += [f"    std::uint32_t {key};" for key in THEME_COLOURS]
    lines += [
        "};",
        "",
        "struct Shadow",
        "{",
        "    float offsetY;",
        "    float blur;",
        "    float opacity;",
        "};",
        "",
        "struct Theme",
        "{",
        "    ColourScheme colours;",
        "    Shadow level1;",
        "    Shadow level2;",
        "    float glassNoiseOpacity;",
        "};",
    ]
    elevation = tokens["elevation"]
    for name in ("dark", "light"):
        theme = tokens["themes"][name]
        lines += ["", f"inline constexpr Theme {name}{{", "    .colours = {"]
        lines += [f"        .{key} = {argb(colours[name][key])}," for key in THEME_COLOURS]
        lines += ["    },"]
        for level in ("level1", "level2"):
            lines.append(f"    .{level} = {{.offsetY = {number(elevation[level]['offsetY'])}, "
                         f".blur = {number(elevation[level]['blur'])}, "
                         f".opacity = {number(theme['shadowOpacity'][level])}}},")
        lines += [f"    .glassNoiseOpacity = {number(theme['glassNoiseOpacity'])},", "};"]

    def constants(namespace: str, values: dict, kind: str, suffix: str = "") -> None:
        lines.extend(["", f"namespace {namespace}", "{"])
        for key, value in values.items():
            check_name(key, namespace)
            literal = number(value) if kind == "float" else str(int(value))
            lines.append(f"inline constexpr {kind} {key}{suffix} = {literal};")
        lines.append(f"}} // namespace {namespace}")

    constants("glass", elevation["glass"], "float")
    constants("radius", tokens["radius"], "float")
    constants("spacing", tokens["spacing"], "float")

    type_tokens = tokens["type"]
    low, high = type_tokens["opticalSizeRange"]
    lines += [
        "",
        "struct TextStyle",
        "{",
        "    float size;",
        "    float lineHeight;",
        "    float weight;",
        "    float opticalSize;",
        "    float tracking;",
        "    bool uppercase;",
        "    bool tabular;",
        "};",
        "",
        "namespace type",
        "{",
        f'inline constexpr std::string_view family = "{type_tokens["family"]}";',
        f'inline constexpr std::string_view fontFile = "{pathlib.PurePosixPath(type_tokens["file"]).name}";',
    ]
    for name, style in type_tokens["styles"].items():
        optical = min(max(style["size"], low), high)
        lines.append(
            f"inline constexpr TextStyle {name}{{.size = {number(style['size'])}, "
            f".lineHeight = {number(style['lineHeight'])}, .weight = {number(style['weight'])}, "
            f".opticalSize = {number(optical)}, .tracking = {number(style.get('tracking', 0.0))}, "
            f".uppercase = {'true' if style.get('uppercase') else 'false'}, "
            f".tabular = {'true' if style.get('tabular') else 'false'}}};")
    lines.append("} // namespace type")

    motion = tokens["motion"]
    lines += ["", "namespace motion", "{", "enum class Easing", "{"]
    lines += [f"    {easing}," for easing in EASINGS]
    lines.append("};")
    for key, value in motion["durations"].items():
        lines.append(f"inline constexpr int {key}Ms = {value};")
    lines.append(f"inline constexpr int shimmerPeriodMs = {motion['shimmerPeriod']};")
    for key, value in motion["easings"].items():
        lines.append(f"inline constexpr Easing {key} = Easing::{value};")
    lines += [
        f"inline constexpr float springDampingRatio = {number(motion['spring']['dampingRatio'])};",
        f"inline constexpr int springResponseMs = {motion['spring']['response']};",
        f"inline constexpr float liftScale = {number(motion['liftScale'])};",
        f"inline constexpr float popoverStartScale = {number(motion['popoverStartScale'])};",
        f"inline constexpr float toastSlide = {number(motion['toastSlide'])};",
        "} // namespace motion",
    ]

    layout = tokens["layout"]
    lines += ["", "namespace layout", "{"]
    for group in ("window", "regions", "breakpoints", "suggestionCards"):
        for key, value in layout[group].items():
            check_name(key, f"layout.{group}")
            prefix = {"window": "window", "regions": "region", "breakpoints": "", "suggestionCards": "suggestionCards"}[group]
            name = f"{prefix}{key[0].upper()}{key[1:]}" if prefix else key
            lines.append(f"inline constexpr int {name} = {value};")
    lines.append(f"inline constexpr float minimumScale = {number(layout['scale']['minimum'])};")
    lines.append(f"inline constexpr float maximumScale = {number(layout['scale']['maximum'])};")
    for key, value in layout.items():
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            check_name(key, "layout")
            lines.append(f"inline constexpr int {key} = {value};")
    lines.append("} // namespace layout")

    lines += ["", "namespace timing", "{"]
    for key, value in tokens["timing"].items():
        check_name(key, "timing")
        # Times are in milliseconds; a key ending in "Count" is a plain number.
        lines.append(f"inline constexpr int {key} = {value};" if key.endswith("Count")
                     else f"inline constexpr int {key}Ms = {value};")
    lines.append("} // namespace timing")

    lines += ["", "// Icon files (design/icons/), embedded under these names.", "namespace icons", "{"]
    lines += [f'inline constexpr std::string_view {name} = "{file_name}";' for name, file_name in icons.items()]
    lines += ["} // namespace icons", "} // namespace sideman::ui::tokens", "", "// clang-format on", ""]
    return "\n".join(lines)


def kebab(name: str) -> str:
    return re.sub(r"(?<!^)(?=[A-Z])", "-", name).lower()


def css_colour(colour: tuple[int, int, int, int]) -> str:
    red, green, blue, alpha = colour
    return f"#{red:02X}{green:02X}{blue:02X}" + ("" if alpha == 255 else f"{alpha:02X}")


def css_number(value: float) -> str:
    return f"{float(value):g}"


def render_css(tokens: dict, colours: dict[str, dict[str, tuple[int, int, int, int]]], icons: dict[str, str]) -> str:
    lines = [
        "/* Generated by tools/design/generate_tokens.py from design/tokens.json (plan §5.5). Do not edit: change the",
        "   JSON and run the generator. Sizes in pixels at 100 % scale; times in milliseconds. */",
    ]
    elevation = tokens["elevation"]
    for name in ("dark", "light"):
        theme = tokens["themes"][name]
        selector = ':root, [data-theme="dark"]' if name == "dark" else '[data-theme="light"]'
        lines += ["", f"{selector} {{"]
        lines += [f"  --colour-{kebab(key)}: {css_colour(colours[name][key])};" for key in THEME_COLOURS]
        shadow = colours[name]["shadow"]
        for level in ("level1", "level2"):
            opacity = theme["shadowOpacity"][level]
            lines.append(f"  --shadow-{kebab(level)}: 0 {css_number(elevation[level]['offsetY'])}px "
                         f"{css_number(elevation[level]['blur'])}px rgb({shadow[0]} {shadow[1]} {shadow[2]} / "
                         f"{css_number(opacity * 100)}%);")
        lines += [f"  --glass-noise-opacity: {css_number(theme['glassNoiseOpacity'])};", "}"]

    lines += ["", ":root {"]
    for key, value in elevation["glass"].items():
        lines.append(f"  --glass-{kebab(key)}: {css_number(value)}px;")
    for group in ("radius", "spacing"):
        lines += [f"  --{group}-{kebab(key)}: {css_number(value)}px;" for key, value in tokens[group].items()]
    type_tokens = tokens["type"]
    low, high = type_tokens["opticalSizeRange"]
    lines.append(f'  --font-family: "{type_tokens["family"]}", system-ui, sans-serif;')
    for name, style in type_tokens["styles"].items():
        prefix = f"  --type-{kebab(name)}"
        lines += [
            f"{prefix}-size: {css_number(style['size'])}px;",
            f"{prefix}-line-height: {css_number(style['lineHeight'])}px;",
            f"{prefix}-weight: {css_number(style['weight'])};",
            f"{prefix}-optical-size: {css_number(min(max(style['size'], low), high))};",
            f"{prefix}-tracking: {css_number(style.get('tracking', 0.0))}em;",
            f"{prefix}-transform: {'uppercase' if style.get('uppercase') else 'none'};",
            f"{prefix}-numerals: {'tabular-nums' if style.get('tabular') else 'normal'};",
        ]
    motion = tokens["motion"]
    lines += [f"  --motion-{kebab(key)}: {value}ms;" for key, value in motion["durations"].items()]
    lines += [
        f"  --motion-shimmer-period: {motion['shimmerPeriod']}ms;",
        *[f"  --motion-ease-{kebab(key)}: {CSS_EASINGS[value]};" for key, value in motion["easings"].items()],
        f"  --motion-spring-response: {motion['spring']['response']}ms;",
        f"  --motion-lift-scale: {css_number(motion['liftScale'])};",
        f"  --motion-popover-start-scale: {css_number(motion['popoverStartScale'])};",
        f"  --motion-toast-slide: {css_number(motion['toastSlide'])}px;",
    ]
    layout = tokens["layout"]
    for group in ("window", "regions", "breakpoints"):
        lines += [f"  --layout-{kebab(group)}-{kebab(key)}: {value}px;" for key, value in layout[group].items()]
    for key, value in layout.items():
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            lines.append(f"  --layout-{kebab(key)}: {css_number(value)}px;")
    lines += [f"  --timing-{kebab(key)}: {value};" for key, value in tokens["timing"].items()]
    lines += ["}", ""]
    lines += ["/* Icon files, relative to design/. */"]
    lines += [f"/* {name}: {tokens['icons'][name]} */" for name in icons]
    return "\n".join(lines) + "\n"


def generate() -> dict[pathlib.Path, str]:
    """Checks tokens.json and returns every output file with its content."""
    try:
        tokens = json.loads(SOURCE.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise TokenError(f"cannot read {SOURCE.relative_to(ROOT)}: {error}") from error
    require(tokens.get("version") == 1, "version: 1 is the only supported version")
    colours = check_themes(tokens)
    failures = check_contrast(tokens, colours)
    if failures:
        raise TokenError("contrast rules not met:\n  " + "\n  ".join(failures))
    check_motion(tokens["motion"])
    check_layout(tokens)
    check_type(tokens)
    icons = check_icons(tokens)
    return {OUTPUT: render(tokens, colours, icons), OUTPUT_CSS: render_css(tokens, colours, icons)}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail when the committed header is out of date")
    args = parser.parse_args(argv)
    try:
        outputs = generate()
    except (KeyError, TypeError) as error:
        print(f"generate_tokens: tokens.json is missing or has a wrong value: {error}", file=sys.stderr)
        return 2
    except TokenError as error:
        print(f"generate_tokens: {error}", file=sys.stderr)
        return 2
    status = 0
    for path, content in outputs.items():
        relative = path.relative_to(ROOT)
        if args.check:
            current = path.read_text(encoding="utf-8") if path.exists() else ""
            if current != content:
                print(f"generate_tokens: {relative} is out of date; run python3 tools/design/generate_tokens.py")
                status = 1
            else:
                print(f"generate_tokens: {relative} is up to date")
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8", newline="\n")
        print(f"generate_tokens: wrote {relative}")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
