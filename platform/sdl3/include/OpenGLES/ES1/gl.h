/* D2D: the engine's renderer was written for OpenGL ES 1 (Android/iOS).
 * Every call it makes exists in desktop OpenGL 1.1 except the two float
 * variants below, so on PC we include desktop GL and alias those. */
#ifndef D2D_GLES1_SHIM_H
#define D2D_GLES1_SHIM_H
#if defined(_WIN32) && !defined(APIENTRY)
/* Keep <windows.h> out of the engine: its byte/WORD/IN/OUT clash with
 * Descent's own types. SDL_opengl.h only needs APIENTRY from it. */
#define APIENTRY __stdcall
#endif
#include <SDL3/SDL_opengl.h>
#define glOrthof   glOrtho
#define glFrustumf glFrustum
#endif
