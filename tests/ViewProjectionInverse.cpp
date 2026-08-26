/* getInverseViewProjectionMatrix is *derived*, not computed: it relies on the projection built by
 * getViewProjectionMatrix staying purely diagonal. Editing one without the other breaks
 * mapPixelToCoords and nothing else, silently. This checks VP * VP^-1 == identity (both orders)
 * over a grid of views, plus the degenerate and orientation cases.
 *
 * Needs no OpenGL context: it runs anywhere, CI without a display included. */
#include "gl2d/View.hpp"
#include "gl2d/Math.hpp"

#include <cmath>
#include <cstdio>
#include <iterator>

static int fails = 0;
static float worstRelative = 0.0f;
static float worstClipRatio = 0.0f;

/* Deviation from the identity, relative to the largest quantity the product had to cancel: the
 * translation terms carry the center's magnitude, so an absolute epsilon would be meaningless at
 * a center of 10000 and far too loose at a center of 0. */
static void expectIdentity(const char* what, const gl2d::Mat4& product, float scale) {
	const float* m = product.getData();
	float worst = 0.0f;
	int worstIndex = 0;

	for (int i = 0; i < 16; ++i) {
		float expected = (i % 5 == 0) ? 1.0f : 0.0f;
		float relative = std::fabs(m[i] - expected) / scale;
		if (relative > worst) {
			worst = relative;
			worstIndex = i;
		}
	}

	if (worst > worstRelative) {
		worstRelative = worst;
	}

	/* 1e-5 leaves room above the float epsilon (1.19e-07) for the handful of operations involved,
	 * while staying orders of magnitude below any real derivation error. */
	if (worst > 1e-5f) {
		std::printf("  %-46s FAIL (element %d off by %g, relative)\n", what, worstIndex, worst);
		++fails;
	}
}

static void check(const char* what, bool ok) {
	std::printf("  %-46s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) {
		++fails;
	}
}

int main() {
	const float ROTATIONS[] = { 0.0f, 30.0f, 45.0f, 90.0f, 180.0f, -137.0f };
	const float WIDTHS[] = { 2.0f, 800.0f, 12345.0f };
	const float HEIGHTS[] = { 3.0f, 600.0f, 9999.0f };
	const gl2d::Vec2 CENTERS[] = {
		gl2d::Vec2(0.0f, 0.0f),
		gl2d::Vec2(-250.0f, 400.0f),
		gl2d::Vec2(10000.0f, -10000.0f),
	};

	std::printf("VP * VP^-1 == identity over %d views:\n",
			static_cast<int>(std::size(ROTATIONS) * std::size(WIDTHS) * std::size(HEIGHTS)
					* std::size(CENTERS)));

	int views = 0;
	for (float rotation : ROTATIONS) {
		for (float width : WIDTHS) {
			for (float height : HEIGHTS) {
				for (const gl2d::Vec2& center : CENTERS) {
					gl2d::View view(center, gl2d::Vec2(width, height));
					view.setRotation(rotation);

					gl2d::Mat4 forward = view.getViewProjectionMatrix();
					gl2d::Mat4 inverse = view.getInverseViewProjectionMatrix();

					float scale = std::fmax(1.0f, std::fmax(std::fmax(std::fabs(center.x),
							std::fabs(center.y)), std::fmax(width, height)));

					char label[96];
					std::snprintf(label, sizeof(label), "rot %g, size %gx%g, center (%g, %g)",
							rotation, width, height, center.x, center.y);
					expectIdentity(label, forward * inverse, scale);
					expectIdentity(label, inverse * forward, scale);

					/* The round trip mapPixelToCoords/mapCoordsToPixel actually performs: a clip
					 * position back to world, and forward again. Its accuracy is bounded
					 * by how well the view is conditioned, not by the derivation: the
					 * world position carries the center's magnitude, and the way back
					 * divides by the smaller half-extent, so a 2-unit-wide view centered
					 * on 10000 loses about 1e-3 of clip precision to the float mantissa
					 * alone. The tolerance follows that amplification -- a wrong inverse
					 * would miss by O(1), not by an ulp, and the identity check above is
					 * the strict one. */
					float amplification = (std::fmax(std::fabs(center.x), std::fabs(center.y))
							+ std::fmax(width, height) / 2.0f) / (std::fmin(width, height) / 2.0f);
					float clipTolerance = std::fmax(1e-5f, 1e-6f * amplification);

					gl2d::Vec4 clip(0.37f, -0.62f, 0.0f, 1.0f);
					gl2d::Vec4 world = inverse * clip;
					gl2d::Vec4 backAgain = forward * world;
					float clipError = std::fmax(std::fabs(backAgain.x - clip.x),
							std::fabs(backAgain.y - clip.y));

					if (clipError / clipTolerance > worstClipRatio) {
						worstClipRatio = clipError / clipTolerance;
					}
					if (clipError > clipTolerance) {
						std::printf("  %-46s FAIL (clip round trip off by %g, tolerance %g)\n",
								label, clipError, clipTolerance);
						++fails;
					}

					++views;
				}
			}
		}
	}

	std::printf("  %d views, worst relative deviation %g (float epsilon is %g)\n",
			views, worstRelative, 1.1920929e-07f);
	std::printf("  worst clip round trip: %g of its tolerance\n", worstClipRatio);

	/* Orientation: the two matrices must agree on gl2d's screen-like convention, not merely be
	 * inverses of each other. */
	std::printf("Orientation and center:\n");
	gl2d::View view(gl2d::Vec2(100.0f, 50.0f), gl2d::Vec2(200.0f, 100.0f));
	gl2d::Mat4 forward = view.getViewProjectionMatrix();

	gl2d::Vec4 atCenter = forward * gl2d::Vec4(100.0f, 50.0f, 0.0f, 1.0f);
	check("the center maps to the clip origin",
			std::fabs(atCenter.x) < 1e-5f && std::fabs(atCenter.y) < 1e-5f);

	gl2d::Vec4 atTopLeft = forward * gl2d::Vec4(0.0f, 0.0f, 0.0f, 1.0f);
	check("the top-left corner maps to (-1, +1), Y down",
			std::fabs(atTopLeft.x + 1.0f) < 1e-5f && std::fabs(atTopLeft.y - 1.0f) < 1e-5f);

	gl2d::Vec4 worldTopLeft = view.getInverseViewProjectionMatrix()
			* gl2d::Vec4(-1.0f, 1.0f, 0.0f, 1.0f);
	check("and back, through the inverse",
			std::fabs(worldTopLeft.x) < 1e-4f && std::fabs(worldTopLeft.y) < 1e-4f);

	/* A zero extent must give the identity on both sides -- not a projection full of infinities. */
	std::printf("Degenerate views:\n");
	const gl2d::Vec2 DEGENERATE[] = {
		gl2d::Vec2(0.0f, 100.0f),
		gl2d::Vec2(100.0f, 0.0f),
		gl2d::Vec2(0.0f, 0.0f),
	};

	for (const gl2d::Vec2& size : DEGENERATE) {
		gl2d::View degenerate(gl2d::Vec2(7.0f, 9.0f), size);
		degenerate.setRotation(33.0f);

		char label[64];
		std::snprintf(label, sizeof(label), "size %gx%g falls back to identity", size.x, size.y);

		/* Held by value: getData() would otherwise point into a temporary that dies at the
		 * end of the expression. */
		gl2d::Mat4 forwardMatrix = degenerate.getViewProjectionMatrix();
		gl2d::Mat4 inverseMatrix = degenerate.getInverseViewProjectionMatrix();
		const float* f = forwardMatrix.getData();
		const float* i = inverseMatrix.getData();
		bool ok = true;
		for (int k = 0; k < 16; ++k) {
			float expected = (k % 5 == 0) ? 1.0f : 0.0f;
			ok = ok && f[k] == expected && i[k] == expected;
		}
		check(label, ok);
	}

	std::printf("%s\n", fails == 0
			? "PASS: getInverseViewProjectionMatrix inverts getViewProjectionMatrix"
			: "FAIL");
	return fails == 0 ? 0 : 1;
}
