import fontforge
import os
import subprocess

OUT = "assets/fonts/JesterStitchSymbols.ttf"

SOURCE_FONT_NAMES = [
    "Noto Sans Symbols 2",
    "Noto Sans Symbols",
    "DejaVu Sans",
    "Noto Serif",
]

# Clean, standard symbol glyphs. These are open-source font glyphs copied into
# our private-use symbol slots U+E000, U+E001, etc.
SYMBOL_CODEPOINTS = [
    # Curated mixed order so early palette colors are visually varied.
    0x2605, # black star
    0x25CF, # black circle
    0x271A, # heavy Greek cross
    0x25C6, # black diamond
    0x25A0, # black square
    0x2663, # club
    0x2716, # heavy multiplication x
    0x25B2, # black up triangle
    0x25CE, # bullseye
    0x2665, # heart
    0x25D0, # circle left half black
    0x25A3, # white square containing black small square
    0x2726, # black four pointed star
    0x25C9, # fisheye
    0x2660, # spade
    0x25E2, # black lower right triangle

    0x25CB, # white circle
    0x25C7, # white diamond
    0x2606, # white star
    0x0023, # hash
    0x25D1, # circle right half black
    0x2736, # six pointed black star
    0x25A1, # white square
    0x2715, # multiplication x
    0x2666, # diamond suit
    0x25E5, # black upper right triangle
    0x2739, # twelve pointed black star
    0x003F, # question
    0x25D2, # circle lower half black
    0x25B6, # black right triangle
    0x002B, # plus
    0x2661, # white heart

    0x25B3, # white up triangle
    0x25BD, # white down triangle
    0x2727, # white four pointed star
    0x25CD, # circle with vertical fill
    0x2667, # white club
    0x273A, # sixteen pointed asterisk
    0x25A7, # square diagonal fill
    0x2192, # right arrow
    0x25D3, # circle upper half black
    0x0025, # percent
    0x25C8, # diamond inside diamond
    0x2191, # up arrow
    0x2662, # white diamond suit
    0x25C0, # black left triangle
    0x273D, # heavy asterisk
    0x0021, # exclamation

    0x25BC, # black down triangle
    0x25CC, # dotted circle
    0x25A8, # opposite diagonal fill
    0x272A, # circled white star
    0x2190, # left arrow
    0x25E3, # black lower left triangle
    0x002F, # slash
    0x273E, # florette
    0x2193, # down arrow
    0x0040, # at
    0x25E4, # black upper left triangle
    0x005C, # backslash
    0x2729, # outlined star
    0x003D, # equals
    0x002D, # minus
    0x25EF, # large circle
]
def font_path(name):
    try:
        path = subprocess.check_output(
            ["fc-match", "-f", "%{file}", name],
            text=True
        ).strip()
        return path if path else None
    except Exception:
        return None

def open_sources():
    opened = []
    for name in SOURCE_FONT_NAMES:
        path = font_path(name)
        if not path or not os.path.exists(path):
            print(f"Skipping missing font: {name}")
            continue
        try:
            opened.append((name, fontforge.open(path)))
            print(f"Using source font: {name} -> {path}")
        except Exception as exc:
            print(f"Could not open {name}: {exc}")
    return opened

def has_glyph(src_font, codepoint):
    try:
        glyph = src_font[codepoint]
        return glyph.isWorthOutputting()
    except Exception:
        return False

def draw_fallback_box(g):
    pen = g.glyphPen()
    pen.moveTo((220, 180))
    pen.lineTo((780, 180))
    pen.lineTo((780, 720))
    pen.lineTo((220, 720))
    pen.closePath()

def make_symbol_font():
    sources = open_sources()

    font = fontforge.font()
    font.encoding = "UnicodeFull"
    font.familyname = "JesterStitch Symbols"
    font.fontname = "JesterStitchSymbols"
    font.fullname = "JesterStitch Symbols"
    font.version = "0.4"
    font.em = 1000
    font.ascent = 800
    font.descent = 200

    for index, source_codepoint in enumerate(SYMBOL_CODEPOINTS):
        dest_codepoint = 0xE000 + index
        dest_name = f"symbol_{index:03d}"

        font.createChar(dest_codepoint, dest_name)

        copied = False
        copied_from = None

        for source_name, source_font in sources:
            if not has_glyph(source_font, source_codepoint):
                continue

            source_font.selection.none()
            source_font.selection.select(source_codepoint)
            source_font.copy()

            font.selection.none()
            font.selection.select(dest_codepoint)
            font.paste()

            copied = True
            copied_from = source_name
            break

        glyph = font[dest_codepoint]
        glyph.glyphname = dest_name
        glyph.width = 1000

        if not copied:
            draw_fallback_box(glyph)
            copied_from = "fallback box"

        try:
            glyph.correctDirection()
            glyph.removeOverlap()
            glyph.simplify()
        except Exception:
            pass

        print(f"{dest_name}: U+{dest_codepoint:04X} from U+{source_codepoint:04X} via {copied_from}")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    font.generate(OUT)
    print(f"Generated {OUT}")

make_symbol_font()
