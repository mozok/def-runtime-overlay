# Runtime Overlay

Debug-only Defold native extension for inspecting the loaded scene at runtime.

## Requirements

This extension requires the [ImGui extension](https://github.com/britzl/extension-imgui) with native draw hook support. 

```
https://github.com/britzl/extension-imgui/archive/refs/heads/master.zip
```

## Debug-only behavior

The `runtime_overlay` Lua module is registered only in debug builds. In release/headless builds it is not available, so game code must guard usage:

```lua
if runtime_overlay then
    runtime_overlay.toggle()
end
```

## Lua API

```lua
runtime_overlay.set_enabled(enabled)
runtime_overlay.is_enabled() -> enabled
runtime_overlay.toggle() -> enabled
runtime_overlay.set_view_projection(view, projection)
runtime_overlay.clear_view_projection()
runtime_overlay.set_highlight_color(r, g, b, a)
runtime_overlay.set_highlight_size(size)
```

Call `set_view_projection(view, projection)` from the render script when camera matrices are known to make selected-object highlighting camera-correct. Without matrices, highlight projection falls back to no-camera display-space mapping.

Highlight color and size can also be changed from the overlay window.

The example binds `F1` to toggle the overlay.

## Inspired by

- https://github.com/britzl/extension-scene-graph
- https://github.com/defold/extension-automation-bridge
