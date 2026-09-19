#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <optional>

/*
 * A Star Wars-style opening crawl, built entirely on gl2d::PostProcessChain/ShaderEffect rather than
 * any new 3D/perspective support in the renderer -- see CLAUDE.md's Math.hpp note: gl2d only has
 * Mat4::rotateZ and an orthographic View, no rotateX/rotateY and no perspective projection. The trick
 * is to keep the two problems separate:
 *
 *   1. Scrolling: an ordinary Text/Text is moved upward over time with plain Transformable::setPosition,
 *      exactly like any other 2D animation, and drawn into the chain's scene target -- flat, undistorted,
 *      no perspective involved yet.
 *   2. The perspective look (narrowing into a trapezoid, far lines compressing and fading toward a
 *      vanishing point): a single full-screen ShaderEffect remaps each *output* pixel back into the flat
 *      scene texture through a fixed, time-independent warp. Because the warp is static and the text
 *      underneath it is what moves, the combination reproduces the crawl's signature "slows down and
 *      shrinks as it recedes" look for free -- there is no separate scroll uniform in the shader at all.
 *
 * The warp's vertical remap is a Moebius transform of v_TexCoord.y (see CRAWL_FRAGMENT_SOURCE below)
 * chosen to have no singularities across [0, 1], which is what lets a single tunable (u_Perspective)
 * control the whole effect without ever dividing by zero at the vanishing point.
 *
 * Controls:
 *   F11        toggle fullscreen
 *   Escape     quit
 */

static const char* CRAWL_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Perspective;
uniform float u_NearHalfWidth;
uniform float u_FarHalfWidth;
uniform float u_FogStart;
uniform float u_Time;

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453123);
}

void main()
{
	/* Static starfield, keyed off gl_FragCoord rather than v_TexCoord so it stays screen-locked
	 * (unwarped) behind the receding text, the way the film's backdrop never tilts with the crawl. */
	vec2 starCell = floor(gl_FragCoord.xy / 3.0);
	float starPresent = step(0.996, hash(starCell));
	float twinkle = 0.5 + 0.5 * sin(u_Time * 3.0 + hash(starCell + 7.0) * 6.2831);
	vec3 background = vec3(starPresent * twinkle);

	/* Reparametrizes screen-space depth (v_TexCoord.y: 0 at the bottom/near edge, 1 at the top/vanishing
	 * point -- see the ShaderEffect pass contract) into the crawling plane's own coordinate, v. This
	 * Moebius transform has no singularity anywhere in [0, 1] (denominator only reaches 0 if u_Perspective
	 * and v_TexCoord.y both did, which never happens for u_Perspective > 0), and u_Perspective > 1 is
	 * what gives it the right direction: shallow slope near the bottom (screen space stays generous
	 * there -- near text reads large) and steep near the top (the same screen distance packs in far more
	 * of the plane -- far text reads tiny), the way a flat, receding surface actually projects. At
	 * u_Perspective == 1 the map is the identity: no perspective, a plain vertical scroll.
	 */
	float v = v_TexCoord.y / (v_TexCoord.y + u_Perspective * (1.0 - v_TexCoord.y));

	float halfWidth = mix(u_NearHalfWidth, u_FarHalfWidth, v);
	float left = 0.5 - halfWidth;
	float right = 0.5 + halfWidth;

	if (v_TexCoord.x < left || v_TexCoord.x > right) {
		o_Color = vec4(background, 1.0);
		return;
	}

	/* The whole scene texture's width maps into today's trapezoid width, and its height maps through v
	 * -- so widening/narrowing and the vertical compression share the exact same source image, the same
	 * way a real tilted plane's texture does. */
	float tx = (v_TexCoord.x - left) / (right - left);
	vec4 text = texture(u_Texture, vec2(tx, v)) * v_Color;

	/* Fades to black well before v reaches 1 (u_FogStart < 1): the trapezoid keeps narrowing all the way
	 * to the vanishing point, which would otherwise magnify one source texel across a visible sliver of
	 * screen there -- fog hides that instead of a tighter (and blurrier) near-zero clamp on halfWidth. */
	float fog = 1.0 - smoothstep(u_FogStart, 1.0, v);
	vec3 color = mix(background, text.rgb, text.a * fog);

	o_Color = vec4(color, 1.0);
}
)";

static const char* FONT_PATH = "assets/Roboto-Regular.ttf";

static const char* TITLE_STRING = "GL2D";

static const char* BODY_STRING =
	"It is a time of endless frames.\n"
	"Deep inside a lone OpenGL 3.3\n"
	"context, a small batch renderer\n"
	"has begun its journey.\n"
	"\n"
	"Armed with nothing but classic\n"
	"glGen* calls and a single shared\n"
	"shader, it dares to draw shapes,\n"
	"sprites and text without ever\n"
	"touching a fourth major version\n"
	"of the API.\n"
	"\n"
	"Somewhere beyond the render loop,\n"
	"a developer watches quads become\n"
	"pixels, one flushed batch at a\n"
	"time, hoping the frame arrives\n"
	"before the next vsync...";

int main() {
	gl2d::WindowProps windowProps("gl2d Star Wars crawl", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::PostProcessChain chain(window, static_cast<uint32_t>(window.getWidth()),
			static_cast<uint32_t>(window.getHeight()));

	auto fxCrawl = std::make_shared<gl2d::ShaderEffect>(CRAWL_FRAGMENT_SOURCE);
	fxCrawl->getShader()->setFloat("u_Perspective", 4.5f);
	fxCrawl->getShader()->setFloat("u_NearHalfWidth", 0.46f);
	fxCrawl->getShader()->setFloat("u_FarHalfWidth", 0.02f);
	fxCrawl->getShader()->setFloat("u_FogStart", 0.55f);
	chain.addEffect(fxCrawl);

	auto font = std::make_shared<gl2d::Font>(FONT_PATH);

	gl2d::Text title(font, TITLE_STRING, 72.0f);
	title.setColor(gl2d::Color(255, 210, 60));
	title.setOrigin(gl2d::Vec2(title.getLocalBounds().width * 0.5f, 0.0f));

	gl2d::Text body(font, BODY_STRING, 32.0f);
	body.setColor(gl2d::Color(255, 210, 60));
	body.setOrigin(gl2d::Vec2(body.getLocalBounds().width * 0.5f, 0.0f));

	const float titleToBodyGap = 40.0f;
	const float scrollSpeed = 70.0f; /* scene pixels per second, before the perspective warp */

	gl2d::Clock appClock;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* A minimized window reports 0x0 (RenderWindow::framebufferSizeCallback) -- resizing the
				 * chain to that fails target allocation for nothing, so skip it like examples/postprocess
				 * does. */
				if (resized->width > 0 && resized->height > 0) {
					chain.resize(static_cast<uint32_t>(resized->width), static_cast<uint32_t>(resized->height));
				}
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				}
			}
		}

		float time = appClock.getElapsedTime().asSeconds();
		fxCrawl->getShader()->setFloat("u_Time", time);

		float sceneWidth = static_cast<float>(chain.getWidth());
		float sceneHeight = static_cast<float>(chain.getHeight());

		float titleHeight = title.getLocalBounds().height;
		float bodyHeight = body.getLocalBounds().height;
		float blockHeight = titleHeight + titleToBodyGap + bodyHeight;

		/* Loops the whole title+body block from fully below the scene (just about to enter, near/large
		 * once warped) to fully above it (long gone past the vanishing point) and back -- the warp shader
		 * never sees this, it only ever remaps whatever is currently in the flat scene texture. */
		float loopLength = sceneHeight + blockHeight;
		float scrollY = std::fmod(time * scrollSpeed, loopLength);
		float baseY = sceneHeight - scrollY;

		title.setPosition(gl2d::Vec2(sceneWidth * 0.5f, baseY));
		body.setPosition(gl2d::Vec2(sceneWidth * 0.5f, baseY + titleHeight + titleToBodyGap));

		/* Cleared transparent, not opaque black: the crawl shader tells text from empty scene apart by
		 * the scene texture's own alpha channel (see CRAWL_FRAGMENT_SOURCE's use of text.a), and paints
		 * its own procedural starfield everywhere else -- an opaque clear color would instead paint a
		 * solid rectangle sitting inside the trapezoid. */
		chain.clear(gl2d::Color(0, 0, 0, 0));
		window.draw(title);
		window.draw(body);
		chain.display();

		window.display();
	}

	return 0;
}
