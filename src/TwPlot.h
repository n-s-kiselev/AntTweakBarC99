//  ---------------------------------------------------------------------------
//
//  @file       TwPlot.h
//  @brief      Graph widget (TW_TYPE_PLOT1D): axis ranges, grid steps,
//              clipping, the decimated curve, and drawing of the grid and
//              curve through ITwGraph. Knows nothing about bars: TwBar.c
//              places the graph, handles the mouse and draws the frame.
//
//  note:       Private header
//
//  ---------------------------------------------------------------------------

#if !defined ANT_TW_PLOT_INCLUDED
#define ANT_TW_PLOT_INCLUDED

#include <AntTweakBar.h>
#include "TwGraph.h"
#include <stdbool.h>

enum { TW_PLOT_X = 0, TW_PLOT_Y = 1 };

// Pixel rectangle, bounds included.
typedef struct TwPlotRect { int x0, y0, x1, y1; } TwPlotRect;

// Step between grid lines: 1, 2 or 5 times a power of ten, the smallest one
// that cuts _Span into at most _MaxTicks parts.
double TwPlot_NiceStep(double _Span, double _MaxTicks);

// x of sample _I: XValues[_I], or X0 + _I*DX (DX 0 meaning 1).
double TwPlot_SampleX(const TwPlot1D *_Data, int _I);

// The range an axis shows in autoscale: x spans the samples exactly, y spans
// the finite values with 5% margins. Flat data gets +-0.5 around its value,
// no data [0,1].
void TwPlot_AutoRange(const TwPlot1D *_Data, int _Axis, double _Out[2]);

// The extent along _Axis of the curve as drawn (straight segments between
// finite samples) where its other coordinate lies within _Window (lo<=hi,
// infinite bounds allowed). A segment crossing a window bound counts up to the
// crossing. False, _Out untouched, if no part of the curve is in the window.
bool TwPlot_CurveExtent(const TwPlot1D *_Data, int _Axis, const double _Window[2], double _Out[2]);

// Autoscale of one axis fitted to the part of the curve within _Window on the
// other axis: y spans that part's values with 5% margins, x its x exactly
// (flat spans get +-0.5). Without any curve in the window, TwPlot_AutoRange.
void TwPlot_AutoRangeIn(const TwPlot1D *_Data, int _Axis, const double _Window[2], double _Out[2]);

// Linear map between an axis range and pixels: _Range[0] lands on _P0 and
// _Range[1] on _P1 (pass the bottom as _P0 for y, which grows downwards).
double TwPlot_ToPixel(const double _Range[2], double _P0, double _P1, double _Value);
double TwPlot_FromPixel(const double _Range[2], double _P0, double _P1, double _Pixel);

// Scales _Range by _Factor (<1 zooms in) keeping _Pivot where it is.
void TwPlot_Zoom(double _Range[2], double _Factor, double _Pivot);

// Liang-Barsky: clips the segment to _Clip; false if nothing is left.
bool TwPlot_ClipSegment(double *_X0, double *_Y0, double *_X1, double *_Y1, const TwPlotRect *_Clip);

// The curve as pixel segments, already clipped to _Clip. With more than two
// samples per pixel column it is decimated to the min-max span of each column
// plus the join to the next one, so the segment count stays about 2*width.
// Non-finite samples break the curve. Returns the number of segments.
typedef void (*TwPlotSegmentFn)(void *_Ctx, double _X0, double _Y0, double _X1, double _Y1);
int TwPlot_EmitCurve(const TwPlot1D *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, TwPlotSegmentFn _Fn, void *_Ctx);

// Index of the sample nearest to _X, or -1 without data.
int TwPlot_NearestSample(const TwPlot1D *_Data, double _X);

// Pixel width of _Text in _Font.
int TwPlot_TextWidth(const CTexFont *_Font, const char *_Text);

typedef struct TwPlotDrawArgs
{
    ITwGraph *          m_Graph;
    const CTexFont *    m_Font;
    void *              m_TextObj;      // scratch text object, rebuilt for each number
    const TwPlot1D *    m_Data;
    double              m_View[2][2];   // visible range of x and y
    TwPlotRect          m_Area;         // the graph inside its frame
    TwPlotRect          m_Clip;         // the part of m_Area on screen
    color32             m_ColGrid;
    color32             m_ColAxis;
    color32             m_ColNumbers;
    color32             m_ColCurve;
} TwPlotDrawArgs;

// Draws the grid, its numbers, the zero axes and the curve.
void TwPlot_Draw(const TwPlotDrawArgs *_Args);

#endif // !defined ANT_TW_PLOT_INCLUDED
