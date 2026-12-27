# Button icon sets

`wet_button_icons` in `settings/mapping.toml` (or Options > PC Settings > Controls > Button icons) chooses the icons the game's menus and prompts show instead of the Xbox ones. Each choice is an **icon set**: a folder in here. Two come with the game:

- `playstation`: ✕ ○ □ △, L1/R1/L2/R2 (in the shapes of the PlayStation buttons), a triangle Start, a rectangle Back and a D-pad.
- `keyboard`: the key or mouse button bound to each controller button (`keybind_a` ... in `mapping.toml`), so rebinding a key changes its icon.

You can edit them, or add a set for another controller, without rebuilding the game. Restart the game after changing a file. (`xbox` is not a folder: it means "leave the game's own icons".)

To use your own set, put its folder name in `mapping.toml` (`wet_button_icons = "dualsense"`). The launcher's Button icons row lists only the built-in sets, but it shows a name it doesn't know as an extra selected option and keeps it when it saves.

## A set

```
<set>/set.toml        what kind of set it is, and the colours of the large prompts
<set>/<name>.png      32x32 icons for menus and prompts
<set>/qte/base.png    64x64 splat for the large prompts (quick-time events, "Continue")
<set>/qte/<name>.png  64x64 label layers for the large prompts
```

`set.toml`:

```toml
type = "controller"        # or "keyboard"
qte_color_a = "#8FA6F5"    # colour of the symbol or label on the A, B, X and Y prompts
qte_color_b = "#F26B75"    # (the settings wet_button_icons_color_a ... _y override these)
qte_color_x = "#E58FD0"
qte_color_y = "#5FD4B0"
```

### `type = "controller"`: files are named after the controller button

`A`, `B`, `X`, `Y`, `LB`, `RB`, `LT`, `RT`, `Start`, `Back`, `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight`, `Dpad` (the whole pad), `DpadLeftRight`, `DpadUpDown`. The large prompts exist for A, B, X and Y: `qte/A.png` ... `qte/Y.png`. The stick icons are never replaced.

A button without a file keeps its Xbox icon, so a set can be made one button at a time. To make a set for, say, another controller: copy `playstation`, redraw the files, and set `wet_button_icons = "<folder name>"`.

### `type = "keyboard"`: files are named after the bound key

The name is the key as written in `mapping.toml` (case matters): `Q`, `Space`, `Semicolon`, `Return`, `LMB`, `RMB`, `MMB`, `MB4`, `WheelUp`, `Shift+Up` ... If a binding lists several keys (`"Semicolon,Space"`), the first one that has a file is used. A combination without its own file (`Ctrl+E`) falls back to its last key (`E`). A binding with no file keeps the Xbox icon, and a warning goes to the log. The large prompts use `qte/<key>.png`.

## Image files

All files are plain PNG with an exact size (32×32 and 64×64), otherwise they are ignored with a warning.

- **Small icons: white shapes on transparent.** The game multiplies the colour with the colour style of the icon it replaces (tan, black shadow or dim green), so one file suits all of them. The alpha channel is the shape; use grey instead of white for a darker part. Remember the icons are shown tiny: keep lines at least 2 pixels wide.
- **Large prompts:** the label layer is white on transparent and gets the button's colour. It is drawn over `qte/base.png` (the ink splat with the button face). A label can have its own base, `qte/<name>.base.png`, like the wider keycap of `Space` in the keyboard set.

## Regenerating the default sets

`tools/button_icons/generate.py` redraws both shipped sets (`--keyboard-out` and `--playstation-out`, see [`tools/button_icons/README.md`](../../tools/button_icons/README.md)). Your own sets are never touched.
