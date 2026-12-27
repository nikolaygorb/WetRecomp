#!/usr/bin/env python3
"""Draws the button icon sets, and makes the data the mod recognises the Xbox icons with.

  * --playstation-out, --keyboard-out: the icon sets, as PNG files. Everything is drawn by this
    script (and keyboard_icons.py); nothing is read from the game.
  * --out glyphs.inc, --qte-out qte.inc: for each Xbox button icon the mean alpha of its 4x4
    pixel blocks, which all colour styles of a button (tan, black shadow, dim green) share. The
    mod finds the icons at run time by the closest match. These are only numbers, no art.

The second kind needs --dump, an image dump of your own copy: start the game once with
`--wet_button_icons_dump_dir=<folder>`, visit the menus and a quick-time event, close it. The
folder then holds <hash>.bin files: the raw pixels as they sit in guest memory (16-bit byte
swapped DXT5) of 32x32 images (menus, prompts) and 64x64 ones (the big ink-splat buttons).

Needs Pillow (DDS DXT5 decoding) and Liberation Sans Bold for the labels. See README.md.
"""
import argparse
import io
import pathlib
import struct

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

# A bold sans-serif TrueType font for the labels (L1, R2, ...): --font, else the first of these.
FONT_CANDIDATES = [
    "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
    "C:/Windows/Fonts/arialbd.ttf",
    "/Library/Fonts/Arial Bold.ttf",
]
FONT = next((f for f in FONT_CANDIDATES if pathlib.Path(f).exists()), FONT_CANDIDATES[0])
SS = 8  # supersampling of the cut-out shapes

# name, reference key in the dump, what is cut out
# (name, reference image hash in the dump, shape, button): the button says which controller
# button the icon stands for, so the keyboard icons can show the key bound to it.
GLYPHS = [
    ("A", "d47f5350c5e564dc", "cross", "A"),
    # The A button with the letter painted in colour on a plain disc: with a ring border, and
    # with a drop shadow. The old letter is erased to the disc colour.
    ("A_ring", "5051f390a3fc191c", "painted:cross", "A"),
    ("A_shadow", "6ae1619275954e94", "painted:cross", "A"),
    ("B", "4f0881223a20ab4c", "circle", "B"),
    ("X", "95880ed565a4b2ed", "square", "X"),
    ("Y", "644949630663787d", "triangle", "Y"),
    ("LB", "d9de3344a7038e57", "shape:L1", "LB"),
    ("RB", "1fe353e3fc8da209", "shape:R1", "RB"),
    ("LT", "7bbf1d9d06cce9f2", "shape:L2", "LT"),
    ("RT", "268d1d6e9215e7cc", "shape:R2", "RT"),
    ("RT_dark", "c9ff440497baa3bc", "shape:R2", "RT"),
    # Start: a solid right-pointing triangle, as on the PS3 pad.
    ("Start", "8cfa931eaa364872", "start_triangle", "Start"),
    # Back (Select on the PS3): a plain rounded rectangle.
    ("Back", "06683380ec39cfa2", "back_rect", "Back"),
    # D-pad: four separate solid arms, and arrows for the directions.
    ("DPad", "3985be05b9bedd88", "dpad:", "Dpad"),
    ("DPad_up", "31d3440faddc80ef", "dpad:u", "DpadUp"),
    ("DPad_down", "00fa46f98fa9186a", "dpad:d", "DpadDown"),
    ("DPad_left", "39ab9996147e03d4", "dpad:l", "DpadLeft"),
    ("DPad_right", "05cd8267204e59e2", "dpad:r", "DpadRight"),
    ("DPad_right_tan", "82abe3f0a5a6050c", "dpad:r", "DpadRight"),
    ("DPad_leftright", "1dae4a39f9a2cb7c", "dpad:lr", "DpadLeftRight"),
    ("DPad_updown", "2c34909f5441ab4b", "dpad:ud", "DpadUpDown"),
]


def set_font(path: str):
    """Use this font for all labels, here and in keyboard_icons."""
    global FONT
    if not pathlib.Path(path).exists():
        raise SystemExit(f"font not found: {path} (see --font)")
    FONT = path
    try:
        import keyboard_icons
        keyboard_icons.FONT = path
    except ImportError:
        pass


def fnv1a(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def swap16(data: bytes) -> bytes:
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def dds_header(size: int) -> bytes:
    header = bytearray(128)
    header[0:4] = b"DDS "
    struct.pack_into("<7I", header, 4, 124, 0x81007, size, size, size * size, 0, 1)
    struct.pack_into("<2I4s", header, 76, 32, 4, b"DXT5")
    struct.pack_into("<I", header, 108, 0x1000)
    return bytes(header)


def decode(guest: bytes, size: int) -> Image.Image:
    """DXT5 pixels in guest byte order -> RGBA image."""
    return Image.open(io.BytesIO(dds_header(size) + swap16(guest))).convert("RGBA")


def load_reference(dump: pathlib.Path, key: str):
    guest = (dump / f"{key}.bin").read_bytes()
    assert len(guest) == 1024, key
    return decode(guest, 32), swap16(guest)


def face_alpha(kind: str, size=32) -> Image.Image:
    """A face button: a plain disc with the symbol cut out."""
    big = size * SS
    mask = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(mask)
    c, disc = big / 2, 14.4 * SS
    d.ellipse([c - disc, c - disc, c + disc, c + disc], fill=255)
    r, w = 8.0 * SS, round(2.7 * SS)
    if kind == "cross":
        r *= 0.85
        d.line([(c - r, c - r), (c + r, c + r)], fill=0, width=w)
        d.line([(c - r, c + r), (c + r, c - r)], fill=0, width=w)
    elif kind == "circle":
        d.ellipse([c - r, c - r, c + r, c + r], outline=0, width=w)
    elif kind == "square":
        r *= 0.85
        d.rectangle([c - r, c - r, c + r, c + r], outline=0, width=w)
    else:
        assert kind == "triangle", kind
        top, left, right = (c, c - r * 1.02), (c - r * 1.05, c + r * 0.72), (c + r * 1.05, c + r * 0.72)
        d.line([top, right, left, top], fill=0, width=w, joint="curve")
    return mask.resize((size, size), Image.LANCZOS)


def dpad_alpha(directions: str, size=32) -> Image.Image:
    """The D-pad of the PS4/PS3 (four separate solid arms with a diagonal gap) with solid arrows outside it for the directions, as on the Xbox icons.
    With no direction the pad fills the icon."""
    big = size * SS
    scale = 1.0 if not directions else (0.70 if len(directions) == 2 else 0.82)
    shift = {"u": (0, 1), "d": (0, -1), "l": (1, 0), "r": (-1, 0)}  # away from the arrow
    dx = sum(shift[k][0] for k in directions) * 2.6
    dy = sum(shift[k][1] for k in directions) * 2.6

    def pts(points, k=scale):
        return [(16 * SS + (x - 16) * k * SS, 16 * SS + (y - 16) * k * SS) for x, y in points]

    arm = Image.new("L", (big, big), 0)  # the up arm
    d = ImageDraw.Draw(arm)
    top_left, bottom_right = pts([(11.2, 1.0), (20.8, 9.6)])
    d.rounded_rectangle([*top_left, *bottom_right], radius=1.8 * scale * SS, fill=255)
    d.polygon(pts([(11.2, 7.0), (20.8, 7.0), (20.8, 9.4), (16, 14.0), (11.2, 9.4)]), fill=255)
    pad = Image.new("L", (big, big), 0)
    for angle in (0, 90, 180, 270):
        pad = ImageChops.lighter(pad, arm.rotate(angle, resample=Image.BICUBIC))
    pad = ImageChops.offset(pad, round(dx * SS), round(dy * SS))

    # Solid arrows pointing away from the pad, at the edge of the icon.
    arrows = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(arrows)
    far, near, half = 0.8, 4.6, 3.1
    shapes = {"u": [(16 - half, near), (16 + half, near), (16, far)],
              "d": [(16 - half, 32 - near), (16 + half, 32 - near), (16, 32 - far)],
              "l": [(near, 16 - half), (near, 16 + half), (far, 16)],
              "r": [(32 - near, 16 - half), (32 - near, 16 + half), (32 - far, 16)]}
    for k in directions:
        d.polygon([(x * SS, y * SS) for x, y in shapes[k]], fill=255)
    return ImageChops.lighter(pad, arrows).resize((size, size), Image.LANCZOS)


def rounded_box(box, radii, size=32) -> Image.Image:
    """A rectangle (x0, y0, x1, y1 in icon pixels) with a radius for each corner (top left, top
    right, bottom right, bottom left), as an 'L' mask on the supersampled canvas."""
    big = size * SS
    x0, y0, x1, y1 = [v * SS for v in box]
    m = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(m)
    d.rectangle([x0, y0, x1, y1], fill=255)
    spots = (((x0, y0), (180, 270), 1, 1), ((x1, y0), (270, 360), -1, 1),
             ((x1, y1), (0, 90), -1, -1), ((x0, y1), (90, 180), 1, -1))
    for (corner, (start, end), sx, sy), r in zip(spots, radii):
        r *= SS
        if r <= 0:
            continue
        cx, cy = corner
        # clear the corner square, then put the quarter disc back
        d.rectangle([min(cx, cx + sx * r), min(cy, cy + sy * r), max(cx, cx + sx * r), max(cy, cy + sy * r)], fill=0)
        ox, oy = cx + sx * r, cy + sy * r
        d.pieslice([ox - r, oy - r, ox + r, oy + r], start, end, fill=255)
    return m


def label_cut(text: str, cx: float, cy: float, height: float, max_w: float, size=32) -> Image.Image:
    """The label as an 'L' mask on the supersampled canvas: cap height `height` pixels, shrunk
    to fit max_w, centred on (cx, cy)."""
    big = size * SS
    m = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(m)
    px = int(height * SS * 1.45)
    while px > 6:
        font = ImageFont.truetype(FONT, px)
        box = d.textbbox((0, 0), text, font=font)
        if box[3] - box[1] <= height * SS and box[2] - box[0] <= max_w * SS:
            break
        px -= 1
    d.text((cx * SS - (box[0] + box[2]) / 2, cy * SS - (box[1] + box[3]) / 2), text, fill=255, font=font)
    return m


def shape_alpha(name: str, size=32) -> Image.Image:
    """The shoulder buttons (L1 R1) and triggers (L2 R2) in the shape of the PlayStation ones,
    with the label cut out: a flat-bottomed dome for the shoulders, a rectangle with one large
    rounded bottom corner for the triggers. The left ones are the mirror of the right ones."""
    left = name.startswith("L")
    x0, x1 = 2.0, 30.0
    if name.endswith("1"):
        y0, y1 = 7.0, 25.5
        radii = (10.0, 9.0, 1.5, 1.5)
        label_y = 17.0
    else:
        y0, y1 = 5.0, 26.0
        radii = (1.8, 1.8, 2.0, 10.0)
        label_y = (y0 + y1) / 2
    if left:  # mirror: swap the left and right corners
        radii = (radii[1], radii[0], radii[3], radii[2])
    body = rounded_box((x0, y0, x1, y1), radii, size)
    cut = label_cut(name, 16.0, label_y, 8.5, 20.0, size)
    return ImageChops.multiply(body, ImageChops.invert(cut)).resize((size, size), Image.LANCZOS)


def back_alpha(size=32) -> Image.Image:
    """Back (Select on the PS3): a plain rounded rectangle."""
    return rounded_box((4.5, 10.5, 27.5, 21.5), (2.5, 2.5, 2.5, 2.5), size).resize((size, size), Image.LANCZOS)


def triangle_mask(size=32) -> Image.Image:
    """A solid right-pointing triangle with softly rounded corners: the Start button."""
    mask = Image.new("L", (size * SS, size * SS), 0)
    d = ImageDraw.Draw(mask)
    unit = size * SS / 32
    pts = [(4.5 * unit, 8 * unit), (4.5 * unit, 24 * unit), (28 * unit, 16 * unit)]
    d.polygon(pts, fill=255)
    d.line(pts + [pts[0]], fill=255, width=int(1.6 * unit), joint="curve")
    return mask.resize((size, size), Image.LANCZOS)


def encode_alpha_blocks(alpha: Image.Image) -> bytes:
    """DXT5 alpha halves (8 bytes per 4x4 block, row-major) in DDS byte order."""
    w, h = alpha.size
    px = alpha.load()
    out = bytearray()
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            values = [px[bx + i, by + j] for j in range(4) for i in range(4)]
            a0, a1 = max(values), min(values)
            if a0 == a1:
                out += bytes([a0, a1]) + bytes(6)
                continue
            palette = [a0, a1] + [((7 - k) * a0 + k * a1) // 7 for k in range(1, 7)]
            bits = 0
            for n, v in enumerate(values):
                best = min(range(8), key=lambda k: abs(palette[k] - v))
                bits |= best << (3 * n)
            out += bytes([a0, a1]) + bits.to_bytes(6, "little")
    assert len(out) == 8 * (w // 4) * (h // 4)
    return bytes(out)


def alpha_halves(blocks: bytes) -> bytes:
    return b"".join(blocks[i:i + 8] for i in range(0, len(blocks), 16))


def block_area(b: int):
    bx, by = (b % 8) * 4, (b // 8) * 4
    return (bx, by, bx + 4, by + 4)


def painted_letter(image: Image.Image) -> Image.Image:
    """Mask of the letter painted on a plain disc: the interior pixels clearly darker than the
    disc, grown by a pixel (the edges are soft)."""
    alpha = image.getchannel("A")
    luma = image.convert("L")
    opaque = [(x, y) for y in range(32) for x in range(32) if alpha.getpixel((x, y)) > 200]
    median = sorted(luma.getpixel(p) for p in opaque)[len(opaque) // 2]
    # The disc itself (not a darker drop shadow or ring): its bounding box gives the centre.
    disc = [p for p in opaque if luma.getpixel(p) > median - 25]
    xs, ys = [p[0] for p in disc], [p[1] for p in disc]
    cx, cy, radius = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, (max(xs) - min(xs)) / 2
    inside = [p for p in opaque if (p[0] - cx) ** 2 + (p[1] - cy) ** 2 <= (radius * 0.72) ** 2]
    levels = sorted(luma.getpixel(p) for p in inside)
    median = levels[len(levels) // 2]
    mask = Image.new("L", (32, 32), 0)
    for p in inside:
        if luma.getpixel(p) < median - 16:
            mask.putpixel(p, 255)
    return mask.filter(ImageFilter.MaxFilter(3))


def drawn_alpha(kind: str) -> Image.Image:
    """The PlayStation shape for a GLYPHS kind. Drawn from scratch, nothing comes from the game."""
    if kind.startswith("dpad:"):
        return dpad_alpha(kind[5:])
    if kind.startswith("shape:"):
        return shape_alpha(kind[6:])
    if kind == "back_rect":
        return back_alpha()
    if kind == "start_triangle":
        return triangle_mask().convert("L")
    return face_alpha(kind.removeprefix("painted:"))


def build(dump: pathlib.Path):
    entries = []
    for name, key, kind, button in GLYPHS:
        image, blocks = load_reference(dump, key)
        guest = swap16(blocks)
        grid = block_mean_alpha(guest)
        letter = painted_letter(image) if kind.startswith("painted:") else None
        alpha = drawn_alpha(kind)
        new_alpha = swap16(encode_alpha_blocks(alpha))
        # The style's colour comes from the original's most opaque blocks: the solid ones, or
        # for thin line art (the D-pad ring) the best few.
        old = image.getchannel("A")
        means = {}
        for b in range(64):
            bx, by = (b % 8) * 4, (b // 8) * 4
            means[b] = sum(old.crop((bx, by, bx + 4, by + 4)).getdata()) // 16
        solid = fix = 0
        chosen = [b for b in means if means[b] >= 190]
        if letter is not None:  # the disc colour: opaque blocks near the middle, without the letter
            chosen = [b for b in means if means[b] >= 250 and not letter.crop(block_area(b)).getbbox()
                      and abs((b % 8) * 4 + 2 - 16) <= 8 and abs((b // 8) * 4 + 2 - 16) <= 8]
        if len(chosen) < 6 and letter is None:
            chosen = [b for b in sorted(means, key=means.get, reverse=True)[:8] if means[b] >= 50]
        for b in chosen:
            solid |= 1 << b
        for b in range(64):
            bx, by = (b % 8) * 4, (b // 8) * 4
            area = (bx, by, bx + 4, by + 4)
            # Pixels that were transparent (the old letter) and now show the icon
            # hold junk colour: such blocks get a flat colour.
            gained = ImageChops.subtract(alpha.crop(area), old.crop(area)).getextrema()[1]
            if gained > 32 or (letter is not None and letter.crop(area).getbbox()):
                fix |= 1 << b
        entries.append((name, key, grid, new_alpha, alpha, solid, fix))
    return entries


def block_mean_luma(dump: pathlib.Path, key: str):
    """Mean brightness, weighted by alpha, of each block (MatchLuma in the mod)."""
    image, _ = load_reference(dump, key)
    return [sum((3 * r + 6 * g + b) // 10 * a // 255 for r, g, b, a in image.crop(block_area(n)).getdata()) // 16
            for n in range(64)]


def write_inc(entries, dump: pathlib.Path, path: pathlib.Path):
    """glyphs.inc: how the mod recognises each Xbox icon (the mean alpha of its blocks), which
    controller button it is, and which blocks give the colour style. No art."""
    lines = ["// Generated by tools/button_icons/generate.py. Do not edit.", ""]
    buttons = {g[0]: g[3] for g in GLYPHS}
    kinds = {name: kind for name, _, kind, _ in GLYPHS}
    for name, key, grid, new_alpha, _, solid, fix in entries:
        lines.append(f"// {name} (reference {key})")
        extra = ""
        if kinds[name].startswith("painted:"):  # the letter is in the colour, not in the alpha
            extra = ", true, {" + ", ".join(str(v) for v in block_mean_luma(dump, key)) + "}"
        lines.append("{{" + ", ".join(str(v) for v in grid) + f"}}, Button::k{buttons[name]}, 0x{solid:016X}ull{extra}}},")
    path.write_text("\n".join(lines) + "\n")


XBOX_QTE_COLORS = {"A": "#B4D277", "B": "#A24849", "X": "#4566CB", "Y": "#EA8618"}
PS_QTE_COLORS = {"A": "#8FA6F5", "B": "#F26B75", "X": "#E58FD0", "Y": "#5FD4B0"}
QTE_BUTTONS = {"cross": "A", "circle": "B", "square": "X", "triangle": "Y"}


def write_set_info(folder: pathlib.Path, kind: str, colors: dict, comment: str):
    lines = [f"# {comment}", "# type: \"controller\" (files named after the controller button) or \"keyboard\"",
             "# (files named after the key bound to the button).", f'type = "{kind}"', "",
             "# Colours of the symbol or label on the large ink-splat prompts; the settings",
             "# wet_button_icons_color_a ... _y override them.", ""]
    lines += [f'qte_color_{b.lower()} = "{c}"' for b, c in colors.items()]
    (folder / "set.toml").write_text("\n".join(lines) + "\n")


def write_playstation_set(folder: pathlib.Path):
    """The PlayStation icon set as PNG files named after the controller buttons: white shapes
    on transparent (the game tints them with the style colour of the icon they replace), and
    for the large prompts a base plus a white symbol layer per button."""
    (folder / "qte").mkdir(parents=True, exist_ok=True)
    done = set()
    for _, _, kind, button in GLYPHS:
        if button in done or kind.startswith("painted:"):
            continue
        done.add(button)
        icon = Image.new("RGBA", (32, 32), (255, 255, 255, 0))
        icon.putalpha(drawn_alpha(kind))
        icon.save(folder / f"{button}.png")
    alpha, rgb, _ = render_qte("cross")
    base = rgb.convert("RGBA")
    base.putalpha(alpha)
    base.save(folder / "qte" / "base.png")
    for kind, button in QTE_BUTTONS.items():
        label = Image.new("RGBA", (64, 64), (255, 255, 255, 0))
        label.putalpha(render_qte(kind)[2])
        label.save(folder / "qte" / f"{button}.png")
    write_set_info(folder, "controller", PS_QTE_COLORS, "PlayStation button icons (made by tools/button_icons/generate.py)")
    print(len(done), "PlayStation icons written to", folder)


def style_color(blocks: bytes, solid: int):
    """RGB565 mean colour of the opaque (alpha >= 160) pixels of the masked blocks (DDS order)."""
    total, count = [0, 0, 0], 0
    for b in range(64):
        if not solid >> b & 1:
            continue
        blk = blocks[16 * b:16 * b + 16]
        a0, a1 = blk[0], blk[1]
        pal = [a0, a1] + ([((7 - k) * a0 + k * a1) // 7 for k in range(1, 7)] if a0 > a1 else
                          [((5 - k) * a0 + k * a1) // 5 for k in range(1, 5)] + [0, 255])
        abits = int.from_bytes(blk[2:8], "little")
        cols = []
        for e in range(2):
            v = blk[8 + 2 * e] | blk[9 + 2 * e] << 8
            cols.append(((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
        cols += [tuple((2 * cols[0][i] + cols[1][i]) // 3 for i in range(3)),
                 tuple((cols[0][i] + 2 * cols[1][i]) // 3 for i in range(3))]
        cbits = int.from_bytes(blk[12:16], "little")
        for p in range(16):
            if pal[abits >> (3 * p) & 7] >= 160:
                c = cols[cbits >> (2 * p) & 3]
                total[0] += c[0]; total[1] += c[1]; total[2] += c[2]
                count += 1
    if not count:
        return None
    r, g, bl = (total[0] // count * 31 + 127) // 255, (total[1] // count * 63 + 127) // 255, (total[2] // count * 31 + 127) // 255
    return r << 11 | g << 5 | bl


def write_preview(entries, dump: pathlib.Path, preview: pathlib.Path):
    """Each reference icon (and the other colour styles in the dump) with the new alpha."""
    preview.mkdir(parents=True, exist_ok=True)
    tiles = []
    for name, key, grid, new_alpha, alpha, solid, fix in entries:
        for path in sorted(dump.glob("*.bin")):
            guest = path.read_bytes()
            if len(guest) != 1024:
                continue
            blocks = swap16(guest)
            raw = dds_header(32) + blocks
            if sum(abs(a - b) for a, b in zip(block_mean_alpha(guest), grid)) > 3 * 64:
                continue
            out = bytearray(raw[:128] + blocks)
            new_dds = swap16(new_alpha)
            # Same algorithm as the mod: flat colour from the opaque pixels of the solid blocks.
            flat = style_color(blocks, solid)
            count = flat is not None
            for b in range(64):
                out[128 + 16 * b:128 + 16 * b + 8] = new_dds[8 * b:8 * b + 8]
                if fix >> b & 1 and count:
                    out[128 + 16 * b + 8:128 + 16 * b + 16] = bytes([flat & 255, flat >> 8, flat & 255, flat >> 8, 0, 0, 0, 0])
            tiles.append((name, path.stem, Image.open(io.BytesIO(bytes(out))).convert("RGBA"),
                          Image.open(io.BytesIO(raw)).convert("RGBA")))
    scale, cell = 4, 32 * 4 + 8
    cols = 6
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGBA", (cell * cols * 2, cell * rows), (110, 110, 135, 255))
    d = ImageDraw.Draw(sheet)
    for n, (name, stem, new, old) in enumerate(tiles):
        x, y = (n % cols) * cell * 2, (n // cols) * cell
        for k, im in enumerate((old, new)):
            sheet.alpha_composite(im.resize((32 * scale, 32 * scale), Image.NEAREST), (x + k * cell, y + 4))
        d.text((x + 2, y), f"{name} {stem[:6]}", fill=(255, 255, 0, 255))
    sheet.convert("RGB").save(preview / "preview.png")
    print(len(tiles), "icons in preview")


# ---------------------------------------------------------------------------
# QTE buttons: 64x64, a black ink splat around a glossy coloured disc with the
# letter. The splat (alpha) is the same in all four, only the colours differ, so
# the mod recognises them by their alpha (a grid of block means) and tells the
# buttons apart by the disc colour. The replacements are drawn from scratch: an
# ink splat, a silver bevelled ring, a dark glossy disc and a thin symbol with a
# glow. Blocks that hold the symbol are "tint -> disc colour" gradients, so the
# mod recolours a button by changing one endpoint in those blocks (the mask).
# ---------------------------------------------------------------------------
QTE_REFERENCES = ("d059336ab937ed3a", "d2a09d8139a3a56e", "6e660cee08342fb1")  # green A, blue X, orange Y
QTE_SYMBOLS = ("cross", "circle", "square", "triangle")  # A, B, X, Y
QTE_SIZE = 64
DISC_DARK = (22, 26, 36)


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


def value_noise(rng, size, octaves=((4, 0.5), (8, 0.3), (16, 0.2))):
    """Smooth noise in 0..1 as a list of rows."""
    total = [[0.0] * size for _ in range(size)]
    for cells, weight in octaves:
        layer = Image.new("L", (cells, cells))
        layer.putdata([int(rng.random() * 255) for _ in range(cells * cells)])
        big = layer.resize((size, size), Image.BICUBIC).load()
        for y in range(size):
            for x in range(size):
                total[y][x] += big[x, y] / 255 * weight
    return total


def render_qte(kind: str, rect=None):
    """Returns (alpha, rgb, symbol): 'L', 'RGB' and 'L' (0..255 symbol strength) images.
    rect = (half width, half height, corner radius) draws a keycap instead of the disc."""
    import math
    import random
    from PIL import ImageFilter
    size, ss = QTE_SIZE, 4
    rng = random.Random(4321)  # the splat is the same for all four buttons
    noise = value_noise(rng, size)
    harmonics = [(k, rng.uniform(0.4, 1.0) / k ** 0.5, rng.uniform(0, 2 * math.pi)) for k in range(2, 11)]
    harmonic_total = sum(a for _, a, _ in harmonics)
    specks = []
    for _ in range(30):
        specks.append((rng.uniform(0, 2 * math.pi), rng.uniform(23, 28.5), rng.uniform(0.5, 1.3)))
    alpha, rgb = Image.new("L", (size, size)), Image.new("RGB", (size, size))
    ap, cp = alpha.load(), rgb.load()
    disc, ring_in, ring_out = 12.8, 14.8, 17.6
    c = size / 2

    def reach(dx, dy):
        """Distance from the middle, in disc radii terms: the radius for the disc, and for a
        keycap the signed distance to its rounded rectangle plus the disc radius, so the ring
        and the splat keep their widths around it."""
        if rect is None:
            return math.hypot(dx, dy)
        hx, hy, cr = rect
        qx, qy = abs(dx) - (hx - cr), abs(dy) - (hy - cr)
        return disc + math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - cr

    def on_ray(angle, radius):
        lo, hi = 0.0, 60.0
        for _ in range(24):
            mid = (lo + hi) / 2
            if reach(mid * math.cos(angle), mid * math.sin(angle)) < radius:
                lo = mid
            else:
                hi = mid
        return lo * math.cos(angle), lo * math.sin(angle)

    specks = [(*on_ray(angle, radius), extent) for angle, radius, extent in specks]
    light = (-0.7071, -0.7071)  # light from the upper left
    for y in range(size):
        for x in range(size):
            dx, dy = x + 0.5 - c, y + 0.5 - c
            r = reach(dx, dy)
            theta = math.atan2(dy, dx)
            # The splat's radius stays in a band around the button: never inside the ring,
            # never far beyond it on one side.
            wobble = sum(a * math.sin(k * theta + ph) for k, a, ph in harmonics) / harmonic_total
            edge = 22.0 + 2.3 * wobble + 1.6 * (noise[y][x] - 0.5)
            a = 1.0 if r <= ring_out + 1.0 else 1.0 - smoothstep(edge - 1.2, edge + 1.2, r)
            for sx, sy, extent in specks:
                if math.hypot(dx - sx, dy - sy) < extent:
                    a = max(a, 0.95)
            ap[x, y] = int(a * 255)
            if r < disc:  # dark glossy disc, a light glint on the upper left
                lift = max(0.0, (-(dx + dy) / 1.414 - 5) / 8) * (r / disc) * 38
                v = tuple(int(min(255, ch + lift)) for ch in DISC_DARK)
                shade = 1 - 0.35 * smoothstep(-disc, disc, dy)
                cp[x, y] = tuple(int(ch * shade) for ch in v)
            elif r < ring_in:  # the dark groove inside the ring
                cp[x, y] = (8, 10, 14)
            elif r < ring_out:  # silver bevel, lit from the upper left
                lit = -(dx * light[0] * -1 + dy * light[1] * -1) / max(r, 1)
                t = (r - ring_in) / (ring_out - ring_in)
                base = 150 + 85 * (-(dx + dy) / (1.414 * max(math.hypot(dx, dy), 1))) * (1 - 0.5 * abs(t - 0.5) * 2)
                v = max(40, min(240, int(base)))
                cp[x, y] = (v, v, min(255, v + 8))
            else:
                cp[x, y] = (0, 0, 0)
    # the symbol, supersampled, thin, with a glow
    big = Image.new("L", (size * ss, size * ss), 0)
    d = ImageDraw.Draw(big)
    cc, r, w = size * ss / 2, 7.4 * ss, 2.3 * ss
    if kind == "cross":
        r *= 0.95
        d.line([(cc - r, cc - r), (cc + r, cc + r)], fill=255, width=int(w))
        d.line([(cc - r, cc + r), (cc + r, cc - r)], fill=255, width=int(w))
    elif kind == "circle":
        d.ellipse([cc - r, cc - r, cc + r, cc + r], outline=255, width=int(w))
    elif kind == "square":
        r *= 0.88
        d.rectangle([cc - r, cc - r, cc + r, cc + r], outline=255, width=int(w))
    else:
        top, left, right = (cc, cc - r * 1.08), (cc - r * 1.1, cc + r * 0.85), (cc + r * 1.1, cc + r * 0.85)
        d.line([top, right, left, top], fill=255, width=int(w), joint="curve")
    symbol = big.resize((size, size), Image.LANCZOS)
    glow = symbol.filter(ImageFilter.GaussianBlur(1.2)).point(lambda v: int(v * 0.5))
    return alpha, rgb, ImageChops.lighter(symbol, glow)


def rgb565(color):
    return ((color[0] >> 3) << 11) | ((color[1] >> 2) << 5) | (color[2] >> 3)


def expand565(v):
    return ((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)


LEVELS = {0: 1.0, 2: 2 / 3, 3: 1 / 3, 1: 0.0}  # palette index -> position from c1 (0) to c0 (1)


def encode_color_block(pixels, symbol, tint_placeholder):
    """One 4x4 block's colour half (c0, c1 and indices); tinted blocks fade tint -> disc colour."""
    if max(symbol) > 20:
        c0, c1 = rgb565(tint_placeholder), rgb565(DISC_DARK)
        positions = [v / 255 for v in symbol]
        tinted = True
    else:
        luma = [0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2] for p in pixels]
        hi, lo = pixels[luma.index(max(luma))], pixels[luma.index(min(luma))]
        c0, c1 = rgb565(hi), rgb565(lo)
        e0, e1 = expand565(c0), expand565(c1)
        span = [e0[k] - e1[k] for k in range(3)]
        norm = sum(v * v for v in span) or 1
        positions = [max(0.0, min(1.0, sum((p[k] - e1[k]) * span[k] for k in range(3)) / norm)) for p in pixels]
        tinted = False
    bits = 0
    for n, t in enumerate(positions):
        bits |= min(LEVELS, key=lambda k: abs(LEVELS[k] - t)) << (2 * n)
    return c0, c1, bits, tinted


def encode_qte(alpha, rgb, symbol, tint_placeholder=(255, 255, 255)):
    """The whole 64x64 image as 256 DXT5 blocks (DDS byte order) and a 256-bit tint mask."""
    aw = encode_alpha_blocks(alpha)
    px, sp = rgb.load(), symbol.load()
    out = bytearray()
    mask = 0
    for b in range(QTE_SIZE // 4 * (QTE_SIZE // 4)):
        bx, by = (b % 16) * 4, (b // 16) * 4
        pixels = [px[bx + n % 4, by + n // 4] for n in range(16)]
        sym = [sp[bx + n % 4, by + n // 4] for n in range(16)]
        c0, c1, bits, tinted = encode_color_block(pixels, sym, tint_placeholder)
        if tinted:
            mask |= 1 << b
        out += aw[8 * b:8 * b + 8] + c0.to_bytes(2, "little") + c1.to_bytes(2, "little") + bits.to_bytes(4, "little")
    return bytes(out), mask


def block_mean_alpha(raw_guest: bytes):
    """Mean decoded alpha of each 4x4 block of a DXT5 image in guest byte order."""
    dds = swap16(raw_guest)
    means = []
    for b in range(len(dds) // 16):
        a0, a1 = dds[16 * b], dds[16 * b + 1]
        palette = [a0, a1] + ([((7 - k) * a0 + k * a1) // 7 for k in range(1, 7)] if a0 > a1 else
                              [((5 - k) * a0 + k * a1) // 5 for k in range(1, 5)] + [0, 255])
        bits = int.from_bytes(dds[16 * b + 2:16 * b + 8], "little")
        means.append(sum(palette[(bits >> (3 * n)) & 7] for n in range(16)) // 16)
    return means


def build_qte(dump: pathlib.Path):
    grids = []
    for key in QTE_REFERENCES:
        grids.append(block_mean_alpha((dump / f"{key}.bin").read_bytes()))
    grid = [sum(col) // len(col) for col in zip(*grids)]
    print("QTE reference grids differ by at most", max(abs(a - b) for g in grids for a, b in zip(g, grid)))
    glyphs = []
    for kind in QTE_SYMBOLS:
        blocks, mask = encode_qte(*render_qte(kind))
        glyphs.append((swap16(blocks), mask))
    return grid, glyphs


def write_qte_inc(qte, path: pathlib.Path):
    grid, _ = qte
    rows = ["    " + ", ".join(str(v) for v in grid[i:i + 16]) + "," for i in range(0, len(grid), 16)]
    path.write_text("\n".join(["// Generated by tools/button_icons/generate.py. Do not edit.", "",
                               "// Mean alpha of each of the 256 blocks of the original QTE buttons.",
                               "constexpr uint8_t kQteGrid[] = {"] + rows + ["};", ""]))


PS_TINTS = {"cross": (0x8F, 0xA6, 0xF5), "circle": (0xF2, 0x6B, 0x75),
            "square": (0xE5, 0x8F, 0xD0), "triangle": (0x5F, 0xD4, 0xB0)}


def write_qte_preview(qte, preview: pathlib.Path):
    import struct
    preview.mkdir(parents=True, exist_ok=True)
    grid, glyphs = qte
    sheet = Image.new("RGBA", (4 * 270, 280), (150, 40, 40, 255))
    for n, kind in enumerate(QTE_SYMBOLS):
        blocks, mask = glyphs[n]
        dds = bytearray(swap16(blocks))
        tint = rgb565(PS_TINTS[kind])
        for b in range(256):
            if mask >> b & 1:
                dds[16 * b + 8:16 * b + 10] = tint.to_bytes(2, "little")
        hdr = bytearray(128)
        hdr[0:4] = b"DDS "
        struct.pack_into("<7I", hdr, 4, 124, 0x81007, 64, 64, 4096, 0, 1)
        struct.pack_into("<2I4s", hdr, 76, 32, 4, b"DXT5")
        tmp = preview / "_q.dds"
        tmp.write_bytes(bytes(hdr) + bytes(dds))
        sheet.alpha_composite(Image.open(tmp).convert("RGBA").resize((256, 256), Image.NEAREST), (n * 270 + 6, 12))
    (preview / "_q.dds").unlink(missing_ok=True)
    sheet.convert("RGB").save(preview / "qte.png")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dump", type=pathlib.Path)
    parser.add_argument("--font", type=pathlib.Path,
                        help="bold sans-serif .ttf for the labels (default: Liberation Sans Bold or Arial Bold if found)")
    parser.add_argument("--out", type=pathlib.Path)
    parser.add_argument("--preview", type=pathlib.Path)
    parser.add_argument("--qte-out", type=pathlib.Path)
    parser.add_argument("--playstation-out", type=pathlib.Path,
                        help="write the PlayStation icon set as PNG files (needs no --dump)")
    parser.add_argument("--keyboard-out", type=pathlib.Path,
                        help="write the keyboard and mouse PNG icons (needs no --dump)")
    args = parser.parse_args()
    if args.font:
        set_font(str(args.font))
    if args.keyboard_out:
        import sys
        sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
        import keyboard_icons
        keyboard_icons.FONT = FONT
        keyboard_icons.write_keyboard(args.keyboard_out, lambda rect: render_qte("cross", rect)[:2])
        write_set_info(args.keyboard_out, "keyboard", XBOX_QTE_COLORS,
                       "Keyboard and mouse icons (made by tools/button_icons/generate.py)")
    if args.playstation_out:
        write_playstation_set(args.playstation_out)
    if not (args.out or args.qte_out or args.preview):
        return
    if not args.dump:
        parser.error("--dump is needed for --out, --qte-out and --preview")
    if args.qte_out or args.preview:
        qte = build_qte(args.dump)
        if args.qte_out:
            write_qte_inc(qte, args.qte_out)
        if args.preview:
            write_qte_preview(qte, args.preview)
    entries = build(args.dump)
    if args.out:
        write_inc(entries, args.dump, args.out)
    if args.preview:
        write_preview(entries, args.dump, args.preview)


if __name__ == "__main__":
    main()
