--[[
Runtime Overlay API
Debug-only runtime inspection overlay.

The module is only registered in debug builds. In release/headless builds it is
unavailable, so game code should guard usage with `if runtime_overlay then ... end`.
--]]

---@meta
---@diagnostic disable: lowercase-global
---@diagnostic disable: missing-return

---@class defold_api.runtime_overlay
runtime_overlay = {}

---Enables or disables the runtime overlay.
---@param enabled boolean True to show the overlay, false to hide it.
function runtime_overlay.set_enabled(enabled) end

---Returns whether the runtime overlay is enabled.
---@return boolean enabled True if the overlay is enabled.
function runtime_overlay.is_enabled() end

---Toggles the runtime overlay enabled state.
---@return boolean enabled The new enabled state.
function runtime_overlay.toggle() end

---Sets matrices used to project selected object highlights from world to screen.
---Call this from the render script when camera view/projection is known.
---@param view any Camera view matrix (`vmath.matrix4`).
---@param projection any Camera projection matrix (`vmath.matrix4`).
function runtime_overlay.set_view_projection(view, projection) end

---Clears supplied view/projection matrices. Highlight projection falls back to
---no-camera display-space mapping.
function runtime_overlay.clear_view_projection() end

---Sets selected object highlight color. Components use 0..1 range.
---@param r number Red component.
---@param g number Green component.
---@param b number Blue component.
---@param a? number Alpha component. Defaults to 1.
function runtime_overlay.set_highlight_color(r, g, b, a) end

---Sets selected object highlight radius in pixels.
---@param size number Highlight radius in pixels. Clamped to 1..64.
function runtime_overlay.set_highlight_size(size) end
