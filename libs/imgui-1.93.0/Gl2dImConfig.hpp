#ifndef GL2DIMCONFIG_HPP_
#define GL2DIMCONFIG_HPP_

/*
 * Project-side ImGui configuration, wired in via -DIMGUI_USER_CONFIG="Gl2dImConfig.hpp" (see this
 * folder's CMakeLists.txt). This is option (B) that imconfig.h documents itself: it leaves the
 * vendored distribution untouched, the same way glad and glfw are left untouched.
 */

/*
 * ImGui's bundled GL loader (imgui_impl_opengl3_loader.h) would do a second dlopen of libGL and
 * build a second pointer table, in a process where RenderWindow::create has already called
 * gladLoadGL. glad is substituted for it instead. Every GL symbol imgui_impl_opengl3.cpp uses is
 * covered by the project's 3.3 core header; the few that aren't (glClipControl, the GL ES *OES
 * variants) sit behind guards that this same header leaves closed.
 *
 * GL2D_IMGUI_GL_LOADER is only defined on the imgui target itself: user code that includes
 * imgui.h has no reason to have glad forced on it in the process.
 */
#ifdef GL2D_IMGUI_GL_LOADER
#include <glad/gl.h>
#define IMGUI_IMPL_OPENGL_LOADER_CUSTOM
#endif

/*
 * Shared build on Windows: imgui.dll exports IMGUI_API and its consumers import it. GL2D_IMGUI_SHARED
 * is PUBLIC (every includer of imgui.h sees the same IMGUI_API), GL2D_IMGUI_BUILD is private to the
 * imgui target. Elsewhere IMGUI_API keeps its default, which is visible.
 */
#if defined(_WIN32) && defined(GL2D_IMGUI_SHARED)
#ifdef GL2D_IMGUI_BUILD
#define IMGUI_API __declspec(dllexport)
#else
#define IMGUI_API __declspec(dllimport)
#endif
#endif

#endif /* GL2DIMCONFIG_HPP_ */
