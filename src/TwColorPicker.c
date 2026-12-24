//  ---------------------------------------------------------------------------
//
//  @file       TwColorPicker.c
//  @brief      Color picker widget (TW_TYPE_COLORPICKER): see TwColorPicker.h.
//              The gradients are meshes of Gouraud-shaded triangles with
//              exact colors at their vertices, built over the visible rows
//              only, so a picker half scrolled out of the bar is cut cleanly.
//
//  ---------------------------------------------------------------------------

#include "TwColorPicker.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static float Clamp01(float _X)
{
    return TClampFloat(_X, 0.0f, 1.0f);
}

static int ToByte(float _C)
{
    return (int)floorf(Clamp01(_C)*255.0f + 0.5f);
}

static color32 ColorFromRGBAf(float _R, float _G, float _B, float _A)
{
    return ((color32)ToByte(_A)<<24) | ((color32)ToByte(_R)<<16) | ((color32)ToByte(_G)<<8) | (color32)ToByte(_B);
}

void TwColorPicker_Layout(const TwPlotRect *_Block, int _RowH, int _LineSep, bool _HasAlpha, TwPickerLayout *_Out)
{
    int x0 = _Block->x0+3, x1 = _Block->x1-3;
    #define ROW_TOP(k)    (_Block->y0 + (k)*_RowH)
    #define ROW_BOTTOM(k) (ROW_TOP(k) + _RowH - _LineSep - 1)
    TwPlotRect Header = { _Block->x0, ROW_TOP(0), _Block->x1, ROW_BOTTOM(0) };
    TwPlotRect Hue = { x0, ROW_TOP(1)+1, x1, ROW_BOTTOM(1)-1 };
    TwPlotRect SV = { x0, ROW_TOP(2)+1, x1, _HasAlpha ? ROW_BOTTOM(5) : ROW_BOTTOM(6) };
    TwPlotRect Alpha = { x0, ROW_TOP(6)+1, x1, ROW_BOTTOM(6)-1 };
    TwPlotRect Hex = { _Block->x0, ROW_TOP(7), _Block->x1, ROW_BOTTOM(7) };
    #undef ROW_TOP
    #undef ROW_BOTTOM
    if( !_HasAlpha )
        Alpha.x1 = Alpha.x0-1;
    _Out->m_Header = Header;
    _Out->m_Hue = Hue;
    _Out->m_SV = SV;
    _Out->m_Alpha = Alpha;
    _Out->m_Hex = Hex;
}

static bool InRect(const TwPlotRect *_R, int _X, int _Y)
{
    return _X>=_R->x0 && _X<=_R->x1 && _Y>=_R->y0 && _Y<=_R->y1;
}

int TwColorPicker_PartAt(const TwPickerLayout *_Layout, int _X, int _Y)
{
    if( InRect(&_Layout->m_Hue, _X, _Y) )
        return TW_PICKER_HUE;
    if( InRect(&_Layout->m_SV, _X, _Y) )
        return TW_PICKER_SV;
    if( InRect(&_Layout->m_Alpha, _X, _Y) )
        return TW_PICKER_ALPHA;
    if( InRect(&_Layout->m_Hex, _X, _Y) )
        return TW_PICKER_HEX;
    return TW_PICKER_NONE;
}

// A zeroed state is black's (hue, saturation and value 0, as ColorRGBToHSVf
// gives for black), so keeping the hue of a black or grey does no harm the
// first time either.
void TwColorPicker_Sync(TwPickerState *_State, const float _RGBA[4], bool _HasAlpha)
{
    if( memcmp(_RGBA, _State->m_Last, sizeof(_State->m_Last))!=0 )
    {
        float h, s, v;
        ColorRGBToHSVf(_RGBA[0], _RGBA[1], _RGBA[2], &h, &s, &v);
        if( v==0 )
        {
            h = _State->m_HSV[0];
            s = _State->m_HSV[1];
        }
        else if( s==0 )
            h = _State->m_HSV[0];
        _State->m_HSV[0] = h;
        _State->m_HSV[1] = s;
        _State->m_HSV[2] = v;
        memcpy(_State->m_Last, _RGBA, sizeof(_State->m_Last));
    }
    _State->m_Alpha = _HasAlpha ? Clamp01(_RGBA[3]) : 1;
}

void TwColorPicker_RGBA(const TwPickerState *_State, float _RGBA[4])
{
    ColorHSVToRGBf(_State->m_HSV[0], _State->m_HSV[1], _State->m_HSV[2], &_RGBA[0], &_RGBA[1], &_RGBA[2]);
    _RGBA[3] = _State->m_Alpha;
}

// Where _P lies across _P0.._P1, clamped to 0..1.
static float Fraction(int _P, int _P0, int _P1)
{
    return (_P1>_P0) ? Clamp01((float)(_P-_P0)/(float)(_P1-_P0)) : 0;
}

bool TwColorPicker_PickAt(TwPickerState *_State, const TwPickerLayout *_Layout, int _Part, int _X, int _Y, float _RGBA[4])
{
    switch( _Part )
    {
    case TW_PICKER_HUE:
        _State->m_HSV[0] = Fraction(_X, _Layout->m_Hue.x0, _Layout->m_Hue.x1);
        break;
    case TW_PICKER_SV:
        _State->m_HSV[1] = Fraction(_X, _Layout->m_SV.x0, _Layout->m_SV.x1);
        _State->m_HSV[2] = 1 - Fraction(_Y, _Layout->m_SV.y0, _Layout->m_SV.y1);
        break;
    case TW_PICKER_ALPHA:
        _State->m_Alpha = Fraction(_X, _Layout->m_Alpha.x0, _Layout->m_Alpha.x1);
        break;
    default:
        return false;
    }
    TwColorPicker_RGBA(_State, _RGBA);
    memcpy(_State->m_Last, _RGBA, sizeof(_State->m_Last));
    return true;
}

void TwColorPicker_FormatHex(const float _RGBA[4], bool _HasAlpha, char *_Out)
{
    if( _HasAlpha )
        sprintf(_Out, "#%02X%02X%02X%02X", ToByte(_RGBA[0]), ToByte(_RGBA[1]), ToByte(_RGBA[2]), ToByte(_RGBA[3]));
    else
        sprintf(_Out, "#%02X%02X%02X", ToByte(_RGBA[0]), ToByte(_RGBA[1]), ToByte(_RGBA[2]));
}

static int HexDigit(char _C)
{
    if( _C>='0' && _C<='9' ) return _C-'0';
    if( _C>='a' && _C<='f' ) return _C-'a'+10;
    if( _C>='A' && _C<='F' ) return _C-'A'+10;
    return -1;
}

bool TwColorPicker_ParseHex(const char *_Text, bool _HasAlpha, float _RGBA[4])
{
    if( _Text==NULL )
        return false;
    while( isspace((unsigned char)*_Text) )
        ++_Text;
    if( *_Text=='#' )
        ++_Text;
    int Digits[8], n = 0;
    while( n<8 && HexDigit(*_Text)>=0 )
        Digits[n++] = HexDigit(*_Text++);
    while( isspace((unsigned char)*_Text) )
        ++_Text;
    if( *_Text!='\0' || (n!=3 && n!=6 && n!=8) )
        return false;
    float c[4];
    for( int i=0; i<4; ++i )
    {
        if( n==3 )
            c[i] = (i<3) ? (float)(Digits[i]*17)/255.0f : _RGBA[3];
        else
            c[i] = (i<n/2) ? (float)(Digits[2*i]*16 + Digits[2*i+1])/255.0f : _RGBA[3];
    }
    if( !_HasAlpha )
        c[3] = _RGBA[3];
    memcpy(_RGBA, c, sizeof(c));
    return true;
}

//  ---------------------------------------------------------------------------
//  Drawing
//  ---------------------------------------------------------------------------

// The rows of _R inside the clip, in *_Y0..*_Y1; false if none is.
static bool VisibleRows(const TwPlotRect *_R, const TwPlotRect *_Clip, int *_Y0, int *_Y1)
{
    *_Y0 = (_R->y0>_Clip->y0) ? _R->y0 : _Clip->y0;
    *_Y1 = (_R->y1<_Clip->y1) ? _R->y1 : _Clip->y1;
    return _R->x0<=_R->x1 && *_Y0<=*_Y1;
}

// Fills the visible rows of _R with _Color.
static void FillClipped(const TwPickerDrawArgs *_A, const TwPlotRect *_R, color32 _Color)
{
    int y0, y1;
    if( VisibleRows(_R, &_A->m_Clip, &y0, &y1) )
        _A->m_Graph->DrawRect(_A->m_Graph, _R->x0, y0, _R->x1, y1, _Color, _Color, _Color, _Color);
}

// Appends quad number _N, pixels _Xa.._Xb-1 by _Ya.._Yb-1, as two triangles
// with the given corner colors, to a DrawTriangles vertex and color list.
static void AddQuad(int *_Vertices, color32 *_Colors, int _N, int _Xa, int _Ya, int _Xb, int _Yb,
                    color32 _C00, color32 _C10, color32 _C01, color32 _C11)
{
    int quad[6][2] = { {_Xa,_Ya}, {_Xb,_Ya}, {_Xa,_Yb}, {_Xb,_Ya}, {_Xb,_Yb}, {_Xa,_Yb} };
    color32 col[6] = { _C00, _C10, _C01, _C10, _C11, _C01 };
    for( int k=0; k<6; ++k )
    {
        _Vertices[2*(6*_N+k)] = quad[k][0];
        _Vertices[2*(6*_N+k)+1] = quad[k][1];
        _Colors[6*_N+k] = col[k];
    }
}

typedef color32 (*TwPickerShade)(float _U, float _V, const void *_Ctx);

// Fills the visible rows of _R with a mesh of _Nx by _Ny cells (fewer rows
// when only a few are visible), its vertex colors from _Shade at (u, v): u
// across _R, v down it, both 0..1 over all of _R whatever is visible.
#define TW_PICKER_MESH_MAX 8
static void DrawMesh(const TwPickerDrawArgs *_A, const TwPlotRect *_R, int _Nx, int _Ny, TwPickerShade _Shade, const void *_Ctx)
{
    int y0, y1;
    if( !VisibleRows(_R, &_A->m_Clip, &y0, &y1) )
        return;
    static int Vertices[TW_PICKER_MESH_MAX*TW_PICKER_MESH_MAX*6*2];
    static color32 Colors[TW_PICKER_MESH_MAX*TW_PICKER_MESH_MAX*6];
    int w = _R->x1+1 - _R->x0, h = _R->y1+1 - _R->y0;
    int vh = y1+1 - y0;
    int ny = (_Ny<vh) ? _Ny : vh;
    int nt = 0;
    for( int j=0; j<ny; ++j )
        for( int i=0; i<_Nx; ++i )
        {
            int xa = _R->x0 + (i*w)/_Nx, xb = _R->x0 + ((i+1)*w)/_Nx;
            int ya = y0 + (j*vh)/ny, yb = y0 + ((j+1)*vh)/ny;
            float ua = (float)(xa-_R->x0)/(float)w, ub = (float)(xb-_R->x0)/(float)w;
            float va = (float)(ya-_R->y0)/(float)h, vb = (float)(yb-_R->y0)/(float)h;
            AddQuad(Vertices, Colors, nt++, xa, ya, xb, yb,
                    _Shade(ua, va, _Ctx), _Shade(ub, va, _Ctx), _Shade(ua, vb, _Ctx), _Shade(ub, vb, _Ctx));
        }
    _A->m_Graph->DrawTriangles(_A->m_Graph, 2*nt, Vertices, Colors, TW_GRAPH_CULL_NONE);
}

static color32 ShadeHue(float _U, float _V, const void *_Ctx)
{
    (void)_V; (void)_Ctx;
    float r, g, b;
    ColorHSVToRGBf(_U<1 ? _U : 0.99999f, 1, 1, &r, &g, &b);
    return ColorFromRGBAf(r, g, b, 1);
}

// Value times a mix of white and the pure hue, as GLV's color_mix_rgb.
static color32 ShadeSV(float _U, float _V, const void *_Ctx)
{
    const float *Hue = (const float *)_Ctx;
    float v = 1-_V;
    return ColorFromRGBAf(v*((1-_U) + _U*Hue[0]), v*((1-_U) + _U*Hue[1]), v*((1-_U) + _U*Hue[2]), 1);
}

static color32 ShadeAlpha(float _U, float _V, const void *_Ctx)
{
    (void)_V;
    const float *Rgb = (const float *)_Ctx;
    return ColorFromRGBAf(Rgb[0], Rgb[1], Rgb[2], _U);
}

// Light and dark squares of side _Side behind a translucent color, drawn as
// triangle lists of up to TW_PICKER_CHECKER_MAX squares each.
#define TW_PICKER_CHECKER_MAX 128
static void DrawChecker(const TwPickerDrawArgs *_A, const TwPlotRect *_R, int _Side)
{
    int y0, y1;
    if( !VisibleRows(_R, &_A->m_Clip, &y0, &y1) || _Side<1 )
        return;
    static int Vertices[TW_PICKER_CHECKER_MAX*6*2];
    static color32 Colors[TW_PICKER_CHECKER_MAX*6];
    ITwGraph *Gr = _A->m_Graph;
    int n = 0;
    for( int y=_R->y0; y<=_R->y1; y+=_Side )
        for( int x=_R->x0; x<=_R->x1; x+=_Side )
        {
            int ya = (y>y0) ? y : y0, yb = (y+_Side-1<y1) ? y+_Side-1 : y1;
            int xb = (x+_Side-1<_R->x1) ? x+_Side-1 : _R->x1;
            if( ya>yb )
                continue;
            color32 c = ((((x-_R->x0)/_Side) + ((y-_R->y0)/_Side))%2) ? 0xff9a9a9a : 0xffdedede;
            AddQuad(Vertices, Colors, n++, x, ya, xb+1, yb+1, c, c, c, c);
            if( n==TW_PICKER_CHECKER_MAX )
            {
                Gr->DrawTriangles(Gr, 2*n, Vertices, Colors, TW_GRAPH_CULL_NONE);
                n = 0;
            }
        }
    if( n>0 )
        Gr->DrawTriangles(Gr, 2*n, Vertices, Colors, TW_GRAPH_CULL_NONE);
}

// Knobs are light lines, dark either side: 3 light pixels in 5 dark ones.
#define TW_PICKER_KNOB_DARK  0xff202020
#define TW_PICKER_KNOB_LIGHT 0xffffffff

// A knob line through _R, _Half pixels either side of its centre: vertical at
// _T (0..1 left to right) or horizontal at _T (0..1 top to bottom).
static void DrawKnob(const TwPickerDrawArgs *_A, const TwPlotRect *_R, bool _Vertical, float _T, int _Half, color32 _Color)
{
    TwPlotRect Band = *_R;
    if( _Vertical )
    {
        int x = _R->x0 + (int)floorf(Clamp01(_T)*(float)(_R->x1-_R->x0) + 0.5f);
        Band.x0 = x-_Half;
        Band.x1 = x+_Half;
    }
    else
    {
        int y = _R->y0 + (int)floorf(Clamp01(_T)*(float)(_R->y1-_R->y0) + 0.5f);
        Band.y0 = y-_Half;
        Band.y1 = y+_Half;
    }
    FillClipped(_A, &Band, _Color);
}

// The knob on a strip: one line across it.
static void DrawStripKnob(const TwPickerDrawArgs *_A, const TwPlotRect *_R, float _T)
{
    DrawKnob(_A, _R, true, _T, 2, TW_PICKER_KNOB_DARK);
    DrawKnob(_A, _R, true, _T, 1, TW_PICKER_KNOB_LIGHT);
}

void TwColorPicker_Draw(const TwPickerDrawArgs *_A)
{
    ITwGraph *Gr = _A->m_Graph;
    const TwPickerLayout *L = &_A->m_Layout;
    const TwPickerState *S = _A->m_State;
    int ch = _A->m_Font->m_CharHeight;
    float Rgba[4], Hue[3];
    TwColorPicker_RGBA(S, Rgba);
    ColorHSVToRGBf(S->m_HSV[0], 1, 1, &Hue[0], &Hue[1], &Hue[2]);

    // Hue strip: six sectors, each a straight RGB blend between primaries.
    DrawMesh(_A, &L->m_Hue, 6, 1, ShadeHue, NULL);
    DrawStripKnob(_A, &L->m_Hue, S->m_HSV[0]);

    // Saturation x value.
    DrawMesh(_A, &L->m_SV, TW_PICKER_MESH_MAX, TW_PICKER_MESH_MAX, ShadeSV, Hue);
    // Its knob: a cross of two lines through the whole square, both dark
    // ones under both light ones, so that they cross cleanly.
    DrawKnob(_A, &L->m_SV, true, S->m_HSV[1], 2, TW_PICKER_KNOB_DARK);
    DrawKnob(_A, &L->m_SV, false, 1-S->m_HSV[2], 2, TW_PICKER_KNOB_DARK);
    DrawKnob(_A, &L->m_SV, true, S->m_HSV[1], 1, TW_PICKER_KNOB_LIGHT);
    DrawKnob(_A, &L->m_SV, false, 1-S->m_HSV[2], 1, TW_PICKER_KNOB_LIGHT);

    // Alpha over a checker board.
    if( _A->m_HasAlpha )
    {
        int Side = (L->m_Alpha.y1-L->m_Alpha.y0+1)/2;
        DrawChecker(_A, &L->m_Alpha, Side);
        DrawMesh(_A, &L->m_Alpha, 1, 1, ShadeAlpha, Rgba);
        DrawStripKnob(_A, &L->m_Alpha, S->m_Alpha);
    }

    // Header: label on the left, the color and its 0-255 values on the right.
    // The swatch stays put whatever the values: it is placed for the widest
    // ones, three of the font's widest digit each, and the values follow it.
    const TwPlotRect *Hd = &L->m_Header;
    int LabelX = Hd->x0+3;
    int LabelRight = LabelX + TwPlot_TextWidth(_A->m_Font, _A->m_Label);
    TwPlot_DrawText(Gr, _A->m_Font, _A->m_TextObj, &_A->m_Clip, _A->m_Label, LabelX, Hd->y0, _A->m_ColLabel);
    char Values[32];
    int NbValues = _A->m_HasAlpha ? 4 : 3;
    if( _A->m_HasAlpha )
        snprintf(Values, sizeof(Values), "%d,%d,%d,%d", ToByte(Rgba[0]), ToByte(Rgba[1]), ToByte(Rgba[2]), ToByte(Rgba[3]));
    else
        snprintf(Values, sizeof(Values), "%d,%d,%d", ToByte(Rgba[0]), ToByte(Rgba[1]), ToByte(Rgba[2]));
    int DigitW = 0;
    for( unsigned char d='0'; d<='9'; ++d )
        if( _A->m_Font->m_CharWidth[d]>DigitW )
            DigitW = _A->m_Font->m_CharWidth[d];
    int ValuesMaxW = NbValues*3*DigitW + (NbValues-1)*_A->m_Font->m_CharWidth[(unsigned char)','];
    int ValuesX = Hd->x1-3 - ValuesMaxW;
    TwPlotRect Swatch = { ValuesX - ch/2 - 2*ch, Hd->y0+1, ValuesX - ch/2, Hd->y1-1 };
    if( Swatch.x0 >= LabelRight+ch/2 )
    {
        if( _A->m_HasAlpha )
            DrawChecker(_A, &Swatch, (Swatch.y1-Swatch.y0+1)/2);
        FillClipped(_A, &Swatch, ColorFromRGBAf(Rgba[0], Rgba[1], Rgba[2], Rgba[3]));
        TwPlot_DrawText(Gr, _A->m_Font, _A->m_TextObj, &_A->m_Clip, Values, ValuesX, Hd->y0, _A->m_ColValue);
    }

    // Hex row: the code in the bar's value column.
    char Hex[16];
    TwColorPicker_FormatHex(Rgba, _A->m_HasAlpha, Hex);
    TwPlot_DrawText(Gr, _A->m_Font, _A->m_TextObj, &_A->m_Clip, "Hex", L->m_Hex.x0+3, L->m_Hex.y0, _A->m_ColLabel);
    TwPlotRect Field = { _A->m_HexValueX, L->m_Hex.y0, L->m_Hex.x1, L->m_Hex.y1 };
    if( _A->m_ColValueBg!=0 )
        FillClipped(_A, &Field, _A->m_ColValueBg);
    TwPlot_DrawText(Gr, _A->m_Font, _A->m_TextObj, &_A->m_Clip, Hex, _A->m_HexValueX, L->m_Hex.y0, _A->m_ColValue);
}
