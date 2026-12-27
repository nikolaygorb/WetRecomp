# Shader cache

These files let the game prepare its graphics before it starts, even on the very first run.

## Why

The first time the game draws something new, the renderer has to translate the shader and build a pipeline for it. That can show as a short stutter, or as an object that is missing for a moment. With a list of what the game is known to use, this work is done at startup instead.

## What is here

| File | What it is |
|---|---|
| `<title ID>.native.vk.xpso` | The list of known pipelines for the native Vulkan renderer: which shaders are drawn together and with which render states. |
| `<title ID>.recipes` | Where each shader is in the game's own files, how it is packed there, and which vertex formats it is used with. |

Neither file contains the game's code or any of its assets, only hashes, file names, offsets, sizes and render states. The shaders themselves are read from the player's own copy of the game, checked by their hashes, and stored in the player's cache.

A folder with only this README means that no list has been made for the game yet.

## Good to know

- The files are optional. Without them the game runs the same and fills its cache as you play.
- The lists don't have to be complete. Whatever is missing is added to the player's cache during play.
- With an edition of the game whose files differ, some shaders may not be found. They are then prepared when the game loads or first draws them.
- The build copies the lists to `shader_cache` beside the executable. Release packages should include that folder.
- Don't edit the files by hand: they are generated.
- Never add `.xsh` files here. They hold the game's compiled shaders and must not be published.
