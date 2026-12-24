"""Generate crisp WiX installer BMPs (dialog.bmp 493x312 and banner.bmp 493x58) for LumaGrade."""

from __future__ import annotations

from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
OUT = Path(__file__).resolve().parent
LOGO_PATH = ROOT / "assets" / "lumagrade_logo.png"


def make_dialog_bmp() -> None:
    w, h = 493, 312
    img = Image.new("RGB", (w, h), (255, 255, 255))
    draw = ImageDraw.Draw(img)

    # Clean neutral dark left sidebar (164px wide - exact WiX standard)
    sidebar_w = 164
    for y in range(h):
        t = y / (h - 1)
        r = int(20 + (12 - 20) * t)
        g = int(21 + (13 - 21) * t)
        b = int(24 + (16 - 24) * t)
        draw.line([(0, y), (sidebar_w, y)], fill=(r, g, b))

    # Crisp hairline divider on sidebar edge
    draw.line([(sidebar_w, 0), (sidebar_w, h)], fill=(45, 46, 52), width=1)

    # Paste centered LumaGrade logo in sidebar
    if LOGO_PATH.exists():
        logo = Image.open(LOGO_PATH).convert("RGBA").resize((76, 76), Image.Resampling.LANCZOS)
        # Subtle rounded frame behind logo
        lx = (sidebar_w - 76) // 2
        ly = 86
        img.paste(logo, (lx, ly), logo)

    # Subtle minimal geometric bars below logo representing balanced luminance
    bar_y = 192
    for i, bw in enumerate((76, 56, 38)):
        bx = (sidebar_w - bw) // 2
        shade = 235 - i * 65
        draw.rounded_rectangle([bx, bar_y + i * 11, bx + bw, bar_y + i * 11 + 4], radius=2, fill=(shade, shade, shade))

    img.save(OUT / "dialog.bmp", format="BMP")


def make_banner_bmp() -> None:
    w, h = 493, 58
    img = Image.new("RGB", (w, h), (255, 255, 255))
    draw = ImageDraw.Draw(img)

    # Crisp subtle bottom divider
    draw.line([(0, h - 1), (w, h - 1)], fill=(224, 226, 232), width=1)

    # Small crisp LumaGrade logo on right side of banner
    if LOGO_PATH.exists():
        logo = Image.open(LOGO_PATH).convert("RGBA").resize((40, 40), Image.Resampling.LANCZOS)
        img.paste(logo, (w - 52, (h - 40) // 2), logo)

    img.save(OUT / "banner.bmp", format="BMP")


if __name__ == "__main__":
    make_dialog_bmp()
    make_banner_bmp()
    print("Generated dialog.bmp and banner.bmp")
