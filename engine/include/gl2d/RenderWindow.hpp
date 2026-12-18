#ifndef RENDERWINDOW_HPP_
#define RENDERWINDOW_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Buffer.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Event.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/PrimitiveCache.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"
#include "gl2d/Texture.hpp"
#include "gl2d/Vertex.hpp"
#include "gl2d/VertexArray.hpp"
#include "gl2d/View.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <vector>

struct GLFWwindow;

namespace gl2d {

/**
 * @brief Construction parameters for a RenderWindow.
 */
struct GL2D_API WindowProps {
	/** @brief Window title, shown in the title bar. */
	std::string title;

	/** @brief Initial window width, in pixels. */
	int width;

	/** @brief Initial window height, in pixels. */
	int height;

	/**
	 * @brief How many quads one batch holds before it is flushed automatically.
	 *
	 * Sizes the renderer's buffers once, at creation: a window costs roughly
	 * `maxQuads * 4 * sizeof(Vertex2D)` bytes on the CPU and as much again on the GPU, whether or
	 * not it ever draws that many. Lower it for a window that draws little; raise it to spare draw
	 * calls in a heavy scene. Clamped to at least 1 and at most 1 000 000.
	 */
	uint32_t maxQuads;

	/**
	 * @brief Whether the window starts in fullscreen mode instead of windowed.
	 *
	 * Fullscreen fills the primary monitor at its current video mode (resolution and refresh rate)
	 * rather than `width`/`height`, which are still used as the windowed size to fall back to --
	 * see `RenderWindow::setFullscreen`.
	 */
	bool fullscreen;

	/**
	 * @brief Builds a set of window properties.
	 *
	 * @param title Window title, shown in the title bar.
	 * @param width Initial window width, in pixels.
	 * @param height Initial window height, in pixels.
	 * @param maxQuads Quads per batch; see the member's documentation.
	 * @param fullscreen Whether the window starts in fullscreen mode; see the member's documentation.
	 */
	WindowProps(const std::string& title = "gl2d", int width = 1280, int height = 720,
			uint32_t maxQuads = 10000, bool fullscreen = false);
};

/**
 * @brief A window with an OpenGL 3.3 core context that `Drawable` objects can be drawn into.
 *
 * Typical usage:
 * @code
 * gl2d::RenderWindow window(gl2d::WindowProps("my game", 1280, 720));
 * while (!window.shouldClose()) {
 *     window.clear(gl2d::Color::BLACK);
 *     window.draw(someShape);
 *     window.display();
 * }
 * @endcode
 *
 * Internally, quads submitted through `drawQuad` (by `RectangleShape` and `Sprite`) are batched
 * into a single dynamic vertex buffer and flushed together, while `drawCircle` (used by
 * `CircleShape`) issues its own draw call; both respect the order `draw` was called in, flushing
 * the quad batch first whenever a circle is drawn in between.
 */
class GL2D_API RenderWindow {
public:
	/**
	 * @brief Largest number of points a circle's outline can be approximated with.
	 *
	 * The renderer's circle vertex buffer is sized once for this many points, so `drawCircle`
	 * clamps any higher count down to it.
	 */
	static constexpr uint32_t MAX_CIRCLE_POINTS = 128;

	/**
	 * @brief Creates the native window, its OpenGL context, and the internal rendering resources.
	 *
	 * If creation fails, the reason is reported on the standard error stream and the window is left
	 * closed: `shouldClose` returns `true` right away and every drawing operation becomes a no-op,
	 * so a regular render loop exits cleanly instead of using a context that does not exist.
	 *
	 * @param props Title and initial size of the window.
	 */
	explicit RenderWindow(const WindowProps& props);

	/**
	 * @brief Destroys the internal rendering resources and the native window.
	 */
	~RenderWindow();

	RenderWindow(const RenderWindow&) = delete;
	RenderWindow& operator=(const RenderWindow&) = delete;

	/**
	 * @brief Tells whether the user requested the window to close, or whether it was never opened.
	 *
	 * @return `true` if the window should close or failed to be created, `false` otherwise.
	 */
	bool shouldClose() const;

	/**
	 * @brief Asks the window to close, as if the user had requested it.
	 *
	 * Makes `shouldClose` return `true`; it does not destroy anything, so the current frame can
	 * finish normally.
	 */
	void close();

	/**
	 * @brief Enables or disables vertical sync.
	 *
	 * @param enabled `true` to wait for vblank before swapping buffers.
	 */
	void setVSync(bool enabled);

	/**
	 * @brief Tells whether vertical sync is currently enabled.
	 *
	 * @return `true` if vertical sync is enabled.
	 */
	bool isVSync() const;

	/**
	 * @brief Caps the frame rate by sleeping at the end of `display()`.
	 *
	 * Padding out `display()` this way works whether or not vertical sync is enabled, but combining
	 * both is redundant -- vsync alone already blocks each swap to the display's refresh rate.
	 *
	 * @param limit Maximum frames per second, or `0` to remove the limit (the default).
	 */
	void setFramerateLimit(uint32_t limit);

	/**
	 * @brief Gets the current frame rate cap.
	 *
	 * @return The current limit, in frames per second, or `0` if uncapped.
	 */
	uint32_t getFramerateLimit() const;

	/**
	 * @brief Gets the current framebuffer width.
	 *
	 * @return Width, in pixels.
	 */
	int getWidth() const;

	/**
	 * @brief Gets the current framebuffer height.
	 *
	 * @return Height, in pixels.
	 */
	int getHeight() const;

	/**
	 * @brief Gives access to the underlying GLFW window handle.
	 *
	 * @return The native `GLFWwindow` pointer.
	 */
	GLFWwindow* getNativeWindow() const;

	/**
	 * @brief Switches between windowed and fullscreen mode.
	 *
	 * Fullscreen fills the primary monitor at its current video mode (resolution and refresh rate).
	 * Switching to windowed restores the position and size the window had just before it last went
	 * fullscreen -- captured automatically, so a caller never needs to save it itself. A no-op if the
	 * window failed to create, or if `fullscreenEnabled` already matches the current mode.
	 *
	 * Triggers the same `framebufferSizeCallback`/`Event::Resized` path an ordinary resize does, so
	 * `getWidth()`/`getHeight()`, the default view and the active viewport all follow the switch --
	 * see `framebufferSizeCallback`.
	 *
	 * @param fullscreenEnabled `true` to go fullscreen, `false` to return to windowed mode.
	 */
	void setFullscreen(bool fullscreenEnabled);

	/**
	 * @brief Tells whether the window is currently fullscreen.
	 *
	 * @return `true` if fullscreen, `false` if windowed.
	 */
	bool isFullscreen() const;

	/**
	 * @brief Toggles between windowed and fullscreen mode.
	 *
	 * Equivalent to `setFullscreen(!isFullscreen())` -- the common case of wiring a single key (e.g.
	 * F11) to switch modes without the caller tracking the current one itself.
	 */
	void toggleFullscreen();

	/**
	 * @brief Sets the view (2D camera) used to transform subsequently drawn geometry.
	 *
	 * Flushes any pending batched geometry first, so already-submitted draws keep using the
	 * previous view.
	 *
	 * The active view is **not** adjusted when the window is resized -- the same world area stays
	 * visible and its contents stretch. Handle a resize by setting a view yourself, or
	 * by going back to `getDefaultView()`, which does follow the window.
	 *
	 * @param newView View to activate.
	 */
	void setView(const View& newView);

	/**
	 * @brief Sets the view used to render into a `RenderTexture`.
	 *
	 * Flushes any pending batched geometry first, same as `setView(const View&)` -- otherwise
	 * quads already batched for `target` under its previous view would be drawn with the new one
	 * instead once the batch is flushed.
	 *
	 * @param target Render texture whose view is being changed.
	 * @param newView View to activate for `target`.
	 */
	void setView(RenderTexture& target, const View& newView);

	/**
	 * @brief Gets the currently active view.
	 *
	 * @return The current view.
	 */
	const View& getView() const;

	/**
	 * @brief Gets the view matching the window's own pixel dimensions.
	 *
	 * The view a freshly created window starts with, and the way back to unzoomed, unscrolled screen
	 * coordinates after `setView`: `window.setView(window.getDefaultView())`. Typically used to draw
	 * an interface on top of a scene rendered through a camera.
	 *
	 * It follows the framebuffer across resizes; the active view deliberately does not, so a caller's
	 * camera survives one (the content stretches instead).
	 *
	 * @return The window-sized view.
	 */
	const View& getDefaultView() const;

	/**
	 * @brief Converts a pixel position in the window to world coordinates, through the active view.
	 *
	 * The counterpart of `setView`: once a view zooms, scrolls or rotates, a mouse position no longer
	 * matches world coordinates, and this is what maps it back.
	 *
	 * Pixels here are *framebuffer* pixels (`getWidth()`/`getHeight()`), not window coordinates. The
	 * two differ wherever the content scale is not 1 (a macOS Retina display, for instance), and
	 * `glfwGetCursorPos` reports window coordinates: scale a mouse position by
	 * `glfwGetWindowContentScale` before passing it here. The same applies to `mapCoordsToPixel`,
	 * which returns framebuffer pixels, and to `WindowProps::width`/`height`, which are window
	 * coordinates while the default view is sized from the framebuffer.
	 *
	 * @param pixel Position in framebuffer pixels, with `(0, 0)` at the top-left corner.
	 * @return The matching world position.
	 */
	Vec2 mapPixelToCoords(const Vec2& pixel) const;

	/**
	 * @brief Converts a pixel position in the window to world coordinates, through a given view.
	 *
	 * @param pixel Position in framebuffer pixels, with `(0, 0)` at the top-left corner.
	 * @param view View to interpret the pixel through.
	 * @return The matching world position.
	 */
	Vec2 mapPixelToCoords(const Vec2& pixel, const View& view) const;

	/**
	 * @brief Converts a world position to its pixel position in the window, through the active view.
	 *
	 * @param point Position in world coordinates.
	 * @return The matching position in framebuffer pixels, with `(0, 0)` at the top-left corner.
	 */
	Vec2 mapCoordsToPixel(const Vec2& point) const;

	/**
	 * @brief Converts a world position to its pixel position in the window, through a given view.
	 *
	 * @param point Position in world coordinates.
	 * @param view View to project the point through.
	 * @return The matching position in framebuffer pixels, with `(0, 0)` at the top-left corner.
	 */
	Vec2 mapCoordsToPixel(const Vec2& point, const View& view) const;

	/**
	 * @brief Converts a world position to its pixel position in the *active render target*, through
	 * that target's own active view.
	 *
	 * Unlike `mapCoordsToPixel(const Vec2&)`, which always projects through the window's own
	 * `getView()`/`getWidth()`/`getHeight()`, this uses whichever view and dimensions
	 * `setRenderTarget`/`clear(RenderTexture&, ...)` last made active -- the window's own if nothing
	 * else was, a `RenderTexture`'s otherwise. This is the conversion `setScissor`'s rectangle is
	 * defined against (see its own documentation), so anything computing a scissor rectangle from
	 * world-space geometry -- `Canvas::clip()` is the one caller today -- must use this rather than
	 * `mapCoordsToPixel`, or the rectangle comes out wrong whenever a `RenderTexture` is active.
	 *
	 * @param point Position in world coordinates.
	 * @return The matching position in the active render target's pixels, with `(0, 0)` at its
	 * top-left corner.
	 */
	Vec2 mapCoordsToActiveTargetPixel(const Vec2& point) const;

	/**
	 * @brief Restricts drawing to a rectangular region of the active render target, discarding
	 * fragments outside it.
	 *
	 * Flushes any pending batched geometry first, so already-submitted draws keep clipping against
	 * whatever was active before (no scissor, or a previous rectangle) -- the same reasoning `setView`
	 * follows, since a scissor change must not retroactively affect quads already queued in the batch.
	 *
	 * The rectangle stays active across a render target switch (e.g. `clear(RenderTexture&, ...)`
	 * then back to the window): it is reinterpreted against whichever target is active at the next
	 * `clear`/`display`, using that target's own height for the top-left-to-bottom-left flip
	 * `glScissor` needs -- the same flip `bindRenderTarget` applies to the viewport.
	 *
	 * The scissor test also clips `clear()`, not just drawing -- OpenGL applies it to any fragment
	 * write, including a clear -- so a rectangle smaller than the target leaves everything outside it
	 * with whatever was there before the clear.
	 *
	 * @param rect Rectangle to clip to, in framebuffer pixels with `(0, 0)` at the top-left corner of
	 * the active render target -- the same convention `mapPixelToCoords`/`mapCoordsToPixel` use.
	 * Unlike `IntRect`'s other use (`Sprite::setTextureRect`), a negative `width`/`height` has no
	 * meaning here and is clamped to 0, with a message logged to `std::cerr`.
	 */
	void setScissor(const IntRect& rect);

	/**
	 * @brief Disables the scissor test, so drawing is no longer clipped to a rectangle.
	 *
	 * Flushes any pending batched geometry first, same as `setScissor`.
	 */
	void resetScissor();

	/**
	 * @brief Gets the currently active scissor rectangle, if any.
	 *
	 * @return The rectangle passed to the last `setScissor` call, or an empty optional if the scissor
	 * test is currently disabled (the default, or after `resetScissor`).
	 */
	std::optional<IntRect> getScissor() const;

	/**
	 * @brief Reads a rectangle of pixels back from the active render target's color buffer, in
	 * support of `Canvas::getImageData` -- the primitive it's built on.
	 *
	 * Flushes any pending batched geometry first, so a read immediately after a draw call sees it.
	 * `rect` is clamped to the active render target's own bounds before reading; the part of
	 * `outRgba` corresponding to whatever falls outside is left untouched rather than zeroed, since
	 * this has no opinion on what a caller wants there -- `Canvas::getImageData` passes an
	 * already-zeroed buffer, so that part reads back as transparent black, matching the real API.
	 *
	 * @param rect Rectangle to read, in framebuffer pixels with `(0, 0)` at the top-left corner of
	 * the active render target -- the same convention `setScissor` takes. A non-positive width or
	 * height reads nothing, same as a rectangle entirely outside the target.
	 * @param outRgba Destination buffer: `rect.height` rows of `rect.width` RGBA pixels each, top
	 * row first, already sized `rect.width * rect.height * 4` bytes by the caller.
	 */
	void readPixels(const IntRect& rect, uint8_t* outRgba);

	/**
	 * @brief Overwrites a rectangle of the active render target's color buffer with raw pixel
	 * data, in support of `Canvas::putImageData` -- the primitive it's built on.
	 *
	 * An unconditional overwrite, not a draw: bypasses blending, the active view and any scissor/
	 * stencil clip entirely (both temporarily disabled around the copy and restored after),
	 * matching the real API's own "no compositing" contract for `putImageData`. Implemented as a
	 * `glBlitFramebuffer` from a throwaway texture holding `rgba` rather than through the ordinary
	 * quad pipeline every other draw in this engine goes through -- the latter projects through
	 * whichever view is active, and a raw pixel overwrite must not.
	 *
	 * Flushes any pending batched geometry first, so this lands at the right point in submission
	 * order relative to whatever was drawn before it. `rect` is clamped to the active render
	 * target's own bounds first; the corresponding part of `rgba` for any clamped-away region is
	 * simply not read.
	 *
	 * @param rect Destination rectangle, in framebuffer pixels with `(0, 0)` at the top-left corner
	 * of the active render target -- the same convention `readPixels`/`setScissor` take. A
	 * non-positive width or height writes nothing, same as a rectangle entirely outside the target.
	 * @param rgba Source pixel data: `rect.height` rows of `rect.width` RGBA pixels each, top row
	 * first -- the same layout `readPixels` fills.
	 */
	void writePixels(const IntRect& rect, const uint8_t* rgba);

	/**
	 * @brief Starts (re)building an exact-shape clip mask in the active render target's stencil
	 * buffer, in support of `Canvas::clip()` -- the first of three calls `Canvas::rebuildClipMask`
	 * makes together, one `addClipMaskLayer` call per ancestor clip layer (root first), followed by
	 * `endClipMaskBuild`.
	 *
	 * Flushes any pending batched geometry first, same as `setScissor`. Clears the active render
	 * target's stencil buffer to `0` and disables color writes, so the `addClipMaskLayer` calls that
	 * follow only affect the stencil buffer -- restored by the matching `endClipMaskBuild`.
	 *
	 * Needs a stencil attachment on the active render target to have any visible effect: the window
	 * always has one (requested at creation), and so does every `RenderTexture` (see its class
	 * documentation) -- a target created without one would need the same fix `RenderTexture` already
	 * carries, or every `addClipMaskLayer` silently writes into a buffer that isn't there and every
	 * draw after `endClipMaskBuild` tests against nothing.
	 *
	 * Not reset by `clear()`/`clear(RenderTexture&, ...)`: those disable the stencil *test* (so a
	 * `clear()` at the top of a frame never leaves stale drawing invisible under a leftover test from
	 * the previous frame -- see their documentation), but this call is what actually clears the
	 * stencil *buffer*, and it runs again every time `Canvas::clip()`/`Canvas::restore()` changes
	 * which clip chain is current -- typically once per frame per clipped shape, in the idiomatic
	 * rebuild-the-path-every-frame style every example in this engine already draws in, so there is
	 * no need for `clear()` to also pre-emptively wipe it.
	 */
	void beginClipMaskBuild();

	/**
	 * @brief Draws one ancestor clip layer's already-triangulated geometry into the stencil buffer
	 * being rebuilt, intersecting it with every layer written before it.
	 *
	 * Draws through the ordinary `drawPrimitives` machinery (color output aside, since
	 * `beginClipMaskBuild` disabled it) -- `BlendMode::NONE`, no custom shader, no texture, since a
	 * mask-build pass has no visible color to blend or sample.
	 *
	 * @param transform Local-to-world transform this layer's geometry draws through -- the current
	 * transform at the time its `Canvas::clip()` call was made.
	 * @param vertices Triangle-list geometry covering exactly the region this layer clips to; an
	 * empty span (`count == 0`) clips to nothing from this layer on, since it leaves the buffer at
	 * `previousDepth` everywhere -- every deeper layer's own stencil test then fails everywhere too,
	 * the same "nothing passes" a genuinely empty shape should produce.
	 * @param count Number of vertices.
	 * @param previousDepth Depth every earlier layer (the root layer's is `0`) left the buffer at,
	 * over the region still inside every clip so far; this layer's coverage is intersected against
	 * exactly that region (`GL_EQUAL` against it) and raised to `previousDepth + 1` there
	 * (`GL_INCR`).
	 */
	void addClipMaskLayer(const Mat4& transform, const Vertex* vertices, std::size_t count,
			int previousDepth);

	/**
	 * @brief Finishes (re)building the exact-shape clip mask: restores color output and switches to
	 * testing the stencil buffer for ordinary drawing.
	 *
	 * @param depth Total number of layers just written; `0` disables the stencil test entirely (no
	 * exact-shape clip active), the same fast path every draw already took before any `Canvas::clip()`
	 * call. A positive `depth` makes every draw afterward -- through this `RenderWindow`, by any
	 * `Canvas` or otherwise, the same "global GL state, not scoped to one `Canvas`" caveat
	 * `setScissor` already carries -- pass only where the mask just built reads `depth` or higher.
	 *
	 * Unlike the scissor rectangle, the mask does **not** follow a render target switch: it lives in
	 * the stencil buffer of the target it was built on, so testing another framebuffer against it is
	 * meaningless. Switching to any other target suspends the test, and switching back to the one it
	 * was built on resumes it (see `bindRenderTarget`).
	 */
	void endClipMaskBuild(int depth);

	/** @brief A render target a clip mask can be built on: its framebuffer and pixel size. */
	struct ClipSurface {
		uint32_t framebuffer = 0;
		int width = 0;
		int height = 0;
	};

	/** @brief One layer of a clip mask, with the view it is read through. Borrowed for one call. */
	struct ClipLayer {
		const View* view = nullptr;
		const Mat4* transform = nullptr;
		const Vertex* vertices = nullptr;
		std::size_t count = 0;
	};

	/**
	 * @brief Describes the render target currently drawn into.
	 *
	 * @return Its framebuffer and size.
	 */
	ClipSurface getActiveSurface() const;

	/**
	 * @brief Returns the view of the render target currently drawn into.
	 *
	 * @return The window's view, or the active `RenderTexture`'s.
	 */
	const View& getActiveView() const;

	/**
	 * @brief Rebuilds a whole clip mask on a given target, each layer through its own view, then
	 * goes back to the target and view that were active.
	 *
	 * Does nothing to the mask if `surface`'s framebuffer no longer exists.
	 *
	 * @param surface Target the mask belongs to.
	 * @param layers Layers, root first; empty lifts the clip.
	 */
	void buildClipMask(const ClipSurface& surface, const std::vector<ClipLayer>& layers);

	/**
	 * @brief Counts the `clear()` calls, each of which wipes a stencil buffer and so any mask in it.
	 *
	 * @return Number of clears since construction.
	 */
	uint64_t getClearCount() const;

	/**
	 * @brief Clears the window and starts a new frame's batch.
	 *
	 * Drawing without clearing first is valid -- each draw path binds what it needs -- but leaves the
	 * previous frame's pixels in place.
	 *
	 * @param color Color the framebuffer is cleared to.
	 */
	void clear(const Color& color = Color::BLACK);

	/**
	 * @brief Clears a `RenderTexture` and starts a new batch targeting it.
	 *
	 * Once cleared, `target` stays the active render target for `draw`/`drawQuad`/`drawCircle`
	 * calls until the next `clear(...)` call (with or without a target) -- there is no implicit
	 * switch back to the window.
	 *
	 * @param target Render texture to clear and target.
	 * @param color Color the render texture is cleared to.
	 */
	void clear(RenderTexture& target, const Color& color = Color::BLACK);

	/**
	 * @brief Submits a drawable object for rendering.
	 *
	 * Quads submitted with a custom shader are batched only within this call: the pending batch is
	 * flushed both before `drawable` draws and after it returns, so the uniforms it (or the caller,
	 * just before this) set on that shader are still the ones in effect when the batch's single draw
	 * call is issued. Quads drawn with the default shader are unaffected and keep batching across
	 * drawables as before.
	 *
	 * @param drawable Object to draw.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with; defaults to the
	 * engine's shared shader.
	 */
	void draw(const Drawable& drawable, const RenderStates& states = RenderStates());

	/**
	 * @brief Flushes any pending batched geometry and swaps the front and back buffers.
	 *
	 * Call once per frame, after every `draw` call for that frame. Unlike before events existed,
	 * this no longer polls the OS for window/input events itself -- see `pollEvent`.
	 */
	void display();

	/**
	 * @brief Flushes any pending batched geometry targeting a `RenderTexture`.
	 *
	 * Unlike `display()`, this does not present anything -- there is no swap chain for an offscreen
	 * target -- it only pushes pending quads/circles into `target`'s texture so it is safe to
	 * sample (e.g. via `Sprite`) afterwards. `target` remains the active render target until the
	 * next `clear(...)` call.
	 *
	 * @param target Render texture to flush.
	 */
	void display(RenderTexture& target);

	/**
	 * @brief Redirects subsequent draws into a `RenderTexture` without clearing it.
	 *
	 * Same target switch `clear(RenderTexture&, const Color&)` performs -- flushing whatever was
	 * pending under the previous target first -- minus the `glClear`. What a full-screen pass that
	 * overwrites every texel of its destination (`BlendMode::NONE`) needs, and what `clear` cannot
	 * express: `PostProcessChain` uses this between passes instead of `clear` for exactly that reason.
	 *
	 * @param target Render texture subsequent draws go into, until the next target switch.
	 */
	void setRenderTarget(RenderTexture& target);

	/**
	 * @brief Redirects subsequent draws back into the window's own framebuffer, without clearing it.
	 *
	 * The counterpart of `setRenderTarget(RenderTexture&)`, and the only way back to the window that
	 * preserves what was already drawn into it this frame -- e.g. `PostProcessChain::display`'s final
	 * blit, which must not erase an overlay drawn before the chain ran.
	 */
	void setRenderTarget();

	/**
	 * @brief Pops the next pending window/input event, if any.
	 *
	 * The first call with no event already buffered pumps GLFW's event queue (what `display()` used
	 * to do implicitly); further calls in the same batch just drain what was already collected. A
	 * caller that never calls this never processes window/input events at all -- a typical frame
	 * calls it in a loop until it returns an empty optional, before drawing:
	 * @code
	 * while (std::optional<gl2d::Event> event = window.pollEvent()) {
	 *     if (event->is<gl2d::Event::Closed>()) {
	 *         window.close();
	 *     }
	 * }
	 * @endcode
	 *
	 * The OS close button raises `Event::Closed` rather than closing the window on its own: handle
	 * it by calling `close()`.
	 *
	 * @return The next event, or an empty optional if none is pending.
	 */
	std::optional<Event> pollEvent();

	/**
	 * @brief Low-level submission of an axis-aligned quad, used by `RectangleShape`, `Sprite` and
	 * `Text`.
	 *
	 * The quad's local corners are `(0, 0)`, `(size.x, 0)`, `(size.x, size.y)`, `(0, size.y)`,
	 * transformed by `transform` before being drawn.
	 *
	 * A quad whose transformed corners lie entirely outside the active view is dropped rather than
	 * submitted: it would rasterize to nothing anyway, and dropping it leaves the draw order of
	 * everything else untouched. That test is skipped when `customShader` is valid -- a user vertex
	 * stage may move the geometry anywhere, so `transform` and `size` no longer bound what the draw
	 * actually covers.
	 *
	 * @param transform Local-to-world transform, typically from `Transformable::getTransform`.
	 * @param size Local width and height of the quad.
	 * @param color Tint color, multiplied with the texture if one is given.
	 * @param texture Texture to sample, or an empty pointer for a solid-color quad.
	 * @param customShader Shader to draw this quad with instead of the shared default; an empty or
	 * invalid pointer uses the default. Quads sharing one custom shader *and* one texture batch
	 * together the way default-shader ones do -- a different shader or texture flushes the pending
	 * batch first, the same as a different blend mode -- but only inside a `draw(const Drawable&,
	 * ...)` call, which brackets the batch so its deferred draw call cannot pick up uniforms set
	 * after the quads were submitted. Called directly, outside any `draw`, a custom-shader quad
	 * flushes the pending batch and is drawn immediately instead, before this returns. See
	 * `RenderStates` for the uniform/attribute contract a custom shader must follow.
	 * @param blendMode Blend mode to combine this quad's color with the framebuffer; defaults to
	 * standard alpha blending. A batched quad whose blend mode differs from the one already
	 * accumulated flushes the pending batch first, same as a texture that doesn't fit in the
	 * remaining slots.
	 * @param texCoordMin Texture coordinate sampled at the `(0, 0)` local corner; defaults to the
	 * whole texture. `Text` passes a glyph's sub-rectangle in its font atlas here instead.
	 * @param texCoordMax Texture coordinate sampled at the `(size.x, size.y)` local corner.
	 */
	void drawQuad(const Mat4& transform, const Vec2& size, const Color& color,
			const std::shared_ptr<Texture2D>& texture = nullptr,
			const std::shared_ptr<Shader>& customShader = nullptr,
			const BlendMode& blendMode = BlendMode::ALPHA,
			const Vec2& texCoordMin = Vec2(0.0f, 0.0f), const Vec2& texCoordMax = Vec2(1.0f, 1.0f));

	/**
	 * @brief Draws one post-processing pass: a `size` quad at the origin, sampling `texture` through
	 * `shader`, in `BlendMode::NONE`, issued before this returns.
	 *
	 * Unlike `drawQuad`, the draw call is never deferred into the quad batch, even when called from
	 * inside a `Drawable`'s `draw`. A pass sets its uniforms and binds its extra inputs on units 1+
	 * right before submitting, then changes them again for the next pass: a deferred draw would read
	 * the next pass's values instead (a two-pass blur turned into a one-axis one). Every effect in
	 * `engine/` submits through this, so `run(...)` behaves the same wherever it is called from.
	 *
	 * @param size Width and height of the pass, normally the destination target's.
	 * @param texture Texture bound to unit 0 (`u_Texture`); `Texture2D::arePixelsFlipped` is applied.
	 * @param shader Shader to draw with; an empty or invalid pointer draws nothing.
	 */
	void drawPass(const Vec2& size, const std::shared_ptr<Texture2D>& texture,
			const std::shared_ptr<Shader>& shader);

	/**
	 * @brief Low-level submission of a filled circle, used by `CircleShape`.
	 *
	 * The circle's local center is `(radius, radius)`, matching the top-left-anchored local
	 * bounding box `RectangleShape` and `Sprite` use, before being transformed by `transform`.
	 *
	 * Like `drawQuad`, a circle whose local bounding square -- `(0, 0)` to `(2 * radius,
	 * 2 * radius)` -- transforms entirely outside the active view is dropped rather than drawn, and
	 * that test is likewise skipped when `customShader` is valid; see `drawQuad` for why.
	 *
	 * @param transform Local-to-world transform, typically from `Transformable::getTransform`.
	 * @param radius Circle radius, in local units.
	 * @param pointCount Number of points approximating the circle's outline, clamped to
	 * `MAX_CIRCLE_POINTS`; fewer than 3 points can't form a fan and nothing is drawn.
	 * @param color Fill color.
	 * @param customShader Shader to draw this circle with instead of the shared default; an empty
	 * or invalid pointer uses the default. See `RenderStates` for the uniform/attribute contract a
	 * custom shader must follow.
	 * @param blendMode Blend mode to combine this circle's color with the framebuffer; defaults to
	 * standard alpha blending. Circles are never batched, so this only affects this one draw call.
	 */
	void drawCircle(const Mat4& transform, float radius, uint32_t pointCount, const Color& color,
			const std::shared_ptr<Shader>& customShader = nullptr,
			const BlendMode& blendMode = BlendMode::ALPHA);

	/**
	 * @brief Low-level submission of a raw points/lines/triangles primitive, used by
	 * `PrimitiveArray`.
	 *
	 * Vertex positions are local, transformed by `transform` before being drawn -- the same
	 * contract `drawQuad`/`drawCircle` follow. Unlike those, each vertex carries its own color
	 * rather than one shared fill color.
	 *
	 * A primitive whose transformed vertices all land outside the active view is dropped rather
	 * than drawn, as in `drawQuad`/`drawCircle`, and that test is skipped for a valid
	 * `customShader` for the same reason. It happens later than theirs, though: a raw primitive's
	 * bounds only exist once its vertices have been transformed, so the vertex work is paid either
	 * way and only the upload and the draw call are saved. A caller that can name its own local
	 * bounds cheaply should call `isVisible` before submitting instead and skip even that --
	 * `ConvexShape` does, from bounds cached alongside its vertices.
	 *
	 * @param transform Local-to-world transform, typically from `Transformable::getTransform`.
	 * @param vertices Vertices to draw, assembled according to `type`.
	 * @param count Number of vertices; a no-op if zero.
	 * @param type How consecutive vertices assemble into points, lines or triangles.
	 * @param customShader Shader to draw this primitive with instead of the shared default; an
	 * empty or invalid pointer uses the default. See `RenderStates` for the uniform/attribute
	 * contract a custom shader must follow -- `texture` below is not sampled for a custom shader
	 * (which reads `u_Texture` itself, set however the caller likes), only for the default one.
	 * @param blendMode Blend mode to combine these vertices' colors with the framebuffer; defaults
	 * to standard alpha blending. Primitives are never batched, so this only affects this one draw
	 * call.
	 * @param texture Texture the default shader samples each vertex's `texCoord` from, multiplied
	 * with that vertex's color, the same contract `drawQuad`'s `texture` follows; an empty or
	 * invalid pointer (the default) draws flat-colored, ignoring every vertex's `texCoord` --
	 * `PrimitiveArray`'s and `ConvexShape`'s existing, untextured usage. `Canvas` is the one caller
	 * that passes one, for a `CanvasPattern`-filled `fill()`/`stroke()`. A texture reporting
	 * `Texture2D::arePixelsFlipped` (a `RenderTexture`'s) has every `texCoord.y` mirrored to
	 * `1 - y` on the way in, the same compensation `drawQuad` applies, so callers always address
	 * a texture top-down whatever its storage order.
	 */
	void drawPrimitives(const Mat4& transform, const Vertex* vertices, std::size_t count,
			PrimitiveType type, const std::shared_ptr<Shader>& customShader = nullptr,
			const BlendMode& blendMode = BlendMode::ALPHA,
			const std::shared_ptr<Texture2D>& texture = nullptr);

	/**
	 * @brief Draws a triangle list so that no pixel is blended more than once, however many of the
	 * triangles cover it -- for translucent geometry built from overlapping pieces (a stroke's
	 * segment quads, joins and feathers), which would otherwise darken wherever pieces overlap.
	 *
	 * The first triangle, in vertex order, that covers a pixel wins it; later ones are rejected by
	 * the stencil test. Order the list accordingly (solid pieces before the soft edges around them).
	 * Done with one stencil increment per pixel during the draw and a second, colorless pass of the
	 * same triangles that undoes it, so the stencil buffer ends exactly as it started and an active
	 * exact-shape clip (`beginClipMaskBuild`) keeps working underneath: the test passes only where
	 * the clip's stencil value is, and the increment never leaves it raised. Costs two draw calls
	 * and one extra vertex upload. On a target with no stencil buffer the stencil test always
	 * passes, so the draw degrades to the plain overlapping one.
	 *
	 * @param transform Local-to-world transform, as `drawPrimitives`'s.
	 * @param vertices Triangle-list vertices.
	 * @param count Number of vertices; a no-op if zero.
	 * @param blendMode Blend mode, as `drawPrimitives`'s.
	 * @param texture Texture sampled by the default shader, as `drawPrimitives`'s.
	 * @param customShader Custom shader for both passes, as `drawPrimitives`'s.
	 */
	void drawTrianglesSingleCoverage(const Mat4& transform, const Vertex* vertices,
			std::size_t count, const BlendMode& blendMode = BlendMode::ALPHA,
			const std::shared_ptr<Texture2D>& texture = nullptr,
			const std::shared_ptr<Shader>& customShader = nullptr);

	/**
	 * @brief Like the other `drawPrimitives` overload, but backed by a caller-owned `PrimitiveCache`
	 * that persists across frames: the CPU transform pass and the GPU upload are skipped entirely
	 * when neither `vertices` nor `transform` changed since the cache's last draw, leaving only the
	 * cull test and the draw call itself.
	 *
	 * For large, mostly-static geometry (`PrimitiveArray` is the built-in example) redrawn every
	 * frame with an unchanged view, this turns a per-frame cost proportional to vertex count into a
	 * constant one. A caller whose vertices genuinely change every frame gets no benefit from this
	 * overload -- the plain one above is exactly as cheap in that case, since neither pays for more
	 * than one transform-and-upload per actual change.
	 *
	 * @param cache Persistent GPU-side cache the caller owns across frames (typically a
	 * default-constructed member of the calling `Drawable`); lazily allocated and grown as needed.
	 * @param verticesChanged Whether `vertices` differs from what was last uploaded into `cache`.
	 * The caller must track this itself with a plain dirty flag set by its own mutators -- comparing
	 * the vertex data by value would cost as much as just re-uploading it.
	 * @param transform Local-to-world transform, typically from `Transformable::getTransform`.
	 * @param vertices Vertex data, in local space.
	 * @param count Number of vertices.
	 * @param type How consecutive vertices assemble into shapes.
	 * @param customShader Custom shader to draw with, bypassing the default one; an empty or invalid
	 * pointer uses the default.
	 * @param blendMode Blend mode to combine these vertices' colors with the framebuffer.
	 * @param texture Texture the default shader samples each vertex's `texCoord` from, the same
	 * contract as the other overload's `texture`.
	 */
	void drawPrimitives(PrimitiveCache& cache, bool verticesChanged, const Mat4& transform,
			const Vertex* vertices, std::size_t count, PrimitiveType type,
			const std::shared_ptr<Shader>& customShader = nullptr,
			const BlendMode& blendMode = BlendMode::ALPHA,
			const std::shared_ptr<Texture2D>& texture = nullptr);

	/**
	 * @brief Tells whether a shape could show through the active view, for a `Drawable` that would
	 * rather not build geometry it is about to throw away.
	 *
	 * `drawQuad` and `drawCircle` already test this themselves, from the `size`/`radius` they are
	 * handed, so a caller gains nothing by testing before those. This is for `drawPrimitives`,
	 * whose bounds cannot be known before its vertices exist, and for any user `Drawable` whose
	 * geometry is expensive enough to be worth skipping -- `ConvexShape` uses it exactly that way,
	 * from bounds it caches alongside its vertices.
	 *
	 * Conservative in the safe direction: `true` only means the two bounding boxes overlap, not
	 * that a single pixel lands on screen. `false` is definitive.
	 *
	 * The answer describes the view of whichever render target is *active*, so it is only
	 * meaningful between the `clear()`/`setRenderTarget()` that selects that target and the draw it
	 * guards. It is also blind to what a custom vertex shader might do with the geometry: a caller
	 * passing one through `RenderStates` should skip this test, as the built-in shapes do.
	 *
	 * @param transform Local-to-world transform, typically from `Transformable::getTransform`.
	 * @param localMin Local-space minimum corner of the shape's bounding box.
	 * @param localMax Local-space maximum corner of the shape's bounding box.
	 * @return `false` only if the transformed bounding box lies entirely outside the active view.
	 */
	bool isVisible(const Mat4& transform, const Vec2& localMin, const Vec2& localMax) const;

	/**
	 * @brief Gets the GLSL source of the vertex stage every quad and circle is drawn with by
	 * default.
	 *
	 * A custom shader that only replaces the fragment stage can pass this straight to `Shader`'s
	 * constructor instead of hand-writing a vertex stage that matches the required
	 * attribute-location contract (`layout(location = 0..3)` for position/color/texCoord/texIndex)
	 * and the `u_ViewProjection` uniform.
	 *
	 * @return The vertex shader source used internally for every quad and circle.
	 */
	static const char* getDefaultVertexSource();

	/**
	 * @brief Tells whether GLFW is currently initialized, i.e. whether at least one `RenderWindow`
	 * has been created successfully and not yet destroyed.
	 *
	 * Exists for the process-wide input queries that take no `RenderWindow&` (`Gamepad`): GLFW
	 * rejects every call made before `glfwInit` with `GLFW_NOT_INITIALIZED`, and outside a window's
	 * lifetime not even the error callback is installed to report it, so those queries test this
	 * first and return their neutral value rather than failing invisibly. `Keyboard`/`Mouse` have no
	 * use for it -- holding a `RenderWindow&` already proves GLFW is up.
	 *
	 * @return `true` if GLFW is initialized.
	 */
	static bool isGlfwInitialized();

private:
	/* ImGuiLayer drives ImGui's OpenGL3 backend, which creates and destroys GL objects of its own
	 * (shader, VAO, font atlas). Contexts are not shared between windows (`glfwCreateWindow` is
	 * called with no share window), so those calls must reach this window's context like every other
	 * GL call this class makes -- `makeContextCurrent` is the only member the layer needs. */
	friend class ImGuiLayer;

	/* RenderTexture's constructor and destructor need to know which window's context owns their GL
	 * objects (`getContextWindow`/`findLiveWindow`) and to detach from it (`releaseRenderTarget`). */
	friend class RenderTexture;

	static constexpr uint32_t MAX_TEXTURE_SLOTS = 8;

	/** @brief Most events `eventQueue` keeps for a caller that does not poll; see `enqueueEvent`. */
	static constexpr std::size_t MAX_QUEUED_EVENTS = 4096;

	/** @brief Safety margin, in pixels, added around a raw primitive's box before culling it. */
	static constexpr float PRIMITIVE_CULL_MARGIN_PIXELS = 2.0f;

	/**
	 * @brief Returns `candidate` if it is a currently open window, else `nullptr`.
	 *
	 * Lets an object that remembers a window (`RenderTexture`) tell whether it still exists, without
	 * dereferencing a dangling pointer.
	 *
	 * @param candidate Window pointer to look up; may be null or dangling.
	 * @return The same pointer, as mutable, if the window is still open.
	 */
	static RenderWindow* findLiveWindow(const RenderWindow* candidate);

	/**
	 * @brief Gets the open window whose GL context is current, i.e. the one a GL object created right
	 * now would belong to.
	 *
	 * @return That window, or `nullptr` if none is current.
	 */
	static RenderWindow* getContextWindow();

	/**
	 * @brief Makes this window's context current and, if `target` is the active render target, switches
	 * back to the window's own framebuffer.
	 *
	 * Called by `~RenderTexture` before it deletes the framebuffer: leaves `activeRenderView`,
	 * `activeFramebufferId` and `clipMaskFramebuffer` pointing at nothing freed. Whatever was batched
	 * for the target is flushed into it first.
	 *
	 * @param target Render texture about to be destroyed.
	 */
	void releaseRenderTarget(const RenderTexture& target);

	/**
	 * @brief Clears color and stencil of the currently bound target, ignoring the scissor rectangle.
	 *
	 * Shared by both `clear` overloads. The scissor is suspended around `glClear` and re-applied
	 * after, so a rectangle left over by a `Canvas::clip()` or `setScissor` cannot leave the rest of
	 * the target holding last frame's pixels.
	 *
	 * @param color Color to clear to.
	 */
	void clearBoundTarget(const Color& color);

	/**
	 * @brief Queues an event for `pollEvent`, keeping the queue bounded.
	 *
	 * A `MouseMoved` directly after another one replaces it (the payload is an absolute position, so
	 * the older one carries nothing the newer lacks). Past `MAX_QUEUED_EVENTS`, further events are
	 * dropped, except `Closed`, `KeyReleased` and `MouseButtonReleased`, which are never lost
	 * (a lost release leaves a caller's held-key state stuck on).
	 *
	 * @param event Event to queue.
	 */
	void enqueueEvent(const Event& event);

	/**
	 * @brief Takes ownership of a `PrimitiveCache` for this window's context.
	 *
	 * VAOs are not shared between GL contexts, so a cache last used by another window holds objects
	 * that are meaningless here. Those are released (in their own context if it is still open) and
	 * the cache is emptied so it rebuilds. A no-op when the cache already belongs to this window.
	 *
	 * @param cache Cache about to be drawn.
	 */
	void claimPrimitiveCache(PrimitiveCache& cache);

	/**
	 * @brief Converts a length in pixels of the active render target to world units of its view.
	 *
	 * @param pixels Length in pixels.
	 * @return The matching length in world units (the larger of the two axes' scales); 0 if the
	 * view or its viewport is degenerate.
	 */
	float pixelsToWorld(float pixels) const;

	/** @brief Upper bound on `WindowProps::maxQuads`, so that the derived index count cannot overflow. */
	static constexpr uint32_t MAX_QUADS_LIMIT = 1000000;

	/**
	 * @brief One CPU-side vertex, matching the layout the shared shader expects.
	 */
	struct Vertex2D {
		Vec3 position;

		/* Four normalized bytes rather than a Vec4: the GPU expands them to the same vec4 in [0, 1],
		 * for 12 bytes less per vertex -- 28 instead of 40, a third of the batch's bandwidth. */
		uint8_t color[4];

		Vec2 texCoord;
		float texIndex;
	};

	/* The BufferLayout built in initRenderer describes this struct a second time, independently.
	 * Nothing else ties the two together, so a member added here that introduces padding would
	 * silently desynchronize the CPU stride (sizeof) from the GPU one (layout.getStride()).
	 * These pin down what the layout cannot express; initRenderer asserts the stride itself. */
	static_assert(sizeof(Vertex2D) == 28, "the BufferLayout in initRenderer declares 28 bytes");
	static_assert(offsetof(Vertex2D, color) == 12, "must follow Float3 a_Position");
	static_assert(offsetof(Vertex2D, texCoord) == 16, "must follow UByte4 a_Color");
	static_assert(offsetof(Vertex2D, texIndex) == 24, "must follow Float2 a_TexCoord");

	/**
	 * @brief Builds the vertex layout shared by the quad, circle and primitive buffers, describing
	 * `Vertex2D`'s bytes to OpenGL.
	 *
	 * Single source of truth for that description, rather than one `BufferLayout` literal per
	 * buffer that could drift out of sync with the others: `initRenderer` calls this for the quad
	 * and circle buffers, and `ensurePrimitiveCapacity` calls it again whenever the primitive
	 * buffer is (re)grown.
	 *
	 * @return The layout, ready to hand to `VertexBuffer::setLayout`; asserts it matches
	 * `sizeof(Vertex2D)`.
	 */
	static BufferLayout vertex2DLayout();

	/**
	 * @brief Fills the four vertices of a quad from corners already in world space.
	 *
	 * Shared by the batched and the immediate quad paths, which must produce identical geometry.
	 * Takes the corners rather than a transform so that `drawQuad` can hand the very same four
	 * points to `isBoundsVisible` first -- see `transformQuadCorners` in `RenderWindow.cpp`.
	 *
	 * @param corners The quad's four transformed corners, in `transformQuadCorners`' order.
	 * @param color Vertex color.
	 * @param textureIndex Slot index written to each vertex's `texIndex`.
	 * @param texCoordMin Texture coordinate at the first corner.
	 * @param texCoordMax Texture coordinate at the third corner.
	 * @param vertices Destination for the four vertices.
	 */
	static void buildQuadVertices(const Vec3 (&corners)[4], const Color& color, float textureIndex,
			const Vec2& texCoordMin, const Vec2& texCoordMax, Vertex2D* vertices);

	/**
	 * @brief Tells whether a shape's transformed bounding box can overlap the active view.
	 *
	 * Compares the axis-aligned box around `corners` with `cullBoundsMin`/`cullBoundsMax`, neither
	 * of which is an exact silhouette: the shape's own box is looser than a rotated or scaled
	 * shape's true footprint, and the cached view bounds are looser than a rotated view's actual
	 * rectangle. Both are conservative outward, so this only ever rejects something provably
	 * invisible, never something that might still show up. A box merely touching the bounds counts
	 * as visible.
	 *
	 * @param corners The shape's four transformed bounding-box corners, as `transformQuadCorners`
	 * produces them.
	 * @return `false` if that box lies entirely outside the active view's cached bounds.
	 */
	bool isBoundsVisible(const Vec3 (&corners)[4]) const;

	/**
	 * @brief Tells whether a world-space axis-aligned box can overlap the active view's bounds.
	 *
	 * The single comparison every cull path ends in -- `isBoundsVisible` reduces four corners to
	 * this, `drawPrimitives` arrives with the box it accumulated while transforming its vertices.
	 * A box merely touching the bounds counts as visible, which is not a detail:
	 * `PostProcessChain`'s final blit is exactly flush with the window's default view, so a strict
	 * comparison here would cull away every post-processed frame.
	 *
	 * @param minX Left edge of the box, in world coordinates.
	 * @param maxX Right edge of the box.
	 * @param minY Top edge of the box.
	 * @param maxY Bottom edge of the box.
	 * @return `false` if the box lies entirely outside `cullBoundsMin`/`cullBoundsMax`.
	 */
	bool isWorldBoxVisible(float minX, float maxX, float minY, float maxY) const;

	/**
	 * @brief GLFW callback resizing the viewport of the window that was actually resized.
	 *
	 * Events are dispatched for every window in the process, so the resized window's context is made
	 * current first: a plain `glViewport` would otherwise resize whichever framebuffer happens to be
	 * current.
	 *
	 * @param nativeWindow GLFW handle of the resized window.
	 * @param width New framebuffer width, in pixels.
	 * @param height New framebuffer height, in pixels.
	 */
	static void framebufferSizeCallback(GLFWwindow* nativeWindow, int width, int height);

	/**
	 * @brief GLFW callback for the OS close button (or an equivalent close request).
	 *
	 * Cancels GLFW's default behaviour of marking the window as should-close on its own, so that
	 * closing only happens once the application handles the resulting `Event::Closed` and calls
	 * `close()` itself.
	 *
	 * @param nativeWindow GLFW handle of the window being asked to close.
	 */
	static void windowCloseCallback(GLFWwindow* nativeWindow);

	/**
	 * @brief GLFW callback enqueuing `Event::FocusGained`/`Event::FocusLost`.
	 *
	 * @param nativeWindow GLFW handle of the window whose focus changed.
	 * @param focused Non-zero if the window gained focus, zero if it lost it.
	 */
	static void windowFocusCallback(GLFWwindow* nativeWindow, int focused);

	/**
	 * @brief GLFW callback enqueuing `Event::KeyPressed`/`Event::KeyReleased`.
	 *
	 * A held key auto-repeating is reported as another `Event::KeyPressed`, matching GLFW's default
	 * (key-repeat-enabled) behaviour. Each event carries both identities of the key: its physical
	 * `Keyboard::Scancode` and the `Keyboard::Key` it types in the active layout (`Keyboard::localize`).
	 *
	 * @param nativeWindow GLFW handle of the window that received the key event.
	 * @param key GLFW key code -- itself a physical position, mapped to `Keyboard::Scancode`.
	 * @param scancode Platform-specific scancode, unused: `key` already identifies the physical key.
	 * @param action `GLFW_PRESS`, `GLFW_RELEASE` or `GLFW_REPEAT`.
	 * @param mods Bitmask of modifier keys held (`GLFW_MOD_*`).
	 */
	static void keyCallback(GLFWwindow* nativeWindow, int key, int scancode, int action, int mods);

	/**
	 * @brief GLFW callback enqueuing `Event::TextEntered`.
	 *
	 * @param nativeWindow GLFW handle of the window that received the character.
	 * @param codepoint Unicode code point of the entered character.
	 */
	static void charCallback(GLFWwindow* nativeWindow, unsigned int codepoint);

	/**
	 * @brief GLFW callback enqueuing `Event::MouseButtonPressed`/`Event::MouseButtonReleased`.
	 *
	 * @param nativeWindow GLFW handle of the window that received the button event.
	 * @param button GLFW mouse button code.
	 * @param action `GLFW_PRESS` or `GLFW_RELEASE`.
	 * @param mods Bitmask of modifier keys held, unused.
	 */
	static void mouseButtonCallback(GLFWwindow* nativeWindow, int button, int action, int mods);

	/**
	 * @brief GLFW callback enqueuing `Event::MouseMoved`.
	 *
	 * @param nativeWindow GLFW handle of the window the cursor moved within.
	 * @param xpos New cursor X position.
	 * @param ypos New cursor Y position.
	 */
	static void cursorPosCallback(GLFWwindow* nativeWindow, double xpos, double ypos);

	/**
	 * @brief GLFW callback enqueuing `Event::MouseWheelScrolled`.
	 *
	 * @param nativeWindow GLFW handle of the window that received the scroll.
	 * @param xoffset Horizontal scroll amount.
	 * @param yoffset Vertical scroll amount.
	 */
	static void scrollCallback(GLFWwindow* nativeWindow, double xoffset, double yoffset);

	/**
	 * @brief GLFW callback enqueuing `Event::MouseEntered`/`Event::MouseLeft`.
	 *
	 * @param nativeWindow GLFW handle of the window the cursor entered or left.
	 * @param entered Non-zero if the cursor entered the window, zero if it left.
	 */
	static void cursorEnterCallback(GLFWwindow* nativeWindow, int entered);

	/**
	 * @brief GLFW callback enqueuing `Event::GamepadConnected`/`Event::GamepadDisconnected` into
	 * every currently open `RenderWindow`'s queue.
	 *
	 * Unlike the other callbacks above, GLFW's joystick callback is process-wide rather than
	 * per-window (there is no `glfwSetWindowUserPointer`-style association for it), so it is
	 * registered once -- alongside `glfwSetErrorCallback` in `create()` -- rather than once per
	 * window, and the event it raises is pushed into `liveWindows` rather than looked up from
	 * `nativeWindow`'s user pointer as every other callback does.
	 *
	 * @param jid GLFW joystick id that connected or disconnected.
	 * @param event `GLFW_CONNECTED` or `GLFW_DISCONNECTED`.
	 */
	static void joystickCallback(int jid, int event);

	/**
	 * @brief Builds the view covering a framebuffer of the given size, top-left at `(0, 0)`.
	 *
	 * @param width Framebuffer width, in pixels.
	 * @param height Framebuffer height, in pixels.
	 * @return The matching view.
	 */
	static View viewForSize(int width, int height);

	/**
	 * @brief Creates the native window and loads OpenGL functions.
	 *
	 * @param props Title and initial size of the window.
	 * @return `true` on success, `false` if GLFW, the window or the OpenGL loader failed.
	 */
	bool create(const WindowProps& props);

	/**
	 * @brief Tells whether the window and its rendering resources were created successfully.
	 *
	 * @return `true` if the window can be drawn into, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Destroys the window and terminates GLFW once the last window is gone.
	 */
	void shutdown();

	/**
	 * @brief Allocates the shared shader, quad geometry and default (white) texture.
	 *
	 * @return `true` on success, `false` if the shared shader failed to build.
	 */
	bool initRenderer();

	/**
	 * @brief Makes this window's OpenGL context current, unless it already is.
	 *
	 * Every GL call this class makes must go to its own context, otherwise a second window would
	 * silently take over the first one's rendering.
	 */
	void makeContextCurrent() const;

	/**
	 * @brief Switches the active render target: flushes whatever was pending under the previous
	 * one, then binds the new framebuffer/viewport and remembers the view to project with.
	 *
	 * Shared by `clear()`, `clear(RenderTexture&, ...)` and `display()`, so the target/viewport/view
	 * stay consistent even if the caller never explicitly switches back to the window (`display()`
	 * always rebinds it before presenting).
	 *
	 * Re-applies the scissor rectangle against the new target (it deliberately carries across a
	 * switch), but enables the stencil test only if the new target is the one the current exact-shape
	 * clip mask was built on (`clipMaskFramebuffer`): a mask belongs to one framebuffer's stencil
	 * buffer, and testing another target against it would reject fragments against whatever that
	 * target's never-cleared stencil happens to hold.
	 *
	 * @param framebufferId Framebuffer to bind (0 for the window's own).
	 * @param width Target width, in pixels/texels.
	 * @param height Target height, in pixels/texels.
	 * @param view View subsequent flushes into this target should project with; must outlive the
	 * time this target stays active. Its normalized viewport (see `View::setViewport`) is resolved
	 * against `width`/`height` to size the actual `glViewport` call, so a view with a sub-rect
	 * viewport only ever renders into that portion of the target.
	 */
	void bindRenderTarget(uint32_t framebufferId, int width, int height, const View* view);

	/**
	 * @brief Recomputes `cullBoundsMin`/`cullBoundsMax` from a view's center, size and rotation.
	 *
	 * Called whenever the view `activeRenderView` points at actually changes -- `bindRenderTarget`
	 * (a render target switch) and `setView`/`setView(RenderTexture&, ...)` when they mutate the
	 * view that is currently active -- rather than once per `drawQuad`/`drawCircle` call, since a
	 * view changes far less often than shapes are drawn against it.
	 *
	 * A degenerate view (a zero-sized `size`, the same case `View::getViewProjectionMatrix` falls
	 * back to an identity matrix for) maps to unbounded cull bounds instead: such a view draws
	 * everything where it already is, so nothing should be culled against it either.
	 *
	 * @param view View to derive the cached world-space bounds from.
	 */
	void updateCullBounds(const View& view);

	/**
	 * @brief Applies `scissorRect` to `GL_SCISSOR_TEST`/`glScissor`, or disables the test if it is
	 * empty.
	 *
	 * `scissorRect` is stored in the same top-left-origin, Y-down pixel convention as
	 * `mapPixelToCoords`/`mapCoordsToPixel`, while `glScissor` takes a bottom-left-origin rectangle --
	 * this flips Y using `activeRenderTargetHeight`. Called by `setScissor`/`resetScissor`, and again
	 * by `bindRenderTarget` on every render target switch, since the flip depends on whichever target
	 * is active when it runs.
	 */
	void applyScissor();

	/**
	 * @brief Binds the shared default shader and refreshes its `u_ViewProjection` uniform.
	 *
	 * Called by every draw path that uses the default shader, right before it issues its draw call,
	 * so that neither a missing `clear()` nor a program bound by user code in between can leave the
	 * batch drawing with the wrong program or a stale view-projection matrix.
	 *
	 * @param blendMode Blend mode the draw is about to use; its `premultiplyTexels` flag sets the
	 * shader's `u_PremultiplyTexels` uniform.
	 */
	void bindDefaultShader(const BlendMode& blendMode);

	/**
	 * @brief Points the viewport, the projection and the cull bounds at a view.
	 *
	 * @param view View to draw through; must outlive its use.
	 * @param width Active target's width in pixels.
	 * @param height Active target's height in pixels.
	 */
	void applyView(const View& view, int width, int height);

	/**
	 * @brief Binds a texture and a custom shader ahead of a draw call, batched or immediate.
	 *
	 * Binds `texture` (or the white texture if empty/invalid) to unit 0, then binds `customShader`
	 * and sets its `u_ViewProjection` and `u_Texture` uniforms.
	 *
	 * @param customShader Custom shader to bind; must be valid.
	 * @param texture Texture to sample, or an empty pointer to use the white texture.
	 * @param blendMode Blend mode the draw is about to use; its `premultiplyTexels` flag sets the
	 * shader's `u_PremultiplyTexels` uniform when the shader declares one.
	 */
	void bindCustomShader(const std::shared_ptr<Shader>& customShader,
			const std::shared_ptr<Texture2D>& texture, const BlendMode& blendMode);

	/**
	 * @brief Translates a blend mode to `GL_BLEND`-related state and applies it via
	 * `glBlendFuncSeparate`/`glBlendEquationSeparate`.
	 *
	 * Called right before every draw call (batched or immediate), the same as
	 * `bindDefaultShader` -- see the note on that pattern in `RenderWindow.cpp`.
	 *
	 * @param blendMode Blend mode to apply.
	 */
	void applyBlendMode(const BlendMode& blendMode);

	/**
	 * @brief Draws a single quad immediately with a custom shader, bypassing the quad batch.
	 *
	 * Flushes any pending batched quads first, to preserve draw order.
	 *
	 * @param transform Local-to-world transform.
	 * @param size Local width and height of the quad.
	 * @param color Tint color.
	 * @param texture Texture to sample, or an empty pointer to use the white texture.
	 * @param customShader Custom shader to draw with; must be valid.
	 * @param blendMode Blend mode to draw this quad with.
	 * @param texCoordMin Texture coordinate at the `(0, 0)` local corner.
	 * @param texCoordMax Texture coordinate at the `(size.x, size.y)` local corner.
	 */
	void drawQuadImmediate(const Mat4& transform, const Vec2& size, const Color& color,
			const std::shared_ptr<Texture2D>& texture, const std::shared_ptr<Shader>& customShader,
			const BlendMode& blendMode, const Vec2& texCoordMin, const Vec2& texCoordMax);

	/**
	 * @brief Grows the primitive vertex array/buffer to hold at least `vertexCount` vertices,
	 * rebuilding them if the current capacity falls short.
	 *
	 * Unlike the quad and circle buffers, a `PrimitiveArray` has no fixed upper size, so this
	 * buffer grows on demand -- monotonically, so a later smaller call reuses the largest capacity
	 * seen so far -- instead of being sized once in `initRenderer`.
	 *
	 * @param vertexCount Vertex count the buffer must be able to hold.
	 */
	void ensurePrimitiveCapacity(uint32_t vertexCount);

	/**
	 * @brief Grows a `PrimitiveCache`'s own vertex array/buffer to hold at least `vertexCount`
	 * vertices, rebuilding them if the current capacity falls short.
	 *
	 * The per-cache counterpart to `ensurePrimitiveCapacity`, which grows the single scratch buffer
	 * shared by every `drawPrimitives` call instead -- a cache needs its own buffer precisely so its
	 * contents survive between draws rather than being overwritten by some other primitive drawn in
	 * between.
	 *
	 * @param cache Cache whose buffer must be grown.
	 * @param vertexCount Vertex count the buffer must be able to hold.
	 */
	void ensureCacheCapacity(PrimitiveCache& cache, uint32_t vertexCount);

	/**
	 * @brief Reclaims a scratch vertex buffer's capacity once it has stayed far larger than what it
	 * has actually been asked to hold for a while.
	 *
	 * `std::vector::resize` never shrinks capacity on its own, so a single call with a large vertex
	 * count (a `PrimitiveArray` built from GeoJSON-scale geometry, for instance) would otherwise
	 * leave a scratch buffer at that peak size for the rest of the window's lifetime even once every
	 * later call only needs a few hundred vertices. Gated on consecutive oversized calls rather than
	 * firing the instant the buffer looks oversized, so one that is oversized for a single call and
	 * needed again the next isn't thrashed between shrinking and regrowing. Used by both
	 * `drawPrimitives` overloads, on `primitiveVerticesBase` and `cacheVerticesScratch`
	 * respectively.
	 *
	 * @param scratch Buffer to consider shrinking; already resized to `neededCount` by the caller.
	 * @param consecutiveOversizedFrames Running count of consecutive oversized calls for this
	 * buffer, owned by the caller and reset to 0 whenever this shrinks or the buffer isn't oversized.
	 * @param neededCount Vertex count the caller actually needed this call.
	 */
	static void shrinkScratchIfOversized(std::vector<Vertex2D>& scratch,
			uint32_t& consecutiveOversizedFrames, std::size_t neededCount);

	/**
	 * @brief Binds the batch's shader -- the default one, or the custom one every quad in it was
	 * submitted with -- applies the batch's blend mode, uploads the pending quad batch and issues its
	 * draw call.
	 */
	void flushQuadBatch();

	/**
	 * @brief Flushes the pending batch only if it is a custom-shader one, leaving a default-shader
	 * batch to keep accumulating.
	 *
	 * Called on both sides of a drawable's own draw -- see `draw(const Drawable&, const
	 * RenderStates&)` for why a custom-shader batch may not outlive it.
	 */
	void flushCustomShaderBatch();

	/**
	 * @brief Resets the CPU-side quad batch, releasing its texture slots, so new quads can be appended.
	 */
	void startQuadBatch();

	/**
	 * @brief Flushes and restarts the quad batch if the incoming quad doesn't fit in it.
	 *
	 * A restarted (or still-empty) batch adopts `blendMode` and `customShader` as the ones every
	 * quad accumulated into it from now on will be drawn with, until the batch is next flushed.
	 *
	 * @param texture Texture the incoming quad uses. Under the default shader it only costs a slot if
	 * the batch doesn't already hold it; under a custom shader the batch holds exactly one texture,
	 * on unit 0, so a different one flushes it first.
	 * @param blendMode Blend mode the incoming quad uses, which flushes the batch first if it
	 * differs from the one already accumulated.
	 * @param customShader Shader the incoming quad is drawn with, or an empty/invalid pointer for the
	 * default one; one batch is one draw call, so a different shader flushes it first.
	 */
	void nextQuadBatchIfFull(const std::shared_ptr<Texture2D>& texture, const BlendMode& blendMode,
			const std::shared_ptr<Shader>& customShader = nullptr);

	/**
	 * @brief Looks up the slot a texture is already bound to in the current batch.
	 *
	 * @param texture Texture to look for.
	 * @return Its slot index, or -1 if it isn't in the batch yet.
	 */
	int findTextureSlot(const Texture2D& texture) const;

	/**
	 * @brief Finds the texture's existing slot in the current batch, or assigns it a new one.
	 *
	 * @param texture Texture to look up or assign; an empty or invalid pointer resolves to the white
	 * texture in slot 0.
	 * @return The texture's slot index, to be written as a vertex's `texIndex`.
	 */
	float resolveTextureSlot(const std::shared_ptr<Texture2D>& texture);

	GLFWwindow* nativeWindow;
	bool vSync;

	/* Cached rather than queried from GLFW on every getWidth()/getHeight() call; kept in sync by
	 * framebufferSizeCallback and initialized once in create(). */
	int framebufferWidth = 0;
	int framebufferHeight = 0;

	/* Whether the window is currently fullscreen, and the windowed position/size to restore when
	 * leaving it -- glfwSetWindowMonitor doesn't remember either on its own. windowedX/Y/Width/Height
	 * are captured by setFullscreen right before switching to fullscreen, so they always hold the
	 * window's most recent windowed geometry rather than whatever WindowProps started it at. */
	bool fullscreen = false;
	int windowedX = 0;
	int windowedY = 0;
	int windowedWidth = 0;
	int windowedHeight = 0;

	/* Frame rate cap: 0 means uncapped. lastFrameTime is the timestamp display() last finished at
	 * (glfwGetTime()), used to measure how long the just-finished frame took before deciding how
	 * long to sleep. */
	uint32_t framerateLimit;
	double lastFrameTime;

	/* Declared in this order: maxVertices and maxIndices are derived from maxQuads in the member
	 * initializer list, which runs in declaration order. */
	uint32_t maxQuads;
	uint32_t maxVertices;
	uint32_t maxIndices;

	static int windowCount;
	static bool glfwInitialized;
	static const RenderWindow* currentContextWindow;

	/* Every currently open window, so joystickCallback (one process-wide GLFW callback, unlike the
	 * rest which are per-window) can broadcast a gamepad connect/disconnect into each one's own
	 * eventQueue -- see that callback's documentation. Appended to on a successful create(), erased
	 * from in shutdown(), the same lifetime windowCount tracks. */
	static std::vector<RenderWindow*> liveWindows;

	/* Identifies this window's GL context, unique for the process (an address would be reused by a
	 * later window). 0 until create() succeeds. PrimitiveCache records it to notice a window change. */
	static uint64_t nextContextId;
	uint64_t contextId = 0;

	std::shared_ptr<Shader> shader;
	View currentView;
	View defaultView;

	/* The view the next flush should project with: &currentView for the window, or the address of
	 * a RenderTexture's own view while it is the active target -- see bindRenderTarget. A pointer
	 * rather than a copy so that a view mutation (always flushed first, see setView) is picked up
	 * without needing to separately resync this field. */
	const View* activeRenderView;

	/* World-space axis-aligned bounding box of whichever view activeRenderView currently points at,
	 * kept in sync by updateCullBounds. drawQuad/drawCircle/drawPrimitives test a shape's own
	 * transformed AABB against this before doing any batch/geometry work, skipping it entirely when
	 * the two don't overlap -- see isBoundsVisible. Starts unbounded so that a window whose
	 * constructor bailed out before updateCullBounds still answers isVisible sensibly (cull
	 * nothing) instead of from a zero-sized box at the origin. */
	Vec2 cullBoundsMin;
	Vec2 cullBoundsMax;

	/* Width/height (in pixels/texels) of whichever target bindRenderTarget last bound. Height is what
	 * applyScissor flips scissorRect's Y against, since that flip depends on whichever target is
	 * currently active; both are what readPixels/writePixels clamp their rectangle to. Default to 0
	 * for a window that failed to create; the constructor sets them to the real framebuffer size on
	 * success, so a setScissor() before the first clear()/display() still flips correctly. */
	int activeRenderTargetWidth = 0;
	int activeRenderTargetHeight = 0;

	/* Framebuffer bindRenderTarget last bound (0 for the window's own). */
	uint32_t activeFramebufferId = 0;

	/* Framebuffer whose stencil buffer holds the active exact-shape clip mask (set by a positive
	 * endClipMaskBuild), or empty while no clip is active. bindRenderTarget enables GL_STENCIL_TEST
	 * only while this is the bound target. */
	std::optional<uint32_t> clipMaskFramebuffer;

	/* Depth (layer count) of the clip mask held by clipMaskFramebuffer: the stencil value of every
	 * pixel still inside the clip. drawTrianglesSingleCoverage builds on it. */
	int clipMaskDepth = 0;

	uint64_t clearCount = 0;

	/* Rectangle passed to setScissor, in top-left-origin, Y-down pixels of the active render target;
	 * empty while the scissor test is disabled (the default, or after resetScissor). */
	std::optional<IntRect> scissorRect;

	/* Filled by the GLFW callbacks registered in create(), drained by pollEvent(). */
	std::queue<Event> eventQueue;

	std::shared_ptr<VertexArray> quadVertexArray;
	std::shared_ptr<VertexBuffer> quadVertexBuffer;
	std::vector<Vertex2D> quadVertexBufferBase;
	uint32_t quadVertexCount;
	uint32_t quadIndexCount;

	/* Dedicated, exactly-4-vertices buffer for drawQuadImmediate, sharing quadVertexArray's index
	 * buffer: reusing quadVertexBuffer there would orphan its whole maxQuads-sized capacity (up to
	 * 1.12 MB at the default 10000 quads) to upload 4 vertices. */
	std::shared_ptr<VertexArray> immediateQuadVertexArray;
	std::shared_ptr<VertexBuffer> immediateQuadVertexBuffer;

	/* The blend mode every quad accumulated in the current batch is drawn with; set by
	 * nextQuadBatchIfFull whenever the batch is (re)started, applied by flushQuadBatch. */
	BlendMode currentBatchBlendMode;

	/* The custom shader every quad accumulated in the current batch is drawn with, and the single
	 * texture that batch samples through u_Texture on unit 0 -- both empty while the batch belongs to
	 * the default shader, which uses the textureSlots array instead. Set by nextQuadBatchIfFull when
	 * the batch is (re)started, released by startQuadBatch. */
	std::shared_ptr<Shader> currentBatchShader;
	std::shared_ptr<Texture2D> currentBatchTexture;

	/* True while a drawable's own draw() runs, which is the only window in which drawQuad may defer a
	 * custom-shader quad into the batch rather than drawing it immediately -- see draw(const
	 * Drawable&, const RenderStates&). */
	bool insideDrawableDraw = false;

	std::array<std::shared_ptr<Texture2D>, MAX_TEXTURE_SLOTS> textureSlots;
	uint32_t textureSlotIndex;
	std::shared_ptr<Texture2D> whiteTexture;

	std::shared_ptr<VertexArray> circleVertexArray;
	std::shared_ptr<VertexBuffer> circleVertexBuffer;

	/* Sized once in initRenderer and reused: building it per call allocated and freed once per circle
	 * per frame, on the hot path. */
	std::vector<Vertex2D> circleVertices;

	/* Lazily created and grown by ensurePrimitiveCapacity, unlike the quad/circle buffers which are
	 * sized once in initRenderer -- a PrimitiveArray has no equivalent of maxQuads/MAX_CIRCLE_POINTS
	 * bounding how many vertices it can hold. */
	std::shared_ptr<VertexArray> primitiveVertexArray;
	std::shared_ptr<VertexBuffer> primitiveVertexBuffer;
	uint32_t primitiveVertexCapacity = 0;

	/* Reused across drawPrimitives calls the same way quadVertexBufferBase/circleVertices are. Grown
	 * by resize() as needed; resize() never shrinks capacity on its own, so a single call with a huge
	 * count (large PrimitiveArray/GeoJSON-style geometry) would otherwise leave this at that peak size
	 * for the window's whole lifetime -- consecutiveOversizedFrames tracks how long it has stayed far
	 * bigger than what recent calls actually need, so shrinkScratchIfOversized can reclaim it. */
	std::vector<Vertex2D> primitiveVerticesBase;
	uint32_t primitiveVerticesOversizedFrames = 0;

	/* Shared scratch for the PrimitiveCache overload of drawPrimitives, standing in for what used to
	 * be a std::vector<uint8_t> owned by each PrimitiveCache: that copy only ever needed to survive
	 * the span between building it and uploading it, so every cache paid for a permanent CPU-side
	 * duplicate of its GPU data for no reason. One shared buffer here does the same job and is
	 * reclaimed under the same policy as primitiveVerticesBase. */
	std::vector<Vertex2D> cacheVerticesScratch;
	uint32_t cacheVerticesOversizedFrames = 0;
};

} /* namespace gl2d */

#endif /* RENDERWINDOW_HPP_ */
