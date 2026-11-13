#ifndef APIEXPORT_HPP_
#define APIEXPORT_HPP_

/**
 * Export/import macro for the public API of this library when it is built as a shared library
 * (GL2D_BUILD_SHARED). Windows: dllexport while compiling the library (GL2D_ENGINE_BUILD is defined
 * privately by its CMakeLists.txt), dllimport for consumers (GL2D_SHARED is defined publicly);
 * both are absent in a static build, so the macro is empty there. Elsewhere: default visibility,
 * the library being compiled with hidden visibility as its default.
 */
#if defined(_WIN32)
#if defined(GL2D_ENGINE_BUILD)
#define GL2D_API __declspec(dllexport)
#elif defined(GL2D_SHARED)
#define GL2D_API __declspec(dllimport)
#else
#define GL2D_API
#endif
#else
#define GL2D_API __attribute__((visibility("default")))
#endif

#endif /* APIEXPORT_HPP_ */
