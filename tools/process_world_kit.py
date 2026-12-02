#!/usr/bin/env python3
"""Build Pleb-Bound's world kit from the original PNG masters with Pillow."""

import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter, ImageOps, ImageStat


ROOT = Path(__file__).resolve().parents[1] / "assets" / "graphics"
SOURCE = ROOT / "source" / "world-kit"
OUTPUT = ROOT / "atlases"

GROUNDS = (
    "lawn", "pavement", "linoleum", "terrazzo", "office", "library",
    "greenhouse", "moon", "fairground", "paper", "planks", "tile",
)
WALLS = ("hedge", "fence", "shop", "mall", "office", "library", "glass", "moon", "logs", "crates")

# Crop ground patterns to whole periods and trim the hedge's dark side borders.
TEXTURE_CROPS = {
    "ground-greenhouse.png": (104, 104, 1149, 1149),
    "ground-linoleum.png": (78, 78, 1018, 1018),
    "ground-planks.png": (0, 42, 1254, 1213),
    "ground-tile.png": (52, 52, 1201, 1201),
    "wall-hedge.png": (18, 0, 2150, 724),
}
WALLS_WITH_LIGHTING_GRADIENT = {"wall-hedge.png", "wall-logs.png", "wall-mall.png"}

# Prop dividers pass through the transparent gutters in the generated sheet.
PROP_ROWS = (110, 285, 510, 740, 957, 1145, 1325)
PROP_COLUMNS = (
    (0, 156, 302, 447, 596, 734, 880, 1031, 1182),
    (0, 158, 302, 466, 587, 732, 885, 1041, 1182),
    (0, 160, 299, 469, 577, 742, 870, 1021, 1182),
    (0, 162, 301, 440, 605, 728, 881, 1030, 1182),
    (0, 145, 305, 446, 587, 740, 879, 1037, 1182),
    (0, 156, 306, 441, 597, 743, 856, 1034, 1182),
)

WIDE_PROPS = {
    (0, 0), (0, 1), (0, 7), (1, 0), (1, 1), (1, 2), (1, 5),
    (2, 0), (2, 1), (2, 2), (3, 0), (3, 2), (3, 5), (3, 7),
    (4, 1), (4, 2), (4, 3), (4, 4), (4, 5), (4, 7), (5, 6),
}


def blend_wrap(image, horizontal, radius):
    """Offset the edge to the center and feather together its opposing strips."""
    if not horizontal:
        image = image.transpose(Image.Transpose.TRANSPOSE)
    width, height = image.size
    middle = width // 2
    shifted = ImageChops.offset(image, middle, 0)
    left = shifted.crop((middle - radius, 0, middle, height))
    right = shifted.crop((middle, 0, middle + radius, height))
    weights = Image.new("L", (radius, 1))
    weights.putdata([round(128 * (1 - i / (radius - 1)) ** 2) for i in range(radius)])
    weights = weights.resize((radius, height), Image.Resampling.NEAREST)
    left_blend = Image.composite(right, ImageOps.mirror(left), weights)
    right_blend = Image.composite(ImageOps.mirror(left), right, weights)
    # Share the same sample on both sides of the join, including after palette reduction.
    join = Image.blend(left.crop((radius - 1, 0, radius, height)),
                       right.crop((0, 0, 1, height)), 0.5)
    left_blend.paste(join, (0, 0))
    right_blend.paste(join, (0, 0))
    shifted.paste(ImageOps.mirror(left_blend), (middle - radius, 0))
    shifted.paste(right_blend, (middle, 0))
    image = ImageChops.offset(shifted, -middle, 0)
    if not horizontal:
        image = image.transpose(Image.Transpose.TRANSPOSE)
    return image


def level_wall_lighting(image):
    """Even out broad horizontal lighting while keeping each course shaded."""
    profile = image.resize((image.width, 1), Image.Resampling.BOX)
    profile = profile.filter(ImageFilter.GaussianBlur(27))
    mean = ImageStat.Stat(profile).mean
    correction = Image.new("RGB", profile.size)
    correction.putdata([
        tuple(round(128 + 0.8 * (average - value)) for average, value in zip(mean, rgb))
        for rgb in profile.getdata()
    ])
    return ImageChops.add(image, correction.resize(image.size, Image.Resampling.NEAREST), offset=-128)


def texture(name, wall):
    with Image.open(SOURCE / name) as master:
        image = master.convert("RGB")
    if name in TEXTURE_CROPS:
        image = image.crop(TEXTURE_CROPS[name])
    art_size = (192, 48 if wall else 192)
    image = image.resize(art_size, Image.Resampling.LANCZOS)
    if name in WALLS_WITH_LIGHTING_GRADIENT:
        image = level_wall_lighting(image)
    radius = 4 if name in TEXTURE_CROPS else 10
    image = blend_wrap(image, horizontal=True, radius=radius)
    if not wall:
        image = blend_wrap(image, horizontal=False, radius=radius)
    if name == "ground-linoleum.png":
        mean = tuple(round(channel) for channel in ImageStat.Stat(image).mean)
        image = Image.blend(image, Image.new("RGB", image.size, mean), 0.24)
    image = image.quantize(colors=128, dither=Image.Dither.NONE).convert("RGB")
    return image.resize((art_size[0] * 2, art_size[1] * 2), Image.Resampling.NEAREST)


def uniform_grid(size, count):
    return [round(i * size / count) for i in range(count + 1)]


def resize_sprite(sprite, size, opaque, label):
    """Downsample to the art grid, clean alpha, then double the logical pixels."""
    sprite = sprite.resize(size, Image.Resampling.LANCZOS)
    alpha = sprite.getchannel("A")
    if opaque:
        alpha = alpha.point(lambda value: 255 if value >= 128 else 0)
    else:
        alpha = alpha.point(lambda value: 0 if value < 18 else value)
    bounds = alpha.getbbox()
    if bounds is None:
        raise ValueError(f"{label}: empty processed sprite")
    sprite = sprite.convert("RGB").quantize(colors=96, dither=Image.Dither.NONE).convert("RGBA")
    sprite.putalpha(alpha)
    sprite = sprite.crop(bounds)
    return sprite.resize((sprite.width * 2, sprite.height * 2), Image.Resampling.NEAREST)


def atlas(name, rows, cell_size):
    with Image.open(SOURCE / name) as master:
        if "A" not in master.getbands():
            raise ValueError(f"{name}: master must have an alpha channel")
        source = master.convert("RGBA")
    columns = 8
    is_prop = name == "props.png"
    ys = PROP_ROWS if is_prop else uniform_grid(source.height, rows)
    width, height = cell_size
    sheet = Image.new("RGBA", (width * columns, height * rows))
    for row in range(rows):
        xs = PROP_COLUMNS[row] if is_prop else uniform_grid(source.width, columns)
        for col in range(columns):
            sprite = source.crop((xs[col], ys[row], xs[col + 1], ys[row + 1]))
            alpha = sprite.getchannel("A")
            bounds = alpha.point(lambda value: 255 if value >= 26 else 0).getbbox()
            if bounds is None:
                raise ValueError(f"{name}: empty source cell {col + 1}, {row + 1}")
            sprite = sprite.crop(bounds)
            max_width = width // 2 - (1 if is_prop else 5)
            max_height = height // 2 - (1 if is_prop else 5)
            scale = min(max_width / sprite.width, max_height / sprite.height)
            if (row, col) not in WIDE_PROPS or not is_prop:
                scale = min(scale, (width / 2) / (xs[col + 1] - xs[col]))
            size = (max(1, round(sprite.width * scale)), max(1, round(sprite.height * scale)))
            sprite = resize_sprite(sprite, size, is_prop, f"{name} cell {col + 1}, {row + 1}")
            x = col * width + (width - sprite.width) // 2
            y_in_cell = height - sprite.height if is_prop else (height - sprite.height) // 2
            sheet.paste(sprite, (x, row * height + y_in_cell))
    return sheet


def verify(path, size, mode, wraps=()):
    with Image.open(path) as image:
        image.load()
        if image.size != size or image.mode != mode or image.format != "PNG":
            raise ValueError(f"{path.name}: expected {size} {mode} PNG")
        width, height = size
        for horizontal in wraps:
            a, b = ((0, 0, 1, height), (width - 1, 0, width, height)) if horizontal else (
                (0, 0, width, 1), (0, height - 1, width, height))
            if ImageChops.difference(image.crop(a), image.crop(b)).getbbox():
                raise ValueError(f"{path.name}: opposite edges do not join")


def verify_atlas(path, columns, rows, cell_size, *, bottom_aligned=False, sprite_size=None):
    width, height = cell_size
    verify(path, (columns * width, rows * height), "RGBA")
    with Image.open(path) as image:
        alpha = image.getchannel("A")
    for row in range(rows):
        for col in range(columns):
            x, y = col * width, row * height
            bounds = alpha.crop((x, y, x + width, y + height)).getbbox()
            if bounds is None:
                raise ValueError(f"{path.name}: empty runtime cell {col + 1}, {row + 1}")
            left, top, right, bottom = bounds
            vertical_ok = bottom == height if bottom_aligned else abs(top + bottom - height) <= 1
            if abs(left + right - width) > 1 or not vertical_ok:
                raise ValueError(f"{path.name}: misaligned runtime cell {col + 1}, {row + 1}")
            if sprite_size is not None:
                (min_width, min_height), (max_width, max_height) = sprite_size
                if not (min_width <= right - left <= max_width and min_height <= bottom - top <= max_height):
                    raise ValueError(f"{path.name}: unexpected sprite size in cell {col + 1}, {row + 1}")


def doors():
    name = "doors.png"
    with Image.open(SOURCE / name) as master:
        if master.mode != "RGBA":
            raise ValueError(f"{name}: master must be RGBA")
        source = master.copy()
    columns, rows, cell = 4, 3, 192
    xs, ys = uniform_grid(source.width, columns), uniform_grid(source.height, rows)
    sheet = Image.new("RGBA", (columns * cell, rows * cell))
    for row in range(rows):
        for col in range(columns):
            label = f"{name} cell {col + 1}, {row + 1}"
            sprite = source.crop((xs[col], ys[row], xs[col + 1], ys[row + 1]))
            alpha = sprite.getchannel("A").point(lambda value: 255 if value >= 128 else 0)
            bounds = alpha.getbbox()
            if bounds is None:
                raise ValueError(f"{label}: empty master cell")
            sprite = sprite.crop(bounds)
            scale = min(90 / sprite.width, 91 / sprite.height)
            # Keep the squat hatch and staircase legible at the game's display size.
            size = (round(sprite.width * scale), max(86, round(sprite.height * scale)))
            sprite = resize_sprite(sprite, size, opaque=True, label=label)
            x = col * cell + (cell - sprite.width) // 2
            y = (row + 1) * cell - sprite.height
            sheet.paste(sprite, (x, y))
    path = OUTPUT / "world-doors.png"
    sheet.save(path, optimize=True)
    verify_atlas(path, columns, rows, (cell, cell), bottom_aligned=True,
                 sprite_size=((150, 170), (180, 190)))
    print("Verified world-doors atlas (12 bottom-aligned entrances).")


def build_materials():
    """Write the four runtime atlases the game loads through its manifest."""
    grounds = Image.new("RGB", (4 * 384, 3 * 384))
    for index, material in enumerate(GROUNDS):
        tile = texture(f"ground-{material}.png", wall=False)
        grounds.paste(tile, ((index % 4) * 384, (index // 4) * 384))
    grounds_path = OUTPUT / "world-grounds.png"
    grounds.save(grounds_path, optimize=True)
    verify(grounds_path, (4 * 384, 3 * 384), "RGB")
    walls = Image.new("RGB", (384, len(WALLS) * 96))
    for index, material in enumerate(WALLS):
        walls.paste(texture(f"wall-{material}.png", wall=True), (0, index * 96))
    walls_path = OUTPUT / "world-walls.png"
    walls.save(walls_path, optimize=True)
    verify(walls_path, (384, len(WALLS) * 96), "RGB")
    for name, rows, cell_size in (("props.png", 6, (96, 144)), ("decals.png", 4, (128, 128))):
        path = OUTPUT / f"world-{name}"
        atlas(name, rows, cell_size).save(path, optimize=True)
        verify_atlas(path, 8, rows, cell_size, bottom_aligned=(name == "props.png"))
    print("Verified world-grounds (12), world-walls (10), world-props and world-decals atlases.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("step", nargs="?", choices=("doors",), help="build only the door atlas")
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    if args.step is None:
        build_materials()
    doors()


if __name__ == "__main__":
    main()
