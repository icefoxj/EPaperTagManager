"""Draws Assets/TagStudio.ico: an e-paper tag (paper screen, black and red ink) on a graphite tile with 45-degree cuts.

    <python with Pillow> src/TagStudio/Assets/make_icon.py
"""
import pathlib
from PIL import Image, ImageDraw

GRAPHITE, LINE, YELLOW, PAPER, INK, RED, BEZEL = (
    (21, 23, 26, 255), (58, 64, 72, 255), (255, 204, 0, 255), (244, 241, 232, 255), (22, 24, 27, 255),
    (200, 16, 46, 255), (167, 171, 177, 255))


def draw(size: int) -> Image.Image:
    s = size * 4                          # supersample
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = s * 0.18
    d.polygon([(c, 0), (s, 0), (s, s - c), (s - c, s), (0, s), (0, c)], fill=GRAPHITE, outline=LINE)
    # the tag: a grey bezel (printed parts are grey, never white) with the paper screen inside
    x0, y0, x1, y1 = s * 0.10, s * 0.27, s * 0.90, s * 0.77
    k = s * 0.05
    d.polygon([(x0 + k, y0), (x1, y0), (x1, y1 - k), (x1 - k, y1), (x0, y1), (x0, y0 + k)], fill=BEZEL)
    sx0, sy0, sx1, sy1 = x0 + s * 0.05, y0 + s * 0.05, x1 - s * 0.05, y1 - s * 0.05
    d.rectangle([sx0, sy0, sx1, sy1], fill=PAPER)
    # a black title band and a red price block, as on a shelf tag
    d.rectangle([sx0, sy0, sx1, sy0 + (sy1 - sy0) * 0.30], fill=INK)
    d.rectangle([sx0 + (sx1 - sx0) * 0.55, sy0 + (sy1 - sy0) * 0.45, sx1 - s * 0.03, sy1 - s * 0.03], fill=RED)
    for i in range(3):
        y = sy0 + (sy1 - sy0) * (0.46 + i * 0.16)
        d.rectangle([sx0 + s * 0.03, y, sx0 + (sx1 - sx0) * (0.45 - i * 0.08), y + s * 0.035], fill=INK)
    # the yellow livery band under the tag, with a 45-degree end
    d.polygon([(s * 0.10, s * 0.84), (s * 0.70, s * 0.84), (s * 0.64, s * 0.90), (s * 0.10, s * 0.90)], fill=YELLOW)
    return img.resize((size, size), Image.LANCZOS)


def main():
    out = pathlib.Path(__file__).with_name("TagStudio.ico")
    big = draw(256)
    big.save(out, sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    big.save(out.with_suffix(".png"))
    print("wrote", out)


if __name__ == "__main__":
    main()
