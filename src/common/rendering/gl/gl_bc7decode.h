/*
** gl_bc7decode.h
** Software BC7 (BPTC UNORM) texture decoder fallback for OpenGL drivers without GL_ARB_texture_compression_bptc
**
**   - Khronos GL_ARB_texture_compression_bptc:
**     https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_compression_bptc.txt
**   - Microsoft Direct3D 11 BC7 Format:
**     https://learn.microsoft.com/en-us/windows/win32/direct3d11/bc7-format
**
** License: GNU General Public License v3 or later.
*/

// [fuji] storing assets in dds bc7 is.. a choice, but whatever

#pragma once

#include <stdint.h>

namespace OpenGLRenderer
{
	void DecodeBC7Image(const uint8_t* src, int width, int height, uint8_t* dstRGBA);
}
