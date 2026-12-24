//  ---------------------------------------------------------------------------
//
//  @file       TwColors.h
//  @brief      Color conversions
//  @author     Philippe Decaudin
//  @license    This file is part of the AntTweakBar library.
//              For conditions of distribution and use, see License.txt
//
//  note:       Private header
//
//  ---------------------------------------------------------------------------


#if !defined ANT_TW_COLORS_INCLUDED
#define ANT_TW_COLORS_INCLUDED


//  ---------------------------------------------------------------------------


typedef unsigned int color32;


// static: each translation unit gets its own copy (plain C99 has no
// cross-TU-merged inline const the way C++ does); safe here since the only
// code that takes their address (CTwVar's m_ColorPtr/m_BgColorPtr in
// TwBar.cpp) stores and dereferences it within that same translation unit -
// no cross-TU pointer-identity comparison exists anywhere in this codebase.
static const color32 COLOR32_BLACK     = 0xff000000;   // Black
static const color32 COLOR32_WHITE     = 0xffffffff;   // White
static const color32 COLOR32_ZERO      = 0x00000000;   // Zero
static const color32 COLOR32_RED       = 0xffff0000;   // Red
static const color32 COLOR32_GREEN     = 0xff00ff00;   // Green
static const color32 COLOR32_BLUE      = 0xff0000ff;   // Blue


static inline int TClampInt(int _X, int _Limit1, int _Limit2)
{
    if( _Limit1<_Limit2 )
        return (_X<=_Limit1) ? _Limit1 : ( (_X>=_Limit2) ? _Limit2 : _X );
    else
        return (_X<=_Limit2) ? _Limit2 : ( (_X>=_Limit1) ? _Limit1 : _X );
}

static inline float TClampFloat(float _X, float _Limit1, float _Limit2)
{
    if( _Limit1<_Limit2 )
        return (_X<=_Limit1) ? _Limit1 : ( (_X>=_Limit2) ? _Limit2 : _X );
    else
        return (_X<=_Limit2) ? _Limit2 : ( (_X>=_Limit1) ? _Limit1 : _X );
}

static inline color32 Color32FromARGBi(int _A, int _R, int _G, int _B)
{
    return (((color32)TClampInt(_A, 0, 255))<<24) | (((color32)TClampInt(_R, 0, 255))<<16) | (((color32)TClampInt(_G, 0, 255))<<8) | ((color32)TClampInt(_B, 0, 255));
}

static inline color32 Color32FromARGBf(float _A, float _R, float _G, float _B)
{
    return (((color32)TClampFloat(_A*256.0f, 0.0f, 255.0f))<<24) | (((color32)TClampFloat(_R*256.0f, 0.0f, 255.0f))<<16) | (((color32)TClampFloat(_G*256.0f, 0.0f, 255.0f))<<8) | ((color32)TClampFloat(_B*256.0f, 0.0f, 255.0f));
}

static inline void Color32ToARGBi(color32 _Color, int *_A, int *_R, int *_G, int *_B)
{
    if(_A) *_A = (_Color>>24)&0xff;
    if(_R) *_R = (_Color>>16)&0xff;
    if(_G) *_G = (_Color>>8)&0xff;
    if(_B) *_B = _Color&0xff;
}

static inline void Color32ToARGBf(color32 _Color, float *_A, float *_R, float *_G, float *_B)
{
    if(_A) *_A = (1.0f/255.0f)*(float)((_Color>>24)&0xff);
    if(_R) *_R = (1.0f/255.0f)*(float)((_Color>>16)&0xff);
    if(_G) *_G = (1.0f/255.0f)*(float)((_Color>>8)&0xff);
    if(_B) *_B = (1.0f/255.0f)*(float)(_Color&0xff);
}

void ColorRGBToHLSf(float _R, float _G, float _B, float *_Hue, float *_Light, float *_Saturation);

void ColorRGBToHLSi(int _R, int _G, int _B, int *_Hue, int *_Light, int *_Saturation);

void ColorHLSToRGBf(float _Hue, float _Light, float _Saturation, float *_R, float *_G, float *_B);

void ColorHLSToRGBi(int _Hue, int _Light, int _Saturation, int *_R, int *_G, int *_B);

color32 ColorBlend(color32 _Color1, color32 _Color2, float _S);

// HSV, all in [0,1]: hue 0 red, 1/3 green, 2/3 blue (1 is red again).
// The hue of a gray (and the saturation of black) is undefined: 0 is returned.
void ColorRGBToHSVf(float _R, float _G, float _B, float *_Hue, float *_Saturation, float *_Value);

void ColorHSVToRGBf(float _Hue, float _Saturation, float _Value, float *_R, float *_G, float *_B);


//  ---------------------------------------------------------------------------


#endif // !defined ANT_TW_COLORS_INCLUDED
