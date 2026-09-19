#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdint>
#include <vector>

/* Written when TextureAtlas was added: it packs separately-authored images (files, ImageData
 * buffers, crops of another file) into one shared runtime texture via a shelf packer, uploading
 * each placement through Texture2D::setSubData rather than re-uploading the whole atlas per image.
 * Checks: solid-color images land at distinct, non-overlapping rectangles and sample back with the
 * right color once drawn; a crop pulled out of a larger file (assets/texture-atlas.png) packs
 * correctly; failures (an oversized image, a full atlas, an out-of-bounds crop) are rejected without
 * disturbing what was already packed; and re-adding under an existing name repoints it rather than
 * leaving the old rectangle reachable. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void readPixel(int x, int y, int windowHeight, unsigned char out[4]) {
	glReadPixels(x, windowHeight - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static gl2d::ImageData solidImage(uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b,
		uint8_t a = 255) {
	gl2d::ImageData image(static_cast<int>(width), static_cast<int>(height));
	for (uint32_t i = 0; i < width * height; ++i) {
		image.data[i * 4 + 0] = r;
		image.data[i * 4 + 1] = g;
		image.data[i * 4 + 2] = b;
		image.data[i * 4 + 3] = a;
	}
	return image;
}

int main() {
	const int SIZE = 200;
	gl2d::RenderWindow window(gl2d::WindowProps("TextureAtlas", SIZE, SIZE));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	std::printf("Packing:\n");
	gl2d::TextureAtlas atlas(64, 1);
	check("backing texture is valid", atlas.getTexture() && atlas.getTexture()->isValid());
	check("backing texture is 64x64", atlas.getTexture()->getWidth() == 64 && atlas.getTexture()->getHeight() == 64);

	gl2d::ImageData red = solidImage(16, 16, 255, 0, 0);
	gl2d::ImageData green = solidImage(10, 20, 0, 255, 0);

	check("first image packs", atlas.addImage("red", red));
	check("second image packs", atlas.addImage("green", green));

	const gl2d::IntRect* redRect = atlas.getRegion("red");
	const gl2d::IntRect* greenRect = atlas.getRegion("green");
	check("packed region exists for \"red\"", redRect != nullptr);
	check("packed region exists for \"green\"", greenRect != nullptr);
	check("an unknown name has no region", atlas.getRegion("blue") == nullptr);

	bool sameSize = redRect && redRect->width == 16 && redRect->height == 16;
	check("\"red\" rectangle keeps the source image's size", sameSize);
	bool greenSize = greenRect && greenRect->width == 10 && greenRect->height == 20;
	check("\"green\" rectangle keeps the source image's size", greenSize);

	bool nonOverlapping = redRect && greenRect
			&& (redRect->left + redRect->width <= greenRect->left
					|| greenRect->left + greenRect->width <= redRect->left
					|| redRect->top + redRect->height <= greenRect->top
					|| greenRect->top + greenRect->height <= redRect->top);
	check("the two rectangles don't overlap", nonOverlapping);

	std::printf("Rendering:\n");
	gl2d::Sprite redSprite(atlas.getTexture());
	if (redRect) redSprite.setTextureRect(*redRect);
	redSprite.setScale(gl2d::Vec2(4.0f, 4.0f));
	redSprite.setPosition(gl2d::Vec2(10.0f, 10.0f));

	gl2d::Sprite greenSprite(atlas.getTexture());
	if (greenRect) greenSprite.setTextureRect(*greenRect);
	greenSprite.setScale(gl2d::Vec2(4.0f, 4.0f));
	greenSprite.setPosition(gl2d::Vec2(100.0f, 10.0f));

	/* Texels (40..55, 40..55) are never packed into, and far enough from both images that linear
	 * filtering can't pull either in. Drawn over white: a cleared (transparent) atlas leaves it white,
	 * driver garbage would not. */
	gl2d::Sprite gapSprite(atlas.getTexture());
	gapSprite.setTextureRect(gl2d::IntRect(40, 40, 16, 16));
	gapSprite.setScale(gl2d::Vec2(4.0f, 4.0f));
	gapSprite.setPosition(gl2d::Vec2(10.0f, 110.0f));

	gl2d::RectangleShape gapBackground(gl2d::Vec2(64.0f, 64.0f));
	gapBackground.setColor(gl2d::Color(255, 255, 255));
	gapBackground.setPosition(gl2d::Vec2(10.0f, 110.0f));

	window.clear(gl2d::Color(0, 0, 0));
	window.draw(redSprite);
	window.draw(greenSprite);
	window.draw(gapBackground);
	window.draw(gapSprite);
	/* Forces the batch out without display(), which would swap the buffer being read back. */
	window.setView(window.getView());
	glFinish();

	unsigned char pixel[4] = {0, 0, 0, 0};
	readPixel(10 + 16, 10 + 16, SIZE, pixel);
	check("the red sprite reads back red", pixel[0] == 255 && pixel[1] == 0 && pixel[2] == 0);

	readPixel(100 + 16, 10 + 16, SIZE, pixel);
	check("the green sprite reads back green", pixel[0] == 0 && pixel[1] == 255 && pixel[2] == 0);

	readPixel(10 + 32, 110 + 32, SIZE, pixel);
	check("untouched atlas texels are transparent (the white behind shows)",
			pixel[0] == 255 && pixel[1] == 255 && pixel[2] == 255);

	std::printf("Cropping from a file:\n");
	/* A 170x182 tree, cropped straight out of the platformer atlas asset without ever building a
	 * Texture2D for the whole 800x367 file. A separate, larger atlas: the tree alone wouldn't fit
	 * the 64x64 one used above. */
	gl2d::TextureAtlas propsAtlas(256, 1);
	check("a crop from an existing file packs", propsAtlas.addImage("tree", "assets/texture-atlas.png",
			gl2d::IntRect(446, 91, 170, 182)));
	const gl2d::IntRect* treeRect = propsAtlas.getRegion("tree");
	check("the crop keeps sourceRect's size", treeRect && treeRect->width == 170 && treeRect->height == 182);

	check("an out-of-bounds crop is rejected", !propsAtlas.addImage("bad-crop", "assets/texture-atlas.png",
			gl2d::IntRect(700, 300, 200, 200)));
	check("a rejected crop leaves no region behind", propsAtlas.getRegion("bad-crop") == nullptr);

	check("a missing file is rejected", !propsAtlas.addImage("missing", "assets/does-not-exist.png"));

	std::printf("Failure paths:\n");
	gl2d::TextureAtlas tiny(32, 0);
	gl2d::ImageData oversized = solidImage(64, 64, 0, 0, 255);
	check("an image larger than the atlas is rejected", !tiny.addImage("big", oversized));
	check("a rejected oversized image leaves no region behind", tiny.getRegion("big") == nullptr);

	gl2d::ImageData quarter = solidImage(32, 16, 0, 0, 255);
	check("a first exact-fit row packs", tiny.addImage("row0", quarter));
	check("atlas becomes full after two rows", tiny.addImage("row1", quarter));
	check("a third row no longer fits", !tiny.addImage("row2", quarter));
	check("the failed pack leaves earlier regions intact", tiny.getRegion("row0") != nullptr
			&& tiny.getRegion("row1") != nullptr);

	gl2d::ImageData truncated = solidImage(8, 8, 0, 0, 255);
	truncated.data.resize(10);
	/* An empty atlas, so that only the buffer-size check can reject it: `tiny` is full by now. */
	gl2d::TextureAtlas roomy(32, 0);
	check("an ImageData whose buffer no longer matches its size is rejected",
			!roomy.addImage("truncated", truncated));
	check("...and leaves no region behind", roomy.getRegion("truncated") == nullptr);

	gl2d::TextureAtlas shelf(32, 0);
	check("a 20x10 image opens the first row", shelf.addImage("wide", solidImage(20, 10, 255, 0, 0)));
	check("an image fitting neither the row nor a new one is rejected",
			!shelf.addImage("tall", solidImage(16, 30, 255, 0, 0)));
	check("a later image still fits at the end of the first row",
			shelf.addImage("small", solidImage(12, 10, 255, 0, 0)));
	const gl2d::IntRect* smallRect = shelf.getRegion("small");
	check("...at (20, 0), the rejected image having left the row open",
			smallRect && smallRect->left == 20 && smallRect->top == 0);

	std::printf("Extrusion:\n");
	{
		/* A 2x2 image with a different color per texel, extruded by 2: every texel around it must
		 * repeat the image texel it is nearest to, corners included. */
		gl2d::TextureAtlas extruded(16, 0, 2);
		gl2d::ImageData quad(2, 2);
		const uint8_t QUAD_COLORS[4][4] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255},
				{255, 255, 255, 255}};
		for (int i = 0; i < 4; ++i) {
			for (int c = 0; c < 4; ++c) {
				quad.data[static_cast<std::size_t>(i * 4 + c)] = QUAD_COLORS[i][c];
			}
		}
		check("an extruded image packs", extruded.addImage("quad", quad));
		const gl2d::IntRect* quadRect = extruded.getRegion("quad");
		check("its region excludes the border: (2, 2, 2, 2)", quadRect && *quadRect == gl2d::IntRect(2, 2, 2, 2));

		check("the next image is placed past the first one's border",
				extruded.addImage("next", solidImage(1, 1, 0, 0, 0)));
		const gl2d::IntRect* nextRect = extruded.getRegion("next");
		check("...at (8, 2)", nextRect && nextRect->left == 8 && nextRect->top == 2);

		std::vector<uint8_t> texels(16 * 16 * 4);
		extruded.getTexture()->bind();
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
		auto texelIs = [&](int x, int y, int colorIndex) {
			const uint8_t* texel = &texels[static_cast<std::size_t>(y * 16 + x) * 4];
			return texel[0] == QUAD_COLORS[colorIndex][0] && texel[1] == QUAD_COLORS[colorIndex][1]
					&& texel[2] == QUAD_COLORS[colorIndex][2] && texel[3] == QUAD_COLORS[colorIndex][3];
		};
		check("the image itself is uploaded unchanged", texelIs(2, 2, 0) && texelIs(3, 2, 1)
				&& texelIs(2, 3, 2) && texelIs(3, 3, 3));
		check("edges repeat outward (left, right, above, below)", texelIs(0, 2, 0) && texelIs(5, 2, 1)
				&& texelIs(3, 0, 1) && texelIs(2, 5, 2));
		check("corners repeat the corner texel", texelIs(0, 0, 0) && texelIs(5, 0, 1)
				&& texelIs(0, 5, 2) && texelIs(5, 5, 3));

		gl2d::TextureAtlas small(16, 0, 2);
		check("an image fitting the atlas only without its border is rejected",
				!small.addImage("big", solidImage(14, 14, 0, 0, 255)));
	}

	std::printf("Re-adding a name:\n");
	gl2d::ImageData blue = solidImage(4, 4, 0, 0, 255);
	gl2d::TextureAtlas rename(32, 0);
	check("first add under \"a\" packs", rename.addImage("a", blue));
	const gl2d::IntRect* firstRect = rename.getRegion("a");
	gl2d::IntRect firstRectCopy = firstRect ? *firstRect : gl2d::IntRect();
	check("second add under the same name packs elsewhere", rename.addImage("a", solidImage(4, 4, 0, 255, 255)));
	const gl2d::IntRect* secondRect = rename.getRegion("a");
	check("the name now points at the new rectangle", secondRect && *secondRect != firstRectCopy);

	std::printf("\n%d check(s) failed\n", failures);
	return failures == 0 ? 0 : 1;
}
