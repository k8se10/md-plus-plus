"""Makes src/ui/app.ico, src/ui/document.ico and assets/icon.png from
assets/icon-source.png. Needs Pillow. Run it after the artwork changes; the
numbers are places in that picture."""
import pathlib

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

ROOT = pathlib.Path(__file__).resolve().parents[1]
ART = Image.open(ROOT / "assets" / "icon-source.png").convert("RGB")
SIZE = 1024


def shape(size, draw):
    """A smooth mask: drawn at four times the size."""
    mask = Image.new("L", (size[0] * 4, size[1] * 4), 0)
    draw(ImageDraw.Draw(mask), 4)
    return mask.resize(size, Image.LANCZOS)


def app():
    box = (27, 26, 1223, 1228)
    mask = shape(ART.size, lambda d, s: d.rounded_rectangle([v * s for v in box], 268 * s, fill=255))
    picture = ART.copy()
    picture.putalpha(mask)
    return picture.crop(box).resize((SIZE, SIZE), Image.LANCZOS)


def small():
    """The letters alone, for sizes where the rest would be mush."""
    picture = ART.crop((150, 60, 700, 200)).resize((SIZE, SIZE), Image.LANCZOS).filter(ImageFilter.GaussianBlur(80)).convert("RGBA")

    def letters(box, dark, width, place):
        cut = ART.crop(box)
        alpha = cut.convert("L").point(lambda v: max(0, min(255, (v - dark) * 4)))
        cut.putalpha(alpha)
        picture.alpha_composite(cut.resize((width, width * cut.height // cut.width), Image.LANCZOS), place)

    letters((184, 846, 744, 1092), 120, 930, (47, 120))
    letters((750, 880, 1086, 1054), 95, 720, (160, 580))
    picture.putalpha(shape((SIZE, SIZE), lambda d, s: d.rounded_rectangle([0, 0, SIZE * s - 1, SIZE * s - 1], 225 * s, fill=255)))
    return picture


def document():
    left, top, right, bottom = 524, 161, 1097, 835

    def page(d, s):
        d.rounded_rectangle([left * s, top * s, right * s, bottom * s], 48 * s, fill=255)
        d.polygon([(v[0] * s, v[1] * s) for v in ((902, 155), (930, 180), (1078, 338), (1105, 372), (1105, 155))], fill=0)

    picture = ImageEnhance.Contrast(ART).enhance(1.15)
    picture.putalpha(shape(ART.size, page))
    picture = picture.crop((left, top, right, bottom))
    square = Image.new("RGBA", (bottom - top, bottom - top))
    square.paste(picture, ((bottom - top - (right - left)) // 2, 0))
    return square.resize((SIZE, SIZE), Image.LANCZOS)


def save(path, large, tiny, tiny_up_to):
    pictures = []
    for size in (16, 20, 24, 32, 40, 48, 64, 128, 256):
        picture = (tiny if size <= tiny_up_to else large).resize((size, size), Image.LANCZOS)
        pictures.append(picture.filter(ImageFilter.UnsharpMask(1, 60, 0)) if size <= 48 else picture)
    pictures[-1].save(path, format="ICO", append_images=pictures[:-1], sizes=[p.size for p in pictures])


save(ROOT / "src" / "ui" / "app.ico", app(), small(), 32)
save(ROOT / "src" / "ui" / "document.ico", document(), document(), 0)
app().resize((512, 512), Image.LANCZOS).save(ROOT / "assets" / "icon.png", optimize=True)
