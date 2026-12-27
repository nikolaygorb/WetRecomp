# Button icon generator

Makes the icon sets in [`settings/button_icons`](../../settings/button_icons/README.md) (see [`settings/README.md`](../../settings/README.md#button-icons) for the setting). It needs Python 3, [Pillow](https://pypi.org/project/pillow/) with DDS support and Liberation Sans Bold (for the labels; `--font <file.ttf>` picks another bold sans-serif font, otherwise Liberation Sans Bold or Arial Bold is looked for in the usual places). Run it from the repo root. The set files are the product: once generated they can be edited by hand, and sets for other controllers don't need this tool at all.

## Keyboard and mouse set

```
python3 tools/button_icons/generate.py --keyboard-out settings/button_icons/keyboard
```

A keycap for every key name `mapping.toml` accepts, a mouse for each mouse button, `Shift+` and the like for the arrow keys, and the splat-prompt versions. It needs nothing from the game. `keyboard_icons.py` has the key labels and shapes.

## PlayStation set

```
python3 tools/button_icons/generate.py --playstation-out settings/button_icons/playstation
```

The PlayStation shapes as PNG files, named after the controller buttons. They are all drawn by the script; it needs nothing from the game.

## The data that recognises the Xbox icons

```
python3 tools/button_icons/generate.py --dump <folder> \
    --out src/mod/button_icons/glyphs.inc --qte-out src/mod/button_icons/qte.inc \
    --preview <folder for preview.png and qte.png>
```

The input is an image dump of your own copy of the game: start WetRecomp once with `--wet_button_icons_dump_dir=<folder>`, visit the menus, a D-pad prompt and a quick-time event, and close the game. The folder then holds `<hash>.bin` files with the raw pixels of every 32×32 and 64×64 icon the game loaded.

The generator finds the Xbox icons in the dump by their hash (`GLYPHS` in `generate.py`, with the controller button each stands for). From them it writes `glyphs.inc` and `qte.inc` (compiled into the mod): how the mod recognises each icon at run time, in every colour style: the mean alpha of its 4×4 pixel blocks (and their mean brightness, where the letter is painted on). No original art is stored, only these numbers.

**New icon variants** (a prompt that still shows an Xbox icon): start the game with `--wet_button_icons_log=true`; the log lists a fingerprint of every 32×32 icon that is not a known one. Dump the images, find the one, add it to `GLYPHS` with its controller button, and regenerate. Only `glyphs.inc` changes, then rebuild.
