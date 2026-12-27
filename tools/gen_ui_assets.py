#!/usr/bin/env python3
"""Generate ui/Hangul.h (12x12 1-bit Hangul/symbol subset) and ui/Sprites.h (32x32 Bunny #1).

Run from the repository root:
    python3 tools/gen_ui_assets.py

Font attribution: Hangul glyphs are rasterized from Noto Sans CJK KR Regular
(SIL Open Font License 1.1). UI symbols are hand-crafted 12x12 pixel glyphs.
"""

from pathlib import Path
import re
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
STRINGS_H = ROOT / "ui" / "Strings.h"
HANGUL_H = ROOT / "ui" / "Hangul.h"
SPRITES_H = ROOT / "ui" / "Sprites.h"

FONT_PATH = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"
KR_INDEX = 1

# Hand-crafted 12x12 UI symbols (bit 11 = left edge, bit 0 = right edge)
MANUAL_SYMBOLS = {
    0x00B7: [  # · middle dot
        0x000, 0x000, 0x000, 0x000, 0x000, 0x060,
        0x060, 0x000, 0x000, 0x000, 0x000, 0x000,
    ],
    0x00B1: [  # ± plus-minus
        0x000, 0x040, 0x040, 0x1F0, 0x040, 0x040,
        0x000, 0x000, 0x1F0, 0x000, 0x000, 0x000,
    ],
    0x25B6: [  # ▶ right triangle
        0x000, 0x000, 0x100, 0x180, 0x1C0, 0x1E0,
        0x1C0, 0x180, 0x100, 0x000, 0x000, 0x000,
    ],
    0x25BE: [  # ▾ small down triangle
        0x000, 0x000, 0x000, 0x000, 0x3F8, 0x1F0,
        0x0E0, 0x040, 0x000, 0x000, 0x000, 0x000,
    ],
    0x25C0: [  # ◀ left triangle
        0x000, 0x000, 0x010, 0x030, 0x070, 0x0F0,
        0x070, 0x030, 0x010, 0x000, 0x000, 0x000,
    ],
    0x2715: [  # ✕ close X
        0x000, 0x000, 0x208, 0x110, 0x0A0, 0x040,
        0x0A0, 0x110, 0x208, 0x000, 0x000, 0x000,
    ],
}

# Verified 32x32 Concept 1: Vernier Mascot Bunny (idle & beat-1 ear lift)
# Sprite palette indices (0 = transparent, avoids colliding with pixel::Void = 0):
#   1 = Void (eyes/nose), 2 = Bright (body), 3 = Text (soft lower rim),
#   4 = Rush (left ear slot), 5 = Pocket (right ear slot)
BUNNY_MAP = {".": 0, "K": 1, "W": 2, "H": 2, "I": 3, "C": 4, "M": 5}

BUNNY_IDLE = [
    "................................",
    "................................",
    ".........WWW........WWW.........",
    "........WWWWW......WWWWW........",
    "........WWCCW......WMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    ".........WCCWW....WWMMW.........",
    ".........WCCWW....WWMMW.........",
    ".........WCCWW....WWMMW.........",
    "..........WWWW....WWWW..........",
    "........WWWWWWWWWWWWWWWW........",
    ".......WWWWWWWWWWWWWWWWWW.......",
    "......WWWWWWWWWWWWWWWWWWWW......",
    ".....WWWWWWWWWWWWWWWWWWWWWW.....",
    ".....WWWWWWWWWWWWWWWWWWWWWW.....",
    "....WWWWWKKKWWWWWWWWKKKWWWWW....",
    "....WWWWKHKKKWWWWWWKHKKKWWWW....",
    "....WWWWKKKKKWWWWWWKKKKKWWWW....",
    "....WWWWKKKKKWWWWWWKKKKKWWWW....",
    ".....WWWWKKKWWWWWWWWKKKWWWW.....",
    ".....WWWWWWWWWWKKWWWWWWWWWW.....",
    "......WWWWWWWWWWWWWWWWWWWW......",
    ".......IWWWWWWWWWWWWWWWWI.......",
    "........IIWWWWWWWWWWWWII........",
    "..........IIIIIIIIIIII..........",
    "................................",
    "................................",
    "................................",
]

BUNNY_BEAT = [
    "................................",
    ".........WWW........WWW.........",
    "........WWWWW......WWHWW........",
    "........WWCCW......WMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    "........WWCCWW....WWMMWW........",
    ".........WCCWW....WWMMW.........",
    ".........WCCWW....WWMMW.........",
    ".........WCCWW....WWMMW.........",
    "..........WWWWW..WWWWW..........",
    "..........WWWW....WWWW..........",
    "........WWWWWWWWWWWWWWWW........",
    ".......WWWWWWWWWWWWWWWWWW.......",
    "......WWWWWWWWWWWWWWWWWWWW......",
    ".....WWWWWWWWWWWWWWWWWWWWWW.....",
    ".....WWWWWWWWWWWWWWWWWWWWWW.....",
    "....WWWWWKKKWWWWWWWWKKKWWWWW....",
    "....WWWWKHKKKWWWWWWKHKKKWWWW....",
    "....WWWWKKKKKWWWWWWKKKKKWWWW....",
    "....WWWWKKKKKWWWWWWKKKKKWWWW....",
    ".....WWWWKKKWWWWWWWWKKKWWWW.....",
    ".....WWWWWWWWWWKKWWWWWWWWWW.....",
    "......WWWWWWWWWWWWWWWWWWWW......",
    ".......IWWWWWWWWWWWWWWWWI.......",
    "........IIWWWWWWWWWWWWII........",
    "..........IIIIIIIIIIII..........",
    "................................",
    "................................",
    "................................",
]


def extract_non_ascii(path: Path):
    text = path.read_text(encoding="utf-8")
    cps = set()
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', text):
        s = m.group(1)
        for ch in s:
            if ord(ch) >= 0x80:
                cps.add(ord(ch))
    return sorted(cps)


def rasterize_glyph(font: ImageFont.FreeTypeFont, ch: str):
    if ord(ch) in MANUAL_SYMBOLS:
        return MANUAL_SYMBOLS[ord(ch)]
    # Render into oversized canvas using ink bbox, then fit crisply into 11x11 inside 12x12
    img = Image.new("L", (24, 24), 0)
    draw = ImageDraw.Draw(img)
    draw.text((6, 4), ch, fill=255, font=font)
    bbox = img.getbbox()
    if bbox is None:
        return [0] * 12
    x0, y0, x1, y1 = bbox
    crop = img.crop((x0, y0, x1, y1))
    cw, ch_px = crop.size
    # Keep Hangul crisp and uniform inside 11x11 centered in 12x12 (1px right margin)
    target_w = min(11, cw)
    target_h = min(11, ch_px)
    if cw > 11 or ch_px > 11:
        crop = crop.resize((target_w, target_h), Image.Resampling.BILINEAR)
    canvas = Image.new("L", (12, 12), 0)
    ox = max(0, (11 - crop.size[0]) // 2)
    oy = max(0, (12 - crop.size[1]) // 2)
    canvas.paste(crop, (ox, oy))
    rows = []
    for y in range(12):
        bits = 0
        for x in range(12):
            if canvas.getpixel((x, y)) >= 92:
                bits |= 1 << (11 - x)
        rows.append(bits)
    return rows


def write_hangul_h(cps):
    font = ImageFont.truetype(FONT_PATH, 11, index=KR_INDEX)
    lines = [
        "#pragma once",
        "",
        "#include <algorithm>",
        "#include <array>",
        "#include <cstdint>",
        "",
        "// Auto-generated by tools/gen_ui_assets.py from ui/Strings.h.",
        "// Hangul glyphs derived from Noto Sans CJK KR Regular (SIL Open Font License 1.1).",
        "// Each row stores 12 pixels in bits 11 (left) .. 0 (right).",
        "namespace pixel {",
        "struct Glyph12 {",
        "  char32_t code;",
        "  std::uint16_t rows[12];",
        "};",
        "",
        f"inline constexpr std::array<Glyph12, {len(cps)}> hangulGlyphs{{{{",
    ]
    for cp in cps:
        ch = chr(cp)
        rows = rasterize_glyph(font, ch)
        row_str = ",".join(f"0x{r:03x}" for r in rows)
        lines.append(f"  {{0x{cp:04X},{{{row_str}}}}}, // {ch}")
    lines += [
        "}};",
        "",
        "inline const Glyph12* findGlyph12(char32_t cp) {",
        "  const auto it = std::lower_bound(hangulGlyphs.begin(), hangulGlyphs.end(), cp,",
        "    [](const Glyph12& g, char32_t code) { return g.code < code; });",
        "  return (it != hangulGlyphs.end() && it->code == cp) ? &(*it) : nullptr;",
        "}",
        "} // namespace pixel",
        "",
    ]
    HANGUL_H.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {HANGUL_H} with {len(cps)} glyphs ({len(cps) * 28} bytes data)")


def pack_sprite(rows):
    assert len(rows) == 32
    out = []
    for y, row in enumerate(rows):
        assert len(row) == 32, f"row {y}: len {len(row)}"
        for x in range(0, 32, 2):
            hi = BUNNY_MAP[row[x]]
            lo = BUNNY_MAP[row[x + 1]]
            out.append((hi << 4) | lo)
    assert len(out) == 512
    return out


def format_bytes(data):
    lines = []
    for i in range(0, len(data), 16):
        chunk = ",".join(f"0x{b:02x}" for b in data[i : i + 16])
        lines.append(f"  {chunk},")
    return "\n".join(lines)


def write_sprites_h():
    idle = pack_sprite(BUNNY_IDLE)
    beat = pack_sprite(BUNNY_BEAT)
    lines = [
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        "// Auto-generated by tools/gen_ui_assets.py.",
        "// Concept 1: Vernier Mascot Bunny (32x32, 4-bit packed: 2 px/byte, 512 B/frame).",
        "// Index 0 is transparent; 1..5 map through bunnyLut to pixel::Color.",
        "namespace pixel {",
        "inline constexpr int bunnySize = 32;",
        "inline constexpr std::array<std::uint8_t, 512> bunnyIdle{{",
        format_bytes(idle),
        "}};",
        "",
        "inline constexpr std::array<std::uint8_t, 512> bunnyBeat{{",
        format_bytes(beat),
        "}};",
        "} // namespace pixel",
        "",
    ]
    SPRITES_H.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {SPRITES_H} (2 x 512 bytes)")


def main():
    cps = sorted(set(extract_non_ascii(STRINGS_H)) | set(MANUAL_SYMBOLS.keys()))
    write_hangul_h(cps)
    write_sprites_h()


if __name__ == "__main__":
    main()
