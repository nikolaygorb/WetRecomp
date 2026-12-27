"""Draws the keyboard and mouse button icons as PNG files (see generate.py --keyboard-out).

Output folder layout (shipped as settings/button_icons/keyboard):

  <token>.png        32x32, for the menus and prompts. White on transparent: the game multiplies
                     the colour with the colour style of the icon it replaces (tan, black shadow,
                     dim green), keeps the alpha as the shape.
  qte/base.png       64x64 ink splat around an empty square keycap: the large quick-time-event
                     buttons.
  qte/<token>.png    64x64, a white label layer drawn over the keycap in the button's colour.
  qte/<token>.base.png  optional: a different base for this key (a wider keycap for long names).

<token> is a key name as written in settings/mapping.toml (Q, Space, Semicolon, LMB, Shift+Up ...).
"""
import math
import pathlib

from PIL import Image, ImageChops, ImageDraw, ImageFont

FONT = None  # set by generate.py (--font)
SS = 8  # supersampling

LETTERS = [chr(c) for c in range(ord("A"), ord("Z") + 1)]
DIGITS = [str(d) for d in range(10)]
FUNCTION = [f"F{n}" for n in range(1, 25)]
KEYS = (LETTERS + DIGITS + FUNCTION + [
    "Backtick", "Minus", "Plus", "Comma", "Period", "Semicolon", "Slash", "Backslash", "LBracket",
    "RBracket", "Quote", "Escape", "Return", "Space", "Tab", "Backspace", "Delete", "Insert", "Home",
    "End", "PageUp", "PageDown", "Left", "Right", "Up", "Down", "Shift", "Control", "Alt", "LShift",
    "RShift", "LCtrl", "RCtrl", "LAlt", "RAlt"] + [f"Numpad{d}" for d in range(10)] + [
    "NumpadEnter", "NumpadPlus", "NumpadMinus", "NumpadStar", "NumpadSlash", "NumpadPeriod",
    "PrintScreen", "Pause", "CapsLock", "NumLock", "ScrollLock", "LMB", "RMB", "MMB", "MB4", "MB5",
    "WheelUp", "WheelDown"])
# Modifier combinations that are common as bindings (the default D-pad); any other combination
# falls back to its last key.
COMBOS = [f"{m}+{a}" for m in ("Shift", "Control", "Alt") for a in ("Up", "Down", "Left", "Right")]

TEXT = {"Backtick": "`", "Minus": "-", "Plus": "=", "Comma": ",", "Period": ".", "Semicolon": ";",
        "Slash": "/", "Backslash": "\\", "LBracket": "[", "RBracket": "]", "Quote": "'",
        "Escape": "ESC", "Return": "ENTER", "Space": "SPACE", "Tab": "TAB", "Backspace": "BKSP",
        "Delete": "DEL", "Insert": "INS", "Home": "HOME", "End": "END", "PageUp": "PGUP",
        "PageDown": "PGDN", "Shift": "SHIFT", "Control": "CTRL", "Alt": "ALT", "LShift": "LSHIFT",
        "RShift": "RSHIFT", "LCtrl": "LCTRL", "RCtrl": "RCTRL", "LAlt": "LALT", "RAlt": "RALT",
        "NumpadEnter": "ENTER", "NumpadPlus": "+", "NumpadMinus": "-", "NumpadStar": "*",
        "NumpadSlash": "/", "NumpadPeriod": ".", "PrintScreen": "PRTSC", "Pause": "PAUSE",
        "CapsLock": "CAPS", "NumLock": "NUM", "ScrollLock": "SCRL"}
ARROWS = {"Up", "Down", "Left", "Right"}
MOUSE = {"LMB", "RMB", "MMB", "MB4", "MB5", "WheelUp", "WheelDown"}


def parse(token: str):
    """-> (top text or None, kind, value): kind is 'text', 'arrow' or 'mouse'."""
    top = None
    if "+" in token[:-1]:
        mod, token = token.split("+", 1)
        top = TEXT.get(mod, mod).upper()
    if token in ARROWS:
        return top, "arrow", token
    if token in MOUSE:
        return top, "mouse", token
    if token.startswith("Numpad") and token[6:].isdigit():
        return top or "NUM", "text", token[6:]
    if token.startswith("Numpad") and token in TEXT:
        return top or "NUM", "text", TEXT[token]
    return top, "text", TEXT.get(token, token)


def fit_text(draw, text, max_w, max_h):
    """Largest bold font whose text box fits (max_w, max_h) -> (font, bbox)."""
    size = int(max_h * 1.5)
    while size > 4:
        font = ImageFont.truetype(FONT, size)
        box = draw.textbbox((0, 0), text, font=font)
        if box[2] - box[0] <= max_w and box[3] - box[1] <= max_h:
            return font, box
        size -= 1
    font = ImageFont.truetype(FONT, 4)
    return font, draw.textbbox((0, 0), text, font=font)


def text_mask(text, cx, cy, max_w, max_h, big):
    """'L' mask (big x big) with the text centred on (cx, cy); sizes in big-canvas pixels."""
    mask = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(mask)
    font, box = fit_text(d, text, max_w, max_h)
    d.text((cx - (box[0] + box[2]) / 2, cy - (box[1] + box[3]) / 2), text, fill=255, font=font)
    return mask


def arrow_mask(direction, cx, cy, size, big):
    """A solid triangle pointing in the direction, about `size` wide."""
    mask = Image.new("L", (big, big), 0)
    h = size / 2
    points = {"Up": [(cx, cy - h), (cx + h, cy + h * 0.8), (cx - h, cy + h * 0.8)],
              "Down": [(cx, cy + h), (cx + h, cy - h * 0.8), (cx - h, cy - h * 0.8)],
              "Left": [(cx - h, cy), (cx + h * 0.8, cy - h), (cx + h * 0.8, cy + h)],
              "Right": [(cx + h, cy), (cx - h * 0.8, cy - h), (cx - h * 0.8, cy + h)]}[direction]
    ImageDraw.Draw(mask).polygon(points, fill=255)
    return mask


def label_mask(top, kind, value, box, big):
    """The label (text or arrow, with the small modifier text above) fitted into box =
    (x0, y0, x1, y1) of the big canvas."""
    x0, y0, x1, y1 = box
    w, h, cx = x1 - x0, y1 - y0, (x0 + x1) / 2
    mask = Image.new("L", (big, big), 0)
    if top:
        mask = ImageChops.lighter(mask, text_mask(top, cx, y0 + h * 0.17, w, h * 0.26, big))
        y0, h = y0 + h * 0.36, h * 0.64
    cy = y0 + h / 2
    if kind == "arrow":
        mask = ImageChops.lighter(mask, arrow_mask(value, cx, cy, min(w, h) * 0.8, big))
    else:
        mask = ImageChops.lighter(mask, text_mask(value, cx, cy, w, h, big))
    return mask


def mouse_mask(button, big):
    """A mouse seen from above (outline) with the bound button filled, in a 32-unit design."""
    u = big / 32
    m = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(m)
    side = button in ("WheelUp", "WheelDown")
    left, right, top, bottom = 7.5, 24.5, 2.0, 30.0
    d.rounded_rectangle([left * u, top * u, right * u, bottom * u], radius=8 * u, fill=255)
    d.rounded_rectangle([(left + 2) * u, (top + 2) * u, (right - 2) * u, (bottom - 2) * u],
                        radius=6 * u, fill=0)
    mid, split = (left + right) / 2, 13.5
    d.rectangle([(left + 1) * u, (split - 1) * u, (right - 1) * u, (split + 1) * u], fill=255)
    d.rectangle([(mid - 1) * u, top * u, (mid + 1) * u, split * u], fill=255)
    body = Image.new("L", (big, big), 0)
    ImageDraw.Draw(body).rounded_rectangle([left * u, top * u, right * u, bottom * u], radius=8 * u, fill=255)
    fill = Image.new("L", (big, big), 0)
    f = ImageDraw.Draw(fill)
    if button == "LMB":
        f.rectangle([left * u, top * u, mid * u, split * u], fill=255)
    elif button == "RMB":
        f.rectangle([mid * u, top * u, right * u, split * u], fill=255)
    elif button in ("MMB", "WheelUp", "WheelDown"):
        f.rounded_rectangle([(mid - 1.8) * u, 5 * u, (mid + 1.8) * u, 11.5 * u], radius=1.8 * u, fill=255)
    elif button == "MB4":
        f.rounded_rectangle([3.8 * u, 16 * u, 8.5 * u, 21.5 * u], radius=1.2 * u, fill=255)
    elif button == "MB5":
        f.rounded_rectangle([3.8 * u, 10 * u, 8.5 * u, 15.5 * u], radius=1.2 * u, fill=255)
    if button in ("LMB", "RMB"):
        fill = ImageChops.multiply(fill, body)
    m = ImageChops.lighter(m, fill)
    if side:  # the wheel direction: a small arrow beside the mouse
        arrow = arrow_mask("Up" if button == "WheelUp" else "Down", 28.5 * u,
                           (7.5 if button == "WheelUp" else 24.5) * u, 5.0 * u, big)
        m = ImageChops.lighter(m, arrow)
    return m


def keycap(token: str) -> Image.Image:
    """The 32x32 icon: a keycap with the label cut out (or a mouse)."""
    top, kind, value = parse(token)
    big = 32 * SS
    if kind == "mouse":
        mask = mouse_mask(value, big)
    else:
        wide = kind == "text" and len(value) >= 3
        if wide:
            body_box = (1.0, 5.5, 31.0, 26.5)
        else:
            body_box = (2.5, 2.5, 29.5, 29.5)
        body = Image.new("L", (big, big), 0)
        ImageDraw.Draw(body).rounded_rectangle([c * SS for c in body_box], radius=4.5 * SS, fill=255)
        inner = (body_box[0] + 3, body_box[1] + 2.5, body_box[2] - 3, body_box[3] - 2.5)
        label = label_mask(top, kind, value, tuple(c * SS for c in inner), big)
        mask = ImageChops.multiply(body, ImageChops.invert(label))
    alpha = mask.resize((32, 32), Image.LANCZOS)
    icon = Image.new("RGBA", (32, 32), (255, 255, 255, 0))
    icon.putalpha(alpha)
    return icon


# The keycap of a splat button: half width, half height, corner radius (64x64 pixel canvas).
QTE_SQUARE = (12.0, 12.0, 4.0)
QTE_WIDE = (14.5, 9.0, 3.5)


def is_wide(token: str) -> bool:
    top, kind, value = parse(token)
    return kind == "text" and len(value) >= 3


def qte_label(token: str) -> Image.Image:
    """The 64x64 label layer: white, alpha = label strength, fitted into the keycap."""
    top, kind, value = parse(token)
    big = 64 * SS
    centre = 32 * SS
    hx, hy, _ = QTE_WIDE if is_wide(token) else QTE_SQUARE
    if kind == "mouse":
        small = mouse_mask(value, 32 * SS).resize((int(20 * SS), int(20 * SS)), Image.LANCZOS)
        mask = Image.new("L", (big, big), 0)
        mask.paste(small, (int(centre - 10 * SS), int(centre - 10 * SS)))
    else:
        box = (centre - (hx - 2.5) * SS, centre - (hy - 2.5) * SS, centre + (hx - 2.5) * SS, centre + (hy - 2.5) * SS)
        mask = label_mask(top, kind, value, box, big)
    from PIL import ImageFilter
    sharp = mask.resize((64, 64), Image.LANCZOS)
    glow = sharp.filter(ImageFilter.GaussianBlur(1.2)).point(lambda v: int(v * 0.5))
    label = Image.new("RGBA", (64, 64), (255, 255, 255, 0))
    label.putalpha(ImageChops.lighter(sharp, glow))
    return label


def write_keyboard(out: pathlib.Path, render_qte):
    """Writes every icon; render_qte(rect) -> (alpha 'L', rgb 'RGB') of the empty splat."""
    (out / "qte").mkdir(parents=True, exist_ok=True)
    tokens = KEYS + COMBOS
    for token in tokens:
        keycap(token).save(out / f"{token}.png")
        qte_label(token).save(out / "qte" / f"{token}.png")
    def save_base(rect, path):
        alpha, rgb = render_qte(rect)
        base = rgb.convert("RGBA")
        base.putalpha(alpha)
        base.save(path)

    save_base(QTE_SQUARE, out / "qte" / "base.png")
    for token in tokens:
        if is_wide(token):
            save_base(QTE_WIDE, out / "qte" / f"{token}.base.png")
    print(len(tokens), "keyboard/mouse icons written to", out)
