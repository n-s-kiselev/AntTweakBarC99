//  ---------------------------------------------------------------------------
//
//  @file       TwFonts.c
//  @author     Philippe Decaudin
//  @license    This file is part of the AntTweakBar library.
//              For conditions of distribution and use, see License.txt
//
//  ---------------------------------------------------------------------------
//
//  The four default faces (small, normal, large, fixed) are now rasterized
//  from one embedded TrueType face (Rubik) with stb_truetype instead of being
//  sliced from embedded bitmap fonts. Each glyph is drawn into a cell whose
//  width is its integer advance and whose height is the face cell height, so
//  the CTexFont contract used by the bar layout and both renderers is
//  unchanged: a glyph fills an "advance x m_CharHeight" cell. The fixed style
//  is the same face with a uniform advance.
//
//  ---------------------------------------------------------------------------


#include <AntTweakBar.h>
#include "TwFonts.h"
#include <stdlib.h>
#include <string.h>
#include <assert.h>

// TwMgrGetGraphAPI/TwSetLastError: internal C-linkage bridges into the
// manager (declared in TwMgr.h). Forward-declared here rather than pulling
// that header in; the extern "C" guard keeps the declaration correct if this
// file is ever translated as C++.
#ifdef __cplusplus
extern "C" {
#endif
int TwMgrGetGraphAPI(void);
int TwSetLastError(const char *_StaticErrorMessage);
#ifdef __cplusplus
}
#endif

// The rasterizer is vendored, single-header code. STBTT_STATIC keeps its
// symbols local so they cannot collide with raylib's own copy of the same
// header, which is linked into the raylib examples. The diagnostic guard
// silences the unused-function warnings that every-unused-static would
// otherwise produce under -Wall.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#include "TwRubikData.h"

//  ---------------------------------------------------------------------------

void TwTexFont_Init(CTexFont *_Font)
{
    int i;
    if( !_Font )
        return;
    for( i=0; i<256; ++i )
    {
        _Font->m_CharU0[i] = 0;
        _Font->m_CharU1[i] = 0;
        _Font->m_CharV0[i] = 0;
        _Font->m_CharV1[i] = 0;
        _Font->m_CharWidth[i] = 0;
    }
    _Font->m_TexWidth = 0;
    _Font->m_TexHeight = 0;
    _Font->m_TexBytes = NULL;
    _Font->m_NbCharRead = 0;
    _Font->m_CharHeight = 0;
}

//  ---------------------------------------------------------------------------

void TwTexFont_Free(CTexFont *_Font)
{
    if( !_Font )
        return;
    if( _Font->m_TexBytes )
        free(_Font->m_TexBytes);
    _Font->m_TexBytes = NULL;
    _Font->m_TexWidth = 0;
    _Font->m_TexHeight = 0;
    _Font->m_NbCharRead = 0;
}

//  ---------------------------------------------------------------------------

static int NextPow2(int _n)
{
    int r = 1;
    while( r<_n )
        r *= 2;
    return r;
}

//  ---------------------------------------------------------------------------

const char *g_ErrOutOfMemory = "Out of memory while generating a font";

// Cell heights at scaling 1, matching the bitmap faces these replaced so the
// bar geometry (which is derived from m_CharHeight) does not change.
#define TW_CELL_SMALL  11
#define TW_CELL_NORMAL 14
#define TW_CELL_LARGE  16
#define TW_CELL_FIXED  15

#define TW_FIRST_CHAR 32
#define TW_NUM_CHARS  224
// Atlas row width before wrapping to the next row. Any value wider than the
// widest advance works; 512 keeps the resulting power-of-two atlas compact.
#define TW_ATLAS_ROW_WIDTH 512

static int TwRound(float _v)
{
    return (int)(_v + (_v >= 0.0f ? 0.5f : -0.5f));
}

// Rasterizes the embedded face at _CellHeight (the ascent-to-descent span in
// pixels) into one CTexFont. When _Monospace is non-zero every cell uses the
// widest advance, giving the fixed style.
static CTexFont *TwGenerateFontFromTTF(int _CellHeight, int _Monospace)
{
    const unsigned char *data = g_RubikTTF;
    stbtt_fontinfo info;
    CTexFont *font;
    float scale;
    int ascent, descent, lineGap, baseline;
    int cellW[TW_NUM_CHARS], cellX[TW_NUM_CHARS], cellY[TW_NUM_CHARS];
    int i, row, col, x, y, maxAdvance, usedWidth, rows, atlasW, atlasH;
    int x0, y0, x1, y1, gw, gh, gx, gy;
    unsigned char *glyph;
    float du = 0.0f, dv = 0.0f;

    if( _CellHeight < 1 )
        _CellHeight = 1;
    if( !stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0)) )
    {
        TwSetLastError("Cannot parse the embedded TrueType font");
        return NULL;
    }

    scale = stbtt_ScaleForPixelHeight(&info, (float)_CellHeight);
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    baseline = TwRound((float)ascent * scale);

    // Integer advance per glyph; the cell is exactly that wide.
    maxAdvance = 1;
    for( i=0; i<TW_NUM_CHARS; ++i )
    {
        int advance, lsb;
        int glyphIndex = stbtt_FindGlyphIndex(&info, TW_FIRST_CHAR + i);
        stbtt_GetGlyphHMetrics(&info, glyphIndex, &advance, &lsb);
        cellW[i] = TwRound((float)advance * scale);
        if( cellW[i]<1 )
            cellW[i] = 1;
        if( cellW[i]>maxAdvance )
            maxAdvance = cellW[i];
    }
    if( _Monospace )
        for( i=0; i<TW_NUM_CHARS; ++i )
            cellW[i] = maxAdvance;

    // Shelf pack the fixed-height cells into rows.
    x = 0;
    y = 0;
    usedWidth = 0;
    for( i=0; i<TW_NUM_CHARS; ++i )
    {
        if( x>0 && x + cellW[i] > TW_ATLAS_ROW_WIDTH )
        {
            x = 0;
            y += _CellHeight;
        }
        cellX[i] = x;
        cellY[i] = y;
        x += cellW[i];
        if( x>usedWidth )
            usedWidth = x;
    }
    rows = y/_CellHeight + 1;
    atlasW = NextPow2(usedWidth<1 ? 1 : usedWidth);
    atlasH = NextPow2(rows*_CellHeight);

    font = (CTexFont *)malloc(sizeof(CTexFont));
    if( !font )
    {
        TwSetLastError(g_ErrOutOfMemory);
        return NULL;
    }
    TwTexFont_Init(font);
    font->m_NbCharRead = TW_NUM_CHARS;
    font->m_CharHeight = _CellHeight;
    font->m_TexWidth = atlasW;
    font->m_TexHeight = atlasH;
    font->m_TexBytes = (unsigned char *)calloc((size_t)atlasW*atlasH, 1);
    if( !font->m_TexBytes )
    {
        free(font);
        TwSetLastError(g_ErrOutOfMemory);
        return NULL;
    }

    // D3D used a half-texel UV shift; the OpenGL renderers use 0.
    {
        int graphAPI = TwMgrGetGraphAPI();
        assert( graphAPI>=0 );
        if( graphAPI>=0 && graphAPI!=TW_OPENGL && graphAPI!=TW_OPENGL_CORE )
        {
            du = 0.5f;
            dv = 0.5f;
        }
    }

    for( i=0; i<TW_NUM_CHARS; ++i )
    {
        int ch = TW_FIRST_CHAR + i;
        int glyphIndex = stbtt_FindGlyphIndex(&info, ch);

        stbtt_GetGlyphBitmapBox(&info, glyphIndex, scale, scale, &x0, &y0, &x1, &y1);
        gw = x1 - x0;
        gh = y1 - y0;
        if( gw>0 && gh>0 )
        {
            glyph = (unsigned char *)malloc((size_t)gw*gh);
            if( glyph )
            {
                stbtt_MakeGlyphBitmap(&info, glyph, gw, gh, gw, scale, scale, glyphIndex);
                // Place the bitmap relative to the pen origin (cell left) and
                // the baseline, then copy the part that lands inside the cell.
                gx = cellX[i] + x0;
                gy = cellY[i] + baseline + y0;
                for( row=0; row<gh; ++row )
                {
                    int dy = gy + row;
                    if( dy<cellY[i] || dy>=cellY[i]+_CellHeight || dy<0 || dy>=atlasH )
                        continue;
                    for( col=0; col<gw; ++col )
                    {
                        int dx = gx + col;
                        if( dx<cellX[i] || dx>=cellX[i]+cellW[i] || dx<0 || dx>=atlasW )
                            continue;
                        font->m_TexBytes[dx + dy*atlasW] = glyph[col + row*gw];
                    }
                }
                free(glyph);
            }
        }

        font->m_CharU0[ch] = ((float)cellX[i] + du) / (float)atlasW;
        font->m_CharU1[ch] = ((float)(cellX[i]+cellW[i]) + du) / (float)atlasW;
        font->m_CharV0[ch] = ((float)cellY[i] + dv) / (float)atlasH;
        font->m_CharV1[ch] = ((float)(cellY[i]+_CellHeight) + dv) / (float)atlasH;
        font->m_CharWidth[ch] = cellW[i];
    }

    // Control bytes 0..31 use the placeholder glyph at half width, as before.
    {
        const unsigned char undef = 127;
        for( i=0; i<32; ++i )
        {
            font->m_CharU0[i] = font->m_CharU0[undef];
            font->m_CharU1[i] = font->m_CharU1[undef];
            font->m_CharV0[i] = font->m_CharV0[undef];
            font->m_CharV1[i] = font->m_CharV1[undef];
            font->m_CharWidth[i] = font->m_CharWidth[undef]/2;
        }
    }

    return font;
}

//  ---------------------------------------------------------------------------

CTexFont *g_DefaultSmallFont = NULL;
CTexFont *g_DefaultNormalFont = NULL;
CTexFont *g_DefaultLargeFont = NULL;
CTexFont *g_DefaultFixed1Font = NULL;

void TwGenerateDefaultFonts(float _Scaling)
{
    g_DefaultSmallFont = TwGenerateFontFromTTF(TwRound(TW_CELL_SMALL*_Scaling), 0);
    assert(g_DefaultSmallFont && g_DefaultSmallFont->m_NbCharRead==224);
    g_DefaultNormalFont = TwGenerateFontFromTTF(TwRound(TW_CELL_NORMAL*_Scaling), 0);
    assert(g_DefaultNormalFont && g_DefaultNormalFont->m_NbCharRead==224);
    g_DefaultLargeFont = TwGenerateFontFromTTF(TwRound(TW_CELL_LARGE*_Scaling), 0);
    assert(g_DefaultLargeFont && g_DefaultLargeFont->m_NbCharRead==224);
    g_DefaultFixed1Font = TwGenerateFontFromTTF(TwRound(TW_CELL_FIXED*_Scaling), 1);
    assert(g_DefaultFixed1Font && g_DefaultFixed1Font->m_NbCharRead==224);
}

//  ---------------------------------------------------------------------------

void TwDeleteDefaultFonts(void)
{
    TwTexFont_Free(g_DefaultSmallFont);
    free(g_DefaultSmallFont);
    g_DefaultSmallFont = NULL;
    TwTexFont_Free(g_DefaultNormalFont);
    free(g_DefaultNormalFont);
    g_DefaultNormalFont = NULL;
    TwTexFont_Free(g_DefaultLargeFont);
    free(g_DefaultLargeFont);
    g_DefaultLargeFont = NULL;
    TwTexFont_Free(g_DefaultFixed1Font);
    free(g_DefaultFixed1Font);
    g_DefaultFixed1Font = NULL;
}

//  ---------------------------------------------------------------------------
