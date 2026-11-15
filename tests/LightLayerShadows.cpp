#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <optional>

static int failures = 0;

/** @brief Reads one pixel of the window, `y` counted from the top as the engine's world is. */
static unsigned char readRed(gl2d::RenderWindow& window, int x, int y) {
	unsigned char pixel[4];
	window.setRenderTarget();
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glReadPixels(x, window.getHeight() - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
	return pixel[0];
}

static void expectNear(const char* what, int actual, int expected, int tolerance) {
	bool ok = std::abs(actual - expected) <= tolerance;
	std::printf("  %-62s %3d  (expected %3d +/- %d)  %s\n", what, actual, expected, tolerance,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/** @brief One frame: a white scene, lit by the layer, composited. */
static void frame(gl2d::RenderWindow& window, gl2d::LightLayer& lighting) {
	window.clear(gl2d::Color::WHITE);
	lighting.render(window, window.getView());
	lighting.composite(window);
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("LightLayerShadows", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::LightLayer lighting(200, 200);
	lighting.setAmbientColor(gl2d::Color::BLACK);

	/* Intensity 3 with a 0.5 falloff saturates everywhere inside the radius a point is tested at,
	 * so lit reads 255 and the test is about shadow versus no shadow, not about the falloff curve. */
	gl2d::Light light(90.0f, gl2d::Color::WHITE);
	light.setPosition(gl2d::Vec2(100.0f, 100.0f));
	light.setIntensity(3.0f);
	light.setFalloff(0.5f);
	lighting.addLight(light);

	/* A box straight to the light's right, x 130..150, y 90..110. The wedge behind it is bounded by
	 * the rays through its corners: at x = 170 it spans y = 53..147. */
	gl2d::Occluder box;
	box.setAsRectangle(gl2d::Vec2(20.0f, 20.0f));
	box.setPosition(gl2d::Vec2(130.0f, 90.0f));
	lighting.addOccluder(box);
	lighting.addOccluder(box); /* a second add must not count twice */

	if (lighting.getOccluderCount() != 1) {
		std::printf("FAIL: addOccluder added the same occluder twice\n");
		++failures;
	}

	frame(window, lighting);
	expectNear("behind the box, in its shadow: dark", readRed(window, 170, 100), 0, 2);
	expectNear("beside the shadow, same distance from the light: lit", readRed(window, 100, 160), 255, 2);
	expectNear("inside the box, in front of its far edge: still lit", readRed(window, 140, 100), 255, 2);
	expectNear("in front of the box: lit", readRed(window, 120, 100), 255, 2);

	/* The shadow takes away the shadowed light's contribution only: a second light on the far side
	 * of the box, with nothing in between, still lights the spot the first one cannot reach. */
	gl2d::Light other(40.0f, gl2d::Color::WHITE);
	other.setPosition(gl2d::Vec2(180.0f, 100.0f));
	other.setIntensity(3.0f);
	other.setFalloff(0.5f);
	lighting.addLight(other);
	frame(window, lighting);
	expectNear("a second light still reaches the first one's shadow", readRed(window, 170, 100), 255, 2);
	lighting.removeLight(other);

	light.setCastShadows(false);
	frame(window, lighting);
	expectNear("a light that casts no shadows shines through the box", readRed(window, 170, 100), 255, 2);
	light.setCastShadows(true);

	lighting.removeOccluder(box);
	frame(window, lighting);
	expectNear("with the occluder removed the spot is lit again", readRed(window, 170, 100), 255, 2);
	lighting.addOccluder(box);

	/* Winding must not matter: the same box listed the other way round shadows the same spot. */
	gl2d::Occluder reversed(4);
	reversed.setPoint(0, gl2d::Vec2(0.0f, 0.0f));
	reversed.setPoint(1, gl2d::Vec2(0.0f, 20.0f));
	reversed.setPoint(2, gl2d::Vec2(20.0f, 20.0f));
	reversed.setPoint(3, gl2d::Vec2(20.0f, 0.0f));
	reversed.setPosition(gl2d::Vec2(130.0f, 90.0f));
	lighting.clearOccluders();
	lighting.addOccluder(reversed);
	frame(window, lighting);
	expectNear("a box wound the other way casts the same shadow", readRed(window, 170, 100), 0, 2);

	/* A parent's transform reaches the occluder, as it does a shape. */
	gl2d::Transformable parent;
	parent.setPosition(gl2d::Vec2(130.0f, 90.0f));
	gl2d::Occluder child;
	child.setAsRectangle(gl2d::Vec2(20.0f, 20.0f));
	child.setParent(&parent);
	lighting.clearOccluders();
	lighting.addOccluder(child);
	frame(window, lighting);
	expectNear("an occluder follows its parent's transform", readRed(window, 170, 100), 0, 2);

	/* A light standing inside an occluder ignores it: from there every edge faces away, and the
	 * volumes would otherwise blanket the whole light. */
	gl2d::Occluder crate;
	crate.setAsRectangle(gl2d::Vec2(60.0f, 60.0f));
	crate.setPosition(gl2d::Vec2(70.0f, 70.0f)); /* the light at (100, 100) is inside it */
	lighting.clearOccluders();
	lighting.addOccluder(crate);
	frame(window, lighting);
	expectNear("a light inside an occluder still lights past it", readRed(window, 150, 100), 255, 2);

	/* blocksBody darkens the polygon's own area too, where the default leaves it lit. */
	box.setBlocksBody(true);
	lighting.clearOccluders();
	lighting.addOccluder(box);
	frame(window, lighting);
	expectNear("blocksBody: the box's own area is dark", readRed(window, 140, 100), 0, 2);
	expectNear("blocksBody: in front of the box is still lit", readRed(window, 120, 100), 255, 2);
	box.setBlocksBody(false);

	/* An L-shaped (concave) occluder with a dark body: the triangulation must leave the notch lit.
	 * Local points (0,0) (40,0) (40,20) (20,20) (20,40) (0,40), placed at (20, 70): the notch is world
	 * x 40..60, y 90..110, open towards the light at (100, 100). */
	gl2d::Occluder ell(6);
	ell.setPoint(0, gl2d::Vec2(0.0f, 0.0f));
	ell.setPoint(1, gl2d::Vec2(40.0f, 0.0f));
	ell.setPoint(2, gl2d::Vec2(40.0f, 20.0f));
	ell.setPoint(3, gl2d::Vec2(20.0f, 20.0f));
	ell.setPoint(4, gl2d::Vec2(20.0f, 40.0f));
	ell.setPoint(5, gl2d::Vec2(0.0f, 40.0f));
	ell.setPosition(gl2d::Vec2(20.0f, 70.0f));
	ell.setBlocksBody(true);
	lighting.clearOccluders();
	lighting.addOccluder(ell);
	frame(window, lighting);
	expectNear("a concave occluder's arm is dark", readRed(window, 30, 80), 0, 2);
	expectNear("a concave occluder's notch is lit", readRed(window, 50, 100), 255, 2);

	/* Soft shadows: the hard edge becomes a ramp. The edge of the box's shadow at x = 160 is at
	 * y = 80 (the ray through the box's corner (130, 90) has slope -1/3); deep inside and well outside it, a blur 10 pixels wide changes nothing. */
	lighting.clearOccluders();
	lighting.addOccluder(box);
	light.setShadowSoftness(10.0f);
	frame(window, lighting);
	int onEdge = readRed(window, 160, 80);
	std::printf("  %-62s %3d  (expected strictly between 20 and 250)  %s\n",
			"soft shadows: a pixel on the shadow's edge is half lit", onEdge,
			(onEdge > 20 && onEdge < 250) ? "OK" : "FAIL");
	if (!(onEdge > 20 && onEdge < 250)) ++failures;
	expectNear("soft shadows: deep in the shadow is still dark", readRed(window, 160, 100), 0, 6);
	expectNear("soft shadows: well outside the shadow is still lit", readRed(window, 100, 160), 255, 2);
	light.setShadowSoftness(0.0f);

	/* A light near the edge of the map: its box is clipped to the map, and nothing is lost. */
	light.setPosition(gl2d::Vec2(10.0f, 100.0f));
	box.setPosition(gl2d::Vec2(40.0f, 90.0f));
	frame(window, lighting);
	expectNear("a light at the map's edge still lights its side", readRed(window, 25, 100), 255, 2);
	expectNear("a light at the map's edge casts its shadow", readRed(window, 80, 100), 0, 2);
	light.setPosition(gl2d::Vec2(100.0f, 100.0f));
	box.setPosition(gl2d::Vec2(130.0f, 90.0f));

	/* The caller's scissor is suspended for render() -- it would crop the ambient fill -- and put
	 * back afterwards. The first frame fills the light map with 200 so a cropped second fill would
	 * show as a stale 200. */
	lighting.setAmbientColor(gl2d::Color(200, 200, 200));
	frame(window, lighting);
	lighting.setAmbientColor(gl2d::Color(50, 50, 50));
	window.clear(gl2d::Color::WHITE);
	window.setScissor(gl2d::IntRect(0, 0, 40, 40));
	lighting.render(window, window.getView());
	std::optional<gl2d::IntRect> after = window.getScissor();
	bool restored = after && *after == gl2d::IntRect(0, 0, 40, 40);
	std::printf("  %-62s %s\n", "render() puts the caller's scissor back", restored ? "OK" : "FAIL");
	if (!restored) ++failures;
	window.resetScissor();
	lighting.composite(window);
	expectNear("render() ignores the caller's scissor for the ambient fill", readRed(window, 190, 190), 50, 2);

	std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
	return failures == 0 ? 0 : 1;
}
