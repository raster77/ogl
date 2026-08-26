#include "gl2d/Gl2d.hpp"
#include "gl2d/Buffer.hpp"
#include "gl2d/VertexArray.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <memory>

/* Int and Bool vertex attributes. Bool sits between two other attributes on purpose: if its
 * declared size did not match the four bytes GL_INT reads, a_Tail's offset would be wrong. */
static const char* VS = R"(
#version 330 core
layout(location = 0) in vec2 a_Position;
layout(location = 1) in int a_ColorIndex;
layout(location = 2) in int a_Flag;
layout(location = 3) in float a_Tail;
flat out int v_Ok;
void main() {
	bool flag = a_Flag != 0;
	v_Ok = (a_ColorIndex == 7 && flag && a_Tail == 0.5) ? 1 : 0;
	gl_Position = vec4(a_Position, 0.0, 1.0);
}
)";
static const char* FS = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
flat in int v_Ok;
void main() { o_Color = (v_Ok == 1) ? vec4(0.0, 1.0, 0.0, 1.0) : vec4(1.0, 0.0, 0.0, 1.0); }
)";

struct V { float x, y; int32_t colorIndex; int32_t flag; float tail; };

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("VertexAttributes", 100, 100));

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	auto shader = std::make_shared<gl2d::Shader>(VS, FS);
	if (!shader->isValid()) { std::printf("FAIL: test shader did not build\n"); return 1; }

	V verts[3] = { {-1.0f, -1.0f, 7, 1, 0.5f}, {3.0f, -1.0f, 7, 1, 0.5f}, {-1.0f, 3.0f, 7, 1, 0.5f} };

	gl2d::BufferLayout layout = { { gl2d::ShaderDataType::Float2, "a_Position" },
	                              { gl2d::ShaderDataType::Int,    "a_ColorIndex" },
	                              { gl2d::ShaderDataType::Bool,   "a_Flag" },
	                              { gl2d::ShaderDataType::Float,  "a_Tail" } };
	std::printf("declared stride = %u, sizeof(V) = %zu\n", layout.getStride(), sizeof(V));
	if (layout.getStride() != sizeof(V)) { std::printf("FAIL: declared stride does not match the struct\n"); return 1; }

	auto vbo = std::make_shared<gl2d::VertexBuffer>(static_cast<uint32_t>(sizeof(verts)));
	vbo->setLayout(layout);
	vbo->setData(verts, static_cast<uint32_t>(sizeof(verts)));

	gl2d::VertexArray vao;
	vao.addVertexBuffer(vbo);

	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	shader->bind();
	vao.bind();
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glFinish();

	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(50, 50, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[1] > 200 && p[0] < 50;
	std::printf("pixel = %3d %3d %3d -> Int, Bool and the attribute after them are %s\n", p[0], p[1], p[2],
			ok ? "all correct" : "wrong");
	std::printf("%s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
