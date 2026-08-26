#include "gl2d/Math.hpp"
#include <cstdio>
#include <cmath>
int main() {
	/* transformPoint2D must give exactly the same result as the general 4x4 product. */
	gl2d::Mat4 t = gl2d::Mat4::translate(gl2d::Vec3(7.0f, -3.0f, 0.0f))
			* gl2d::Mat4::rotateZ(gl2d::toRadians(37.0f))
			* gl2d::Mat4::scale(gl2d::Vec3(2.0f, 0.5f, 1.0f));
	int bad = 0;
	for (float x = -5.0f; x <= 5.0f; x += 2.5f)
		for (float y = -5.0f; y <= 5.0f; y += 2.5f) {
			gl2d::Vec4 general = t * gl2d::Vec4(x, y, 0.0f, 1.0f);
			gl2d::Vec3 fast = gl2d::transformPoint2D(t, x, y);
			if (std::fabs(general.x - fast.x) > 1e-5f || std::fabs(general.y - fast.y) > 1e-5f
					|| std::fabs(general.z - fast.z) > 1e-5f) ++bad;
		}
	std::printf("%s\n", bad == 0 ? "PASS: transformPoint2D == general product" : "FAIL");
	return bad == 0 ? 0 : 1;
}
