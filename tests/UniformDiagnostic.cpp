#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static size_t countOccurrences(const std::string& haystack, const std::string& needle) {
	size_t count = 0;
	for (size_t at = haystack.find(needle); at != std::string::npos; at = haystack.find(needle, at + 1)) {
		++count;
	}
	return count;
}

/* Runs one step with std::cerr captured, so what the engine logged (or didn't) can be asserted on
 * instead of just read on the console. */
template<typename Step>
static std::string capturingCerr(Step&& step) {
	std::ostringstream captured;
	std::streambuf* previous = std::cerr.rdbuf(captured.rdbuf());
	step();
	std::cerr.rdbuf(previous);
	return captured.str();
}

static const char* FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
uniform float u_Present;
void main() {
	o_Color = vec4(u_Present, 0.0, 0.0, 1.0);
}
)";

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("UniformDiagnostic", 100, 100));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::Shader shader(gl2d::RenderWindow::getDefaultVertexSource(), FRAGMENT);
	if (!shader.isValid()) {
		std::printf("  unexpected: the test shader failed to build                       FAIL\n");
		return 1;
	}

	std::printf("hasUniform probes silently:\n");
	bool absentProbe = true;
	std::string log = capturingCerr([&] { absentProbe = shader.hasUniform("u_Absent"); });
	check("hasUniform reports a missing uniform as absent", !absentProbe);
	check("...and logs nothing", log.empty());

	bool presentProbe = false;
	log = capturingCerr([&] { presentProbe = shader.hasUniform("u_Present"); });
	check("hasUniform reports a declared uniform as present", presentProbe);
	check("...and logs nothing", log.empty());

	/* The point of 1.7: the probe above cached u_Absent's -1, but not the right to report it. */
	std::printf("A probe does not swallow the setter's diagnostic:\n");
	log = capturingCerr([&] { shader.setFloat("u_Absent", 1.0f); });
	check("setting a previously probed missing uniform still reports it once",
			countOccurrences(log, "u_Absent") == 1);

	log = capturingCerr([&] {
		shader.setFloat("u_Absent", 2.0f);
		shader.setFloat("u_Absent", 3.0f);
	});
	check("...and only once, however many times it is set afterwards", log.empty());

	std::printf("An unprobed name keeps the plain log-once behaviour:\n");
	log = capturingCerr([&] { shader.setFloat("u_NeverProbed", 1.0f); });
	check("first set of a missing uniform reports it", countOccurrences(log, "u_NeverProbed") == 1);

	log = capturingCerr([&] { shader.setFloat("u_NeverProbed", 2.0f); });
	check("...and the second set is silent", log.empty());

	log = capturingCerr([&] { shader.setFloat("u_Present", 1.0f); });
	check("setting a uniform that exists never logs", log.empty());

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
