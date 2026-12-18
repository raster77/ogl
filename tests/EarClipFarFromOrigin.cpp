/* triangulatePolygonWithHoles must fill a small polygon whose coordinates are large.
 *
 * The winding direction came from a shoelace sum over absolute coordinates in float: tens of kilometres from
 * the origin, the products round by more than a small polygon's area, so the sign was random, the ring was
 * forced the wrong way round and no ear could be found. Found on map buildings, reproduced here on one of them.
 *
 * Also covers two hole bridging failures found on the same map: the ray looking for a bridge was cast
 * ten thousandths of the ordinate away from the hole (metres at these coordinates), and a bridge could leave from
 * the wrong copy of a vertex already used by another bridge.
 *
 * Also covers a hole touching its outline, where clipping ears across the doubled vertices covers the hole.
 *
 * No GL context needed. */
#include "gl2d/Canvas.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using gl2d::Vec2;

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-78s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static double trianglesArea(const std::vector<Vec2>& t) {
	double sum = 0.0;
	for (std::size_t i = 0; i + 2 < t.size(); i += 3) {
		sum += std::fabs(static_cast<double>(t[i + 1].x - t[i].x) * (t[i + 2].y - t[i].y)
				- static_cast<double>(t[i + 2].x - t[i].x) * (t[i + 1].y - t[i].y)) / 2.0;
	}
	return sum;
}

int main() {
	const std::vector<Vec2> building = {Vec2(35443.7148f, 52536.7344f), Vec2(35453.4102f, 52539.1953f),
			Vec2(35452.9414f, 52532.9961f), Vec2(35445.8398f, 52530.4336f)};
	const std::vector<Vec2> triangles = gl2d::triangulatePolygonWithHoles(building, {});
	std::printf("small quadrilateral far from the origin:\n");
	check("2 triangles", triangles.size() / 3 == 2);
	check("the triangles cover the quadrilateral", std::fabs(trianglesArea(triangles) - 54.6) < 0.5);

	const std::vector<Vec2> outer = {Vec2(35000, 52000), Vec2(35100, 52000), Vec2(35100, 52100), Vec2(35000, 52100)};
	const std::vector<Vec2> hole = {Vec2(35040, 52040), Vec2(35060, 52040), Vec2(35060, 52060), Vec2(35040, 52060)};
	const std::vector<const std::vector<Vec2>*> oneHole = {&hole};
	std::printf("square with a hole far from the origin:\n");
	check("the triangles add up to the square minus the hole",
			std::fabs(trianglesArea(gl2d::triangulatePolygonWithHoles(outer, oneHole)) - 9600.0) < 0.5);

	const std::vector<Vec2> nearHole0 = {Vec2(-13495.8516f, -41103.9688f), Vec2(-13412.6182f, -41089.7852f), Vec2(-13408.7217f, -41116.0312f), Vec2(-13490.8535f, -41129.8398f)};
	const std::vector<Vec2> nearHole1 = {Vec2(-13448.9307f, -41096.0898f), Vec2(-13444.5f, -41121.5039f), Vec2(-13429.6836f, -41118.9141f), Vec2(-13434.1143f, -41093.4961f)};
	const std::vector<const std::vector<Vec2>*> nearHoleHoles = {&nearHole1};
	std::printf("hole whose bridge ray must be cast at its own height:\n");
	check("the triangles add up to the outline minus its holes",
			std::fabs(trianglesArea(gl2d::triangulatePolygonWithHoles(nearHole0, nearHoleHoles)) - 1828.8) < 1.0);

	const std::vector<Vec2> sharedBridge0 = {Vec2(-18322.6758f, -31232.5879f), Vec2(-18312.3242f, -31229.6094f), Vec2(-18303.2949f, -31227.0195f), Vec2(-18300.4453f, -31236.3613f), Vec2(-18300.502f, -31258.9883f), Vec2(-18300.4688f, -31276.6582f), Vec2(-18305.3223f, -31276.623f), Vec2(-18310.209f, -31276.5898f), Vec2(-18314.5723f, -31276.5566f), Vec2(-18319.9375f, -31276.5059f), Vec2(-18320.1484f, -31253.4883f), Vec2(-18320.0703f, -31241.2871f)};
	const std::vector<Vec2> sharedBridge1 = {Vec2(-18317.4766f, -31258.9727f), Vec2(-18315.1055f, -31259.0059f), Vec2(-18315.0391f, -31254.6914f), Vec2(-18317.4551f, -31254.707f)};
	const std::vector<Vec2> sharedBridge2 = {Vec2(-18307.8145f, -31264.9629f), Vec2(-18304.8535f, -31264.8613f), Vec2(-18304.9102f, -31261.6641f), Vec2(-18307.8047f, -31261.6641f)};
	const std::vector<const std::vector<Vec2>*> sharedBridgeHoles = {&sharedBridge1, &sharedBridge2};
	std::printf("holes bridging next to an already used bridge vertex:\n");
	check("the triangles add up to the outline minus its holes",
			std::fabs(trianglesArea(gl2d::triangulatePolygonWithHoles(sharedBridge0, sharedBridgeHoles)) - 910.1) < 1.0);

	const std::vector<Vec2> touching0 = {Vec2(-3082.97095f, -34024.6367f), Vec2(-3071.43823f, -34006.1484f), Vec2(-3066.35107f, -34004.2695f), Vec2(-3064.33618f, -34012.7188f), Vec2(-3057.63477f, -34023.8398f), Vec2(-3048.65112f, -34035.2344f), Vec2(-3037.65283f, -34043.8164f), Vec2(-3067.9541f, -34043.8164f), Vec2(-3091.0083f, -34044.4766f), Vec2(-3091.68726f, -34041.8047f)};
	const std::vector<Vec2> touching1 = {Vec2(-3082.97095f, -34024.6367f), Vec2(-3084.44043f, -34041.5312f), Vec2(-3048.51758f, -34040.8555f), Vec2(-3065.80566f, -34014.3281f)};
	const std::vector<const std::vector<Vec2>*> touchingHoles = {&touching1};
	std::printf("hole touching its outline:\n");
	check("the triangles add up to the outline minus its holes",
			std::fabs(trianglesArea(gl2d::triangulatePolygonWithHoles(touching0, touchingHoles)) - 421.8) < 1.0);

	std::printf(fails == 0 ? "PASS\n" : "FAIL (%d)\n", fails);
	return fails == 0 ? 0 : 1;
}
