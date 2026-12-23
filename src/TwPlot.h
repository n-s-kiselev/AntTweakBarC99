//  ---------------------------------------------------------------------------
//
//  @file       TwPlot.h
//  @brief      XY plot widget (TW_TYPE_PLOTXY): points (x, y) joined in
//              their order by straight lines. Axis ranges, grid steps,
//              clipping, the line as pixel segments, the point nearest the
//              mouse, and drawing of the grid and line through ITwGraph.
//              Knows nothing about bars: TwBar.c places the plot, handles
//              the mouse and draws the frame and buttons.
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

// The line is drawn point to point in array order: the points may lie in any
// order on the plane (a closed figure, a spiral, a scatter path). A point whose
// x or y is not finite breaks the line; a point with no valid neighbour is
// drawn as a dot.

// The extent along _Axis of the line as drawn where its other coordinate lies
// within _Window (lo<=hi, infinite bounds allowed). A segment crossing a window
// bound counts up to the crossing. False, _Out untouched, if no part of the
// line is in the window.
bool TwPlot_CurveExtent(const TwPlotXY *_Data, int _Axis, const double _Window[2], double _Out[2]);

// The range an axis shows in autoscale: exactly the extent of all the points,
// from the lowest to the highest. A flat extent gets +-0.5 around its value,
// no points [0,1].
void TwPlot_AutoRange(const TwPlotXY *_Data, int _Axis, double _Out[2]);

// The same, fitted to the part of the line within _Window on the other axis.
// Without any of the line in the window, TwPlot_AutoRange.
void TwPlot_AutoRangeIn(const TwPlotXY *_Data, int _Axis, const double _Window[2], double _Out[2]);

// Linear map between an axis range and pixels: _Range[0] lands on _P0 and
// _Range[1] on _P1 (pass the bottom as _P0 for y, which grows downwards).
double TwPlot_ToPixel(const double _Range[2], double _P0, double _P1, double _Value);
double TwPlot_FromPixel(const double _Range[2], double _P0, double _P1, double _Pixel);

// Scales _Range by _Factor (<1 zooms in) keeping _Pivot where it is.
void TwPlot_Zoom(double _Range[2], double _Factor, double _Pivot);

// Liang-Barsky: clips the segment to _Clip; false if nothing is left.
bool TwPlot_ClipSegment(double *_X0, double *_Y0, double *_X1, double *_Y1, const TwPlotRect *_Clip);

// The line as pixel segments, clipped to _Clip. A point less than a pixel from
// the last point drawn to (along both axes) is skipped, so dense data costs
// about one segment per pixel travelled. Returns the number of segments.
typedef void (*TwPlotSegmentFn)(void *_Ctx, double _X0, double _Y0, double _X1, double _Y1);
int TwPlot_EmitCurve(const TwPlotXY *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, TwPlotSegmentFn _Fn, void *_Ctx);

// Index of the valid point drawn nearest (on screen) to pixel (_Px,_Py), among
// those inside _Clip, its pixel position in *_OutX/*_OutY; -1 if none is.
int TwPlot_NearestPoint(const TwPlotXY *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, double _Px, double _Py, double *_OutX, double *_OutY);

// Pixel width of _Text in _Font.
int TwPlot_TextWidth(const CTexFont *_Font, const char *_Text);

// Draws one line of text at (_X,_Y) through the scratch _TextObj, only if all of
// it lies inside _Clip: text is not clipped.
void TwPlot_DrawText(ITwGraph *_Gr, const CTexFont *_Font, void *_TextObj, const TwPlotRect *_Clip, const char *_Text, int _X, int _Y, color32 _Color);

typedef struct TwPlotDrawArgs
{
    ITwGraph *          m_Graph;
    const CTexFont *    m_Font;
    void *              m_TextObj;      // scratch text object, rebuilt for each number
    const TwPlotXY *    m_Data;
    double              m_View[2][2];   // visible range of x and y
    TwPlotRect          m_Area;         // the graph inside its frame
    TwPlotRect          m_Clip;         // the part of m_Area on screen
    color32             m_ColGrid;
    color32             m_ColAxis;
    color32             m_ColNumbers;
    color32             m_ColCurve;     // the line
} TwPlotDrawArgs;

// Draws the grid, its numbers, the zero axes and the line.
void TwPlot_Draw(const TwPlotDrawArgs *_Args);

#endif // !defined ANT_TW_PLOT_INCLUDED
