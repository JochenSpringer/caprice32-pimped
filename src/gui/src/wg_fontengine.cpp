// wg_fontengine.cpp
//
// CFontEngine implementation
//
//
// Copyright (c) 2002-2004 Rob Wiskow
// rob-dev@boxedchaos.com
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
//


#include "wg_fontengine.h"
#include "wg_error.h"
#include "wg_application.h"
#include <string>


namespace wGui {

// Static members
FT_Library CFontEngine::m_FTLibrary;
bool CFontEngine::m_bFTLibraryLoaded = false;


CFontEngine::CFontEngine(const std::string& sFontFileName, unsigned char FontSize)
{
	if (!m_bFTLibraryLoaded)
	{
		if (FT_Init_FreeType(&m_FTLibrary))
		{
			throw(Wg_Ex_FreeType("Unable to initialize FreeType library.", "CFontEngine::CFontEngine"));
		}
		m_bFTLibraryLoaded = true;
	}
	if (FT_New_Face(m_FTLibrary, sFontFileName.c_str(), 0, &m_FontFace))
	{
		throw(Wg_Ex_FreeType("Unable to create font face.", "CFontEngine::CFontEngine"));
	}
	m_bMono = FontSize <= 12;
	m_iLoadFlags = m_bMono ? (FT_LOAD_TARGET_MONO | FT_LOAD_FORCE_AUTOHINT) : (FT_LOAD_TARGET_LIGHT | FT_LOAD_FORCE_AUTOHINT);
	if (FT_Set_Char_Size(m_FontFace, 0, FontSize * 64, 0, 0))
	{
		throw(Wg_Ex_FreeType("Unable to set character size.", "CFontEngine::CFontEngine"));
	}
}


CFontEngine::~CFontEngine()
{

	FT_Done_Face(m_FontFace);
}

FT_BitmapGlyphRec* CFontEngine::RenderGlyph(char Char)
{
	auto glyphIter = m_CachedGlyphMap.find(Char);
	if (glyphIter == m_CachedGlyphMap.end())
	{
		// Hinted, non anti-aliased glyphs: crisp text at small sizes
		if (FT_Load_Char(m_FontFace, Char, m_iLoadFlags))
		{
			throw(Wg_Ex_FreeType("Unable to render glyph.", "CFontEngine::RenderGlyph"));
		}
		FT_Glyph glyph;
		if (FT_Get_Glyph(m_FontFace->glyph, &glyph))
		{
			throw(Wg_Ex_FreeType("Unable to copy glyph.", "CFontEngine::RenderGlyph"));
		}
		if (FT_Glyph_To_Bitmap(&glyph, m_bMono ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL, nullptr, 1))
		{
			throw(Wg_Ex_FreeType("Unable to render glyph.", "CFontEngine::RenderGlyph"));
		}
		{
			// expand the 1 bit per pixel bitmap to 8 bit (0 / 255) as the drawing code expects
			FT_BitmapGlyph bg = reinterpret_cast<FT_BitmapGlyph>(glyph);
			FT_Bitmap& mono = bg->bitmap;
			if (mono.pixel_mode == FT_PIXEL_MODE_MONO) {
				unsigned int w = mono.width, h = mono.rows;
				unsigned char* grey = static_cast<unsigned char*>(malloc((w * h != 0) ? w * h : 1));
				for (unsigned int row = 0; row < h; ++row) {
					const unsigned char* src = mono.buffer + static_cast<long>(row) * mono.pitch;
					for (unsigned int col = 0; col < w; ++col) {
						grey[row * w + col] = (src[col >> 3] & (0x80 >> (col & 7))) ? 255 : 0;
					}
				}
				// (the FreeType-owned 1 bit buffer is kept, it is tiny and cached for the whole run)
				mono.buffer = grey;
				mono.pitch = static_cast<int>(w);
				mono.pixel_mode = FT_PIXEL_MODE_GRAY;
				mono.num_grays = 256;
			}
		}
		glyphIter = m_CachedGlyphMap.insert(std::make_pair(Char, *reinterpret_cast<FT_BitmapGlyph>(glyph))).first;
	}
	return &(glyphIter->second);
}

FT_Glyph_Metrics* CFontEngine::GetMetrics(char Char)
{
	auto glyphIter = m_CachedMetricsMap.find(Char);
	if (glyphIter == m_CachedMetricsMap.end())
	{
		if (FT_Load_Char(m_FontFace, Char, m_iLoadFlags))
		{
			throw(Wg_Ex_FreeType("Unable to render glyph.", "CFontEngine::RenderGlyph"));
		}
		glyphIter = m_CachedMetricsMap.insert(std::make_pair(Char, m_FontFace->glyph->metrics)).first;
	}
	return &(glyphIter->second);
}

}
