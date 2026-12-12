//  ---------------------------------------------------------------------------
//
//  @file       TwFonts.h
//  @brief      Glyph atlases rasterized from an embedded TrueType face
//  @author     Philippe Decaudin
//  @license    This file is part of the AntTweakBar library.
//              For conditions of distribution and use, see License.txt
//
//  note:       Private header
//
//  ---------------------------------------------------------------------------


#if !defined ANT_TW_FONTS_INCLUDED
#define ANT_TW_FONTS_INCLUDED

//#include <AntTweakBar.h>

/*
Each CTexFont covers 224 characters, ascii char 32 (space) through char 255
(extended ASCII Latin1/CP1252). A glyph is rasterized into a cell whose width is
its integer advance and whose height is m_CharHeight, so the existing layout and
renderer contract (a glyph fills an "advance x m_CharHeight" cell) is unchanged.

*/


struct CTexFont
{
    unsigned char * m_TexBytes;
    int             m_TexWidth;     // power of 2
    int             m_TexHeight;    // power of 2
    float           m_CharU0[256];
    float           m_CharV0[256];
    float           m_CharU1[256];
    float           m_CharV1[256];
    int             m_CharWidth[256];
    int             m_CharHeight;
    int             m_NbCharRead;
};
typedef struct CTexFont CTexFont;

// CTexFont no longer has C++ constructor/destructor - plain C99 init/free
// functions instead. Both are safe to call with _Font==NULL, and only used
// internally by TwFonts.c itself: no other file constructs/destroys a
// CTexFont, it only ever holds/reads the `const CTexFont *` defaults.
void TwTexFont_Init(CTexFont *_Font);
void TwTexFont_Free(CTexFont *_Font);


// Bytes whose atlas cells hold the bool indicators, drawn by TwFonts.c rather
// than taken from the face: an empty box (false) and a checked box (true).
// Both are bytes no text uses - DEL, and one cp1252 leaves undefined.
#define TW_CHAR_UNCHECKED   0x8F
#define TW_CHAR_CHECKED     0x7F
#define TW_STR_UNCHECKED    "\x8f"
#define TW_STR_CHECKED      "\x7f"

extern CTexFont *g_DefaultSmallFont;
extern CTexFont *g_DefaultNormalFont;
extern CTexFont *g_DefaultLargeFont;
extern CTexFont *g_DefaultFixed1Font;

void TwGenerateDefaultFonts(float _Scaling);
void TwDeleteDefaultFonts(void);


#endif  // !defined ANT_TW_FONTS_INCLUDED
