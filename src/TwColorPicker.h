//  ---------------------------------------------------------------------------
//
//  @file       TwColorPicker.h
//  @brief      Color picker widget (TW_TYPE_COLORPICKER), after GLV's
//              GLV_ColorPicker: a hue strip over a saturation x value
//              rectangle, an alpha strip if the color has alpha, and a row
//              with the color as hex code. Layout, the color under the mouse,
//              hex codes, and drawing through ITwGraph. Knows nothing about
//              bars: TwBar.c places the picker, reads and writes the client's
//              color and handles the mouse.
//
//  note:       Private header
//
//  ---------------------------------------------------------------------------

#if !defined ANT_TW_COLORPICKER_INCLUDED
#define ANT_TW_COLORPICKER_INCLUDED

#include <AntTweakBar.h>
#include "TwGraph.h"
#include "TwPlot.h"
#include <stdbool.h>

#define TW_PICKER_LINES 8   // header, hue, 4 (5 without alpha) of saturation x value, alpha, hex

// The parts of a picker the mouse can work.
enum { TW_PICKER_NONE = -1, TW_PICKER_HUE, TW_PICKER_SV, TW_PICKER_ALPHA, TW_PICKER_HEX };

// Pixel rectangles of the parts, bounds included. m_Alpha is empty (x1<x0)
// without alpha.
typedef struct TwPickerLayout
{
    TwPlotRect  m_Header;   // the first row: label, swatch and "r,g,b[,a]" values
    TwPlotRect  m_Hue;
    TwPlotRect  m_SV;       // saturation 0..1 left to right, value 1..0 top to bottom
    TwPlotRect  m_Alpha;
    TwPlotRect  m_Hex;      // the last row
} TwPickerLayout;

// The picker's own copy of the color, in HSV. A gray has no hue and black no
// saturation: recomputing HSV from the client's RGB at every draw would make
// the hue knob jump to red as soon as the color goes gray. So HSV is kept, and
// recomputed only when the client's color differs from the last one seen.
typedef struct TwPickerState
{
    float   m_HSV[3];
    float   m_Alpha;
    float   m_Last[3];      // RGB last read from or written to the client
} TwPickerState;

// Rows of _RowH pixels (_LineSep of them the gap under the text) from _Block's
// top, _Block spanning the width.
void TwColorPicker_Layout(const TwPlotRect *_Block, int _RowH, int _LineSep, bool _HasAlpha, TwPickerLayout *_Out);

// The part under (_X,_Y), or TW_PICKER_NONE.
int TwColorPicker_PartAt(const TwPickerLayout *_Layout, int _X, int _Y);

// Takes the client's color _RGBA (alpha ignored unless _HasAlpha). The hue is
// kept for a gray or black, the saturation for black.
void TwColorPicker_Sync(TwPickerState *_State, const float _RGBA[4], bool _HasAlpha);

// The state's color as RGBA (alpha from the state).
void TwColorPicker_RGBA(const TwPickerState *_State, float _RGBA[4]);

// Sets the component(s) _Part picks at pixel (_X,_Y), clamped to the part's
// range wherever the mouse is, and returns the new color in _RGBA, which also
// becomes the last color seen. False for a part that sets nothing.
bool TwColorPicker_PickAt(TwPickerState *_State, const TwPickerLayout *_Layout, int _Part, int _X, int _Y, float _RGBA[4]);

// "#RRGGBB", or "#RRGGBBAA" with alpha. _Out holds at least 10 chars.
void TwColorPicker_FormatHex(const float _RGBA[4], bool _HasAlpha, char *_Out);

// Parses "RGB", "RRGGBB" or "RRGGBBAA" hex digits, '#' optional, any case,
// blanks around allowed. Updates _RGBA (its alpha only from an 8-digit code
// with _HasAlpha); false, _RGBA untouched, if _Text is not such a code.
bool TwColorPicker_ParseHex(const char *_Text, bool _HasAlpha, float _RGBA[4]);

typedef struct TwPickerDrawArgs
{
    ITwGraph *          m_Graph;
    const CTexFont *    m_Font;
    void *              m_TextObj;
    TwPickerLayout      m_Layout;
    TwPlotRect          m_Clip;         // the visible part of the block
    const TwPickerState *m_State;
    bool                m_HasAlpha;
    const char *        m_Label;
    int                 m_HexValueX;    // where the hex code starts: the bar's value column
    color32             m_ColLabel;
    color32             m_ColValue;
    color32             m_ColValueBg;   // behind the hex code: it is an edit field like a value
} TwPickerDrawArgs;

void TwColorPicker_Draw(const TwPickerDrawArgs *_A);

#endif // !defined ANT_TW_COLORPICKER_INCLUDED
