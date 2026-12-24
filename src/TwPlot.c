//  ---------------------------------------------------------------------------
//
//  @file       TwPlot.c
//  @brief      XY plot widget (TW_TYPE_PLOTXY): see TwPlot.h. The grid follows
//              GLV's GLV_Grid (nice steps, "%.3g" numbers drawn inside the
//              graph); the points are joined by straight antialiased lines.
//
//  ---------------------------------------------------------------------------

#include "TwPlot.h"
#include <math.h>
#include <stdio.h>

double TwPlot_NiceStep(double _Span, double _MaxTicks)
{
    if( !(_Span>0) || !isfinite(_Span) )
        return 1;
    if( _MaxTicks<1 )
        _MaxTicks = 1;
    double raw = _Span/_MaxTicks;
    double p = pow(10.0, floor(log10(raw)));
    static const double mult[] = { 1, 2, 5, 10 };
    for( int i=0; i<4; ++i )
        if( mult[i]*p >= raw*(1-1e-9) )
            return mult[i]*p;
    return 10*p;
}

// Point _I as { x, y }; false if either is not finite (the point breaks the line).
static bool PointAt(const TwPlotXY *_Data, int _I, double _P[2])
{
    _P[0] = _Data->X[_I];
    _P[1] = _Data->Y[_I];
    return isfinite(_P[0]) && isfinite(_P[1]);
}

static bool HasPoints(const TwPlotXY *_Data)
{
    return _Data!=NULL && _Data->X!=NULL && _Data->Y!=NULL && _Data->Count>0;
}

bool TwPlot_CurveExtent(const TwPlotXY *_Data, int _Axis, const double _Window[2], double _Out[2])
{
    if( !HasPoints(_Data) )
        return false;
    bool found = false;
    double lo = 0, hi = 0;
    #define EXTEND(v) do { double v_ = (v); if( !found || v_<lo ) lo = v_; if( !found || v_>hi ) hi = v_; found = true; } while(0)
    double p0[2], p1[2] = { 0, 0 };
    bool Valid = PointAt(_Data, 0, p0);
    bool HasPrev = false;
    for( int i=0; i<_Data->Count; ++i )
    {
        bool HasNext = i+1<_Data->Count && PointAt(_Data, i+1, p1);
        if( !Valid )
        {
            HasPrev = false;
        }
        else if( !HasNext )
        {   // the end of a line: counted with its segment, or alone as a point
            if( !HasPrev && p0[1-_Axis]>=_Window[0] && p0[1-_Axis]<=_Window[1] )
                EXTEND(p0[_Axis]);
            HasPrev = false;
        }
        else
        {
            double c0 = p0[1-_Axis], c1 = p1[1-_Axis];
            double ta = 0, tb = 1;
            bool In = true;
            if( c0==c1 )
                In = c0>=_Window[0] && c0<=_Window[1];
            else
            {   // the part of the segment whose other coordinate is in the window
                double t0 = (_Window[0]-c0)/(c1-c0), t1 = (_Window[1]-c0)/(c1-c0);
                if( t0>t1 )
                {
                    double t = t0; t0 = t1; t1 = t;
                }
                if( t0>ta ) ta = t0;
                if( t1<tb ) tb = t1;
                In = ta<=tb;
            }
            if( In )
            {
                EXTEND(p0[_Axis] + ta*(p1[_Axis]-p0[_Axis]));
                EXTEND(p0[_Axis] + tb*(p1[_Axis]-p0[_Axis]));
            }
            HasPrev = true;
        }
        Valid = HasNext;
        p0[0] = p1[0];
        p0[1] = p1[1];
    }
    #undef EXTEND
    if( found )
    {
        _Out[0] = lo;
        _Out[1] = hi;
    }
    return found;
}

// Axis range of the extent _E: exactly the extent, or +-0.5 around it if it is
// flat (an axis needs a span).
static void FitRange(const double _E[2], double _Out[2])
{
    bool Flat = _E[1]-_E[0] <= 0;
    _Out[0] = Flat ? _E[0]-0.5 : _E[0];
    _Out[1] = Flat ? _E[1]+0.5 : _E[1];
}

void TwPlot_AutoRange(const TwPlotXY *_Data, int _Axis, double _Out[2])
{
    static const double All[2] = { -INFINITY, INFINITY };
    double e[2];
    if( TwPlot_CurveExtent(_Data, _Axis, All, e) )
        FitRange(e, _Out);
    else
    {
        _Out[0] = 0;
        _Out[1] = 1;
    }
}

void TwPlot_AutoRangeIn(const TwPlotXY *_Data, int _Axis, const double _Window[2], double _Out[2])
{
    double e[2];
    if( TwPlot_CurveExtent(_Data, _Axis, _Window, e) )
        FitRange(e, _Out);
    else
        TwPlot_AutoRange(_Data, _Axis, _Out);
}

double TwPlot_ToPixel(const double _Range[2], double _P0, double _P1, double _Value)
{
    double span = _Range[1]-_Range[0];
    if( span==0 )
        return _P0;
    return _P0 + (_Value-_Range[0])/span*(_P1-_P0);
}

double TwPlot_FromPixel(const double _Range[2], double _P0, double _P1, double _Pixel)
{
    if( _P1==_P0 )
        return _Range[0];
    return _Range[0] + (_Pixel-_P0)/(_P1-_P0)*(_Range[1]-_Range[0]);
}

void TwPlot_Zoom(double _Range[2], double _Factor, double _Pivot)
{
    _Range[0] = _Pivot + (_Range[0]-_Pivot)*_Factor;
    _Range[1] = _Pivot + (_Range[1]-_Pivot)*_Factor;
}

bool TwPlot_ClipSegment(double *_X0, double *_Y0, double *_X1, double *_Y1, const TwPlotRect *_Clip)
{
    double dx = *_X1-*_X0, dy = *_Y1-*_Y0;
    double p[4] = { -dx, dx, -dy, dy };
    double q[4] = { *_X0-_Clip->x0, _Clip->x1-*_X0, *_Y0-_Clip->y0, _Clip->y1-*_Y0 };
    double t0 = 0, t1 = 1;
    for( int i=0; i<4; ++i )
    {
        if( p[i]==0 )
        {
            if( q[i]<0 )
                return false;   // parallel to this edge and outside it
            continue;
        }
        double t = q[i]/p[i];
        if( p[i]<0 )
        {
            if( t>t1 ) return false;
            if( t>t0 ) t0 = t;
        }
        else
        {
            if( t<t0 ) return false;
            if( t<t1 ) t1 = t;
        }
    }
    double x0 = *_X0, y0 = *_Y0;
    *_X0 = x0 + t0*dx;
    *_Y0 = y0 + t0*dy;
    *_X1 = x0 + t1*dx;
    *_Y1 = y0 + t1*dy;
    return true;
}

typedef struct CurveEmitter
{
    const TwPlotRect *  m_Clip;
    TwPlotSegmentFn     m_Fn;
    void *              m_Ctx;
    int                 m_Count;
} CurveEmitter;

static void EmitClipped(CurveEmitter *_E, double _X0, double _Y0, double _X1, double _Y1)
{
    if( !TwPlot_ClipSegment(&_X0, &_Y0, &_X1, &_Y1, _E->m_Clip) )
        return;
    if( _E->m_Fn )
        _E->m_Fn(_E->m_Ctx, _X0, _Y0, _X1, _Y1);
    ++_E->m_Count;
}

int TwPlot_EmitCurve(const TwPlotXY *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, TwPlotSegmentFn _Fn, void *_Ctx)
{
    if( !HasPoints(_Data) )
        return 0;
    CurveEmitter e = { _Clip, _Fn, _Ctx, 0 };
    double ax0 = _Area->x0, ax1 = _Area->x1, ay0 = _Area->y1, ay1 = _Area->y0; // y grows downwards

    // The pen is the last point drawn to. A point less than a pixel from the pen
    // along both axes adds nothing visible and is skipped, whatever order the
    // points come in, so dense data costs about one segment per pixel the line
    // travels, and noise within a pixel costs none. A line that never moves a
    // pixel away from its first point (a lone point, say) is drawn as a dot.
    bool HasPen = false, Drawn = false;
    double PenX = 0, PenY = 0;
    for( int i=0; i<=_Data->Count; ++i )
    {
        double p[2];
        bool Valid = i<_Data->Count && PointAt(_Data, i, p);
        if( !Valid )
        {
            if( HasPen && !Drawn )
                EmitClipped(&e, PenX-1, PenY, PenX+1, PenY);
            HasPen = false;
            continue;
        }
        double px = TwPlot_ToPixel(_View[0], ax0, ax1, p[0]);
        double py = TwPlot_ToPixel(_View[1], ay0, ay1, p[1]);
        if( !HasPen )
        {
            HasPen = true;
            Drawn = false;
        }
        else
        {
            if( fabs(px-PenX)<1 && fabs(py-PenY)<1 )
                continue;
            EmitClipped(&e, PenX, PenY, px, py);
            Drawn = true;
        }
        PenX = px;
        PenY = py;
    }
    return e.m_Count;
}

int TwPlot_NearestPoint(const TwPlotXY *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, double _Px, double _Py, double *_OutX, double *_OutY)
{
    if( !HasPoints(_Data) )
        return -1;
    int Best = -1;
    double BestD2 = 0;
    for( int i=0; i<_Data->Count; ++i )
    {
        double p[2];
        if( !PointAt(_Data, i, p) )
            continue;
        double px = TwPlot_ToPixel(_View[0], _Area->x0, _Area->x1, p[0]);
        double py = TwPlot_ToPixel(_View[1], _Area->y1, _Area->y0, p[1]);
        if( px<_Clip->x0 || px>_Clip->x1+1 || py<_Clip->y0 || py>_Clip->y1+1 )
            continue;
        double d2 = (px-_Px)*(px-_Px) + (py-_Py)*(py-_Py);
        if( Best<0 || d2<BestD2 )
        {
            Best = i;
            BestD2 = d2;
            *_OutX = px;
            *_OutY = py;
        }
    }
    return Best;
}

int TwPlot_TextWidth(const CTexFont *_Font, const char *_Text)
{
    int w = 0;
    for( const unsigned char *c=(const unsigned char *)_Text; *c; ++c )
        w += _Font->m_CharWidth[*c];
    return w;
}

void TwPlot_DrawText(ITwGraph *_Gr, const CTexFont *_Font, void *_TextObj, const TwPlotRect *_Clip, const char *_Text, int _X, int _Y, color32 _Color)
{
    int w = TwPlot_TextWidth(_Font, _Text);
    if( _X<_Clip->x0 || _X+w-1>_Clip->x1 || _Y<_Clip->y0 || _Y+_Font->m_CharHeight-1>_Clip->y1 )   // the text covers _X.._X+w-1
        return;
    _Gr->BuildText(_Gr, _TextObj, &_Text, NULL, NULL, 1, _Font, 0, 0);
    _Gr->DrawText(_Gr, _TextObj, _X, _Y, _Color, 0);
}

static int RoundPx(double _V)
{
    return (int)floor(_V+0.5);
}

static void DrawLineSegment(void *_Ctx, double _X0, double _Y0, double _X1, double _Y1)
{
    const TwPlotDrawArgs *a = (const TwPlotDrawArgs *)_Ctx;
    a->m_Graph->DrawLine(a->m_Graph, RoundPx(_X0), RoundPx(_Y0), RoundPx(_X1), RoundPx(_Y1), a->m_ColCurve, a->m_ColCurve, true);
}

static void DrawNumber(const TwPlotDrawArgs *_A, double _Value, double _Step, int _X, int _Y)
{
    char text[32];
    if( fabs(_Value) < 1e-6*_Step )
        _Value = 0;   // no "-1.2e-17" at the origin
    snprintf(text, sizeof(text), "%.3g", _Value);
    TwPlot_DrawText(_A->m_Graph, _A->m_Font, _A->m_TextObj, &_A->m_Clip, text, _X, _Y, _A->m_ColNumbers);
}

void TwPlot_Draw(const TwPlotDrawArgs *_A)
{
    ITwGraph *Gr = _A->m_Graph;
    const TwPlotRect *ar = &_A->m_Area, *cl = &_A->m_Clip;
    int ch = _A->m_Font->m_CharHeight;
    if( cl->x0>cl->x1 || cl->y0>cl->y1 )
        return;

    // Grid lines and their numbers, as GLV_Grid: x numbers along the bottom,
    // right of their line; y numbers along the left, under their line.
    for( int axis=0; axis<2; ++axis )
    {
        const double *r = _A->m_View[axis];
        double p0 = axis ? ar->y1 : ar->x0, p1 = axis ? ar->y0 : ar->x1;
        double maxTicks = axis ? (ar->y1-ar->y0)/(2.0*ch) : (ar->x1-ar->x0)/(5.0*ch);
        double step = TwPlot_NiceStep(r[1]-r[0], maxTicks<2 ? 2 : maxTicks);
        double first = ceil(r[0]/step);
        for( int k=0; k<1000; ++k )
        {
            double v = (first+k)*step;
            if( v>r[1] )
                break;
            int p = RoundPx(TwPlot_ToPixel(r, p0, p1, v));
            color32 col = (fabs(v)<1e-6*step) ? _A->m_ColAxis : _A->m_ColGrid;
            if( axis==TW_PLOT_X )
            {
                if( p>=cl->x0 && p<=cl->x1 )
                    Gr->DrawLine(Gr, p, cl->y0, p, cl->y1, col, col, false);
                DrawNumber(_A, v, step, p+2, ar->y1-ch);
            }
            else
            {
                if( p>=cl->y0 && p<=cl->y1 )
                    Gr->DrawLine(Gr, cl->x0, p, cl->x1, p, col, col, false);
                if( p+1>=ar->y0 && p+1+ch<=ar->y1-ch )
                    DrawNumber(_A, v, step, ar->x0+2, p+1);
            }
        }
    }

    TwPlot_EmitCurve(_A->m_Data, _A->m_View, ar, cl, DrawLineSegment, (void *)_A);
}
