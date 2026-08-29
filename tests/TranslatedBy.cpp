#include "gl2d/Math.hpp"
#include <cstdio>
#include <cmath>

/* Written while applying section 2.2 of ../code-review.md. Mat4::translatedBy replaces the full
 * 64-multiplication `transform * Mat4::translate(...)` product both text layout loops ran once per
 * glyph, so what has to be proven is that it produces the *same matrix*, not merely the same
 * translation -- over every affine transform Transformable can build (translate * rotateZ * scale,
 * negative and mirrored scales included). */

/* constexpr, like the rest of Math.hpp: evaluated at compile time or this fails to build. */
static_assert(gl2d::Mat4::translatedBy(gl2d::Mat4::identity(), gl2d::Vec2(3.0f, -4.0f)).getData()[12] == 3.0f);
static_assert(gl2d::Mat4::translatedBy(gl2d::Mat4::identity(), gl2d::Vec2(3.0f, -4.0f)).getData()[13] == -4.0f);

int main() {
	int bad = 0;
	int cases = 0;
	float worst = 0.0f;

	for (float angle = 0.0f; angle < 360.0f; angle += 23.0f) {
		for (float scaleX = -2.0f; scaleX <= 2.0f; scaleX += 0.75f) {
			gl2d::Mat4 transform = gl2d::Mat4::translate(gl2d::Vec3(7.0f, -3.0f, 0.0f))
					* gl2d::Mat4::rotateZ(gl2d::toRadians(angle))
					* gl2d::Mat4::scale(gl2d::Vec3(scaleX, 0.5f, 1.0f));

			for (float x = -5.0f; x <= 5.0f; x += 2.5f) {
				for (float y = -5.0f; y <= 5.0f; y += 2.5f) {
					gl2d::Vec2 translation(x, y);
					gl2d::Mat4 general = transform * gl2d::Mat4::translate(gl2d::Vec3(translation, 0.0f));
					gl2d::Mat4 fast = gl2d::Mat4::translatedBy(transform, translation);

					++cases;
					for (int i = 0; i < 16; ++i) {
						float delta = std::fabs(general.getData()[i] - fast.getData()[i]);
						if (delta > worst) worst = delta;
						if (delta > 1e-5f) { ++bad; break; }
					}
				}
			}
		}
	}

	std::printf("%d cases, %d mismatching, worst element delta %g\n", cases, bad, worst);
	std::printf("%s\n", bad == 0 ? "PASS: Mat4::translatedBy == transform * Mat4::translate" : "FAIL");
	return bad == 0 ? 0 : 1;
}
