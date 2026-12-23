//  ---------------------------------------------------------------------------
//
//  @file       TwPlot.c
//  @brief      Graph widget (TW_TYPE_PLOT1D): see TwPlot.h. The grid follows
//              GLV's GLV_Grid (nice steps, "%.3g" numbers drawn inside the
//              graph), the curve GLV_PlotFunction1D's direct path style.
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

double TwPlot_SampleX(const TwPlot1D *_Data, int _I)
{
    if( _Data->XValues!=NULL )
        return _Data->XValues[_I];
    return _Data->X0 + _I*((_Data->DX!=0) ? (double)_Data->DX : 1.0);
}

// Number of samples with x below _X (or not above it, _OrEqual), XValues
// increasing: where _X would go in them.
static int CountXValuesBelow(const TwPlot1D *_Data, double _X, bool _OrEqual)
{
    int lo = 0, hi = _Data->Count;
    while( lo<hi )
    {
        int mid = lo + (hi-lo)/2;
        double x = _Data->XValues[mid];
        if( x<_X || (_OrEqual && x==_X) )
            lo = mid+1;
        else
            hi = mid;
    }
    return lo;
}

// Index range of the samples with x in [_Lo,_Hi] plus one on each side, to
// reach the edges. False if the range misses the samples.
static bool SamplesInView(const TwPlot1D *_Data, double _Lo, double _Hi, int *_I0, int *_I1)
{
    int n = _Data->Count;
    if( _Data->XValues!=NULL )
    {
        *_I0 = CountXValuesBelow(_Data, _Lo, false) - 1;
        *_I1 = CountXValuesBelow(_Data, _Hi, true);
    }
    else
    {
        double dx = (_Data->DX!=0) ? (double)_Data->DX : 1.0;
        double ia = (_Lo-_Data->X0)/dx, ib = (_Hi-_Data->X0)/dx;
        if( ia>ib ) { double t = ia; ia = ib; ib = t; }
        if( !(ib>=-1) || !(ia<=n) )
            return false;
        if( ia<-1 ) ia = -1;   // clamped while still doubles: a far zoom must not overflow int
        if( ib>n ) ib = n;
        *_I0 = (int)floor(ia)-1;
        *_I1 = (int)ceil(ib)+1;
    }
    if( *_I0<0 ) *_I0 = 0;
    if( *_I1>n-1 ) *_I1 = n-1;
    return *_I0<=*_I1;
}

// y autoscale of all the samples into _Out; false, _Out untouched, if none is finite.
static bool AutoRangeYOver(const TwPlot1D *_Data, double _Out[2])
{
    bool found = false;
    double lo = 0, hi = 0;
    for( int i=0; i<_Data->Count; ++i )
    {
        double v = _Data->Values[i];
        if( !isfinite(v) )
            continue;
        if( !found || v<lo ) lo = v;
        if( !found || v>hi ) hi = v;
        found = true;
    }
    if( !found )
        return false;
    if( hi-lo <= 0 )
    {
        _Out[0] = lo-0.5;
        _Out[1] = hi+0.5;
        return true;
    }
    double margin = 0.05*(hi-lo);
    _Out[0] = lo-margin;
    _Out[1] = hi+margin;
    return true;
}

void TwPlot_AutoRange(const TwPlot1D *_Data, int _Axis, double _Out[2])
{
    _Out[0] = 0;
    _Out[1] = 1;
    if( _Data==NULL || _Data->Values==NULL || _Data->Count<=0 )
        return;
    if( _Axis==TW_PLOT_X )
    {
        double a = TwPlot_SampleX(_Data, 0), b = TwPlot_SampleX(_Data, _Data->Count-1);
        _Out[0] = (a<b) ? a : b;
        _Out[1] = (a<b) ? b : a;
        if( _Out[1]-_Out[0] <= 0 )
        {
            _Out[0] -= 0.5;
            _Out[1] += 0.5;
        }
        return;
    }
    AutoRangeYOver(_Data, _Out);
}

bool TwPlot_CurveExtent(const TwPlot1D *_Data, int _Axis, const double _Window[2], double _Out[2])
{
    if( _Data==NULL || _Data->Values==NULL || _Data->Count<=0 )
        return false;
    bool found = false;
    double lo = 0, hi = 0;
    #define EXTEND(v) do { double v_ = (v); if( !found || v_<lo ) lo = v_; if( !found || v_>hi ) hi = v_; found = true; } while(0)
    for( int i=0; i<_Data->Count; ++i )
    {
        double y0 = _Data->Values[i];
        if( !isfinite(y0) )
            continue;
        double p0[2] = { TwPlot_SampleX(_Data, i), y0 };
        bool HasPrev = i>0 && isfinite(_Data->Values[i-1]);
        bool HasNext = i+1<_Data->Count && isfinite(_Data->Values[i+1]);
        if( !HasPrev && !HasNext )
        {   // a lone sample: a point
            if( p0[1-_Axis]>=_Window[0] && p0[1-_Axis]<=_Window[1] )
                EXTEND(p0[_Axis]);
            continue;
        }
        if( !HasNext )
            continue;
        double p1[2] = { TwPlot_SampleX(_Data, i+1), _Data->Values[i+1] };
        double c0 = p0[1-_Axis], c1 = p1[1-_Axis];
        double ta = 0, tb = 1;
        if( c0==c1 )
        {
            if( c0<_Window[0] || c0>_Window[1] )
                continue;
        }
        else
        {   // part of the segment whose other coordinate is in the window
            double t0 = (_Window[0]-c0)/(c1-c0), t1 = (_Window[1]-c0)/(c1-c0);
            if( t0>t1 )
            {
                double t = t0; t0 = t1; t1 = t;
            }
            if( t0>ta ) ta = t0;
            if( t1<tb ) tb = t1;
            if( ta>tb )
                continue;
        }
        EXTEND(p0[_Axis] + ta*(p1[_Axis]-p0[_Axis]));
        EXTEND(p0[_Axis] + tb*(p1[_Axis]-p0[_Axis]));
    }
    #undef EXTEND
    if( found )
    {
        _Out[0] = lo;
        _Out[1] = hi;
    }
    return found;
}

void TwPlot_AutoRangeIn(const TwPlot1D *_Data, int _Axis, const double _Window[2], double _Out[2])
{
    double e[2];
    if( !TwPlot_CurveExtent(_Data, _Axis, _Window, e) )
    {
        TwPlot_AutoRange(_Data, _Axis, _Out);
        return;
    }
    if( e[1]-e[0] <= 0 )
    {
        _Out[0] = e[0]-0.5;
        _Out[1] = e[1]+0.5;
        return;
    }
    double margin = (_Axis==TW_PLOT_Y) ? 0.05*(e[1]-e[0]) : 0;
    _Out[0] = e[0]-margin;
    _Out[1] = e[1]+margin;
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

int TwPlot_EmitCurve(const TwPlot1D *_Data, const double _View[2][2], const TwPlotRect *_Area, const TwPlotRect *_Clip, TwPlotSegmentFn _Fn, void *_Ctx)
{
    if( _Data==NULL || _Data->Values==NULL || _Data->Count<=0 )
        return 0;
    CurveEmitter e = { _Clip, _Fn, _Ctx, 0 };
    int n = _Data->Count;
    int i0, i1;
    if( !SamplesInView(_Data, _View[0][0], _View[0][1], &i0, &i1) )
        return 0;

    double ax0 = _Area->x0, ax1 = _Area->x1, ay0 = _Area->y1, ay1 = _Area->y0; // y grows downwards
    int width = _Area->x1-_Area->x0+1;
    if( n==1 )
    {
        double px = TwPlot_ToPixel(_View[0], ax0, ax1, TwPlot_SampleX(_Data, 0));
        double py = TwPlot_ToPixel(_View[1], ay0, ay1, _Data->Values[0]);
        if( isfinite(_Data->Values[0]) )
            EmitClipped(&e, px-1, py, px+1, py);
        return e.m_Count;
    }

    if( i1-i0+1 <= 2*width )
    {
        for( int i=i0; i<i1; ++i )
        {
            double v0 = _Data->Values[i], v1 = _Data->Values[i+1];
            if( !isfinite(v0) || !isfinite(v1) )
                continue;
            EmitClipped(&e, TwPlot_ToPixel(_View[0], ax0, ax1, TwPlot_SampleX(_Data, i)),   TwPlot_ToPixel(_View[1], ay0, ay1, v0),
                            TwPlot_ToPixel(_View[0], ax0, ax1, TwPlot_SampleX(_Data, i+1)), TwPlot_ToPixel(_View[1], ay0, ay1, v1));
        }
        return e.m_Count;
    }

    // Decimated: per pixel column, the span between its lowest and highest
    // sample, then a join from its last sample to the next column's first.
    bool inColumn = false, hasPrev = false;
    double col = 0, cx = 0, last = 0, lo = 0, hi = 0, prevX = 0, prevY = 0;
    for( int i=i0; i<=i1+1; ++i )
    {
        bool end = (i>i1);
        double v = end ? 0 : _Data->Values[i];
        double px = 0, py = 0, c = 0;
        if( !end && isfinite(v) )
        {
            px = TwPlot_ToPixel(_View[0], ax0, ax1, TwPlot_SampleX(_Data, i));
            py = TwPlot_ToPixel(_View[1], ay0, ay1, v);
            c = floor(px);
            if( inColumn && c==col )
            {
                last = py;
                if( py<lo ) lo = py;
                if( py>hi ) hi = py;
                continue;
            }
        }
        if( inColumn )
        {
            if( hi>lo )
                EmitClipped(&e, cx, lo, cx, hi);
            prevX = cx;
            prevY = last;
            hasPrev = true;
            inColumn = false;
        }
        if( end )
            break;
        if( !isfinite(v) )
        {
            hasPrev = false;
            continue;
        }
        if( hasPrev )
            EmitClipped(&e, prevX, prevY, px, py);
        inColumn = true;
        col = c;
        cx = px;
        last = lo = hi = py;
    }
    return e.m_Count;
}

int TwPlot_NearestSample(const TwPlot1D *_Data, double _X)
{
    if( _Data==NULL || _Data->Values==NULL || _Data->Count<=0 )
        return -1;
    int n = _Data->Count;
    if( _Data->XValues!=NULL )
    {   // the samples either side of _X, then the closer of the two
        int k = CountXValuesBelow(_Data, _X, false);
        if( k<=0 )
            return 0;
        if( k>=n )
            return n-1;
        return (_Data->XValues[k]-_X < _X-_Data->XValues[k-1]) ? k : k-1;
    }
    double t = floor((_X-_Data->X0)/((_Data->DX!=0) ? (double)_Data->DX : 1.0) + 0.5);
    if( !(t>0) )
        return 0;
    if( t>n-1 )
        return n-1;
    return (int)t;
}

int TwPlot_TextWidth(const CTexFont *_Font, const char *_Text)
{
    int w = 0;
    for( const unsigned char *c=(const unsigned char *)_Text; *c; ++c )
        w += _Font->m_CharWidth[*c];
    return w;
}

static int RoundPx(double _V)
{
    return (int)floor(_V+0.5);
}

static void DrawCurveSegment(void *_Ctx, double _X0, double _Y0, double _X1, double _Y1)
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
    int w = TwPlot_TextWidth(_A->m_Font, text);
    const TwPlotRect *c = &_A->m_Clip;
    if( _X<c->x0 || _X+w>c->x1 || _Y<c->y0 || _Y+_A->m_Font->m_CharHeight>c->y1 )
        return;   // only whole numbers: text is not clipped
    const char *line = text;
    _A->m_Graph->BuildText(_A->m_Graph, _A->m_TextObj, &line, NULL, NULL, 1, _A->m_Font, 0, 0);
    _A->m_Graph->DrawText(_A->m_Graph, _A->m_TextObj, _X, _Y, _A->m_ColNumbers, 0);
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

    TwPlot_EmitCurve(_A->m_Data, _A->m_View, ar, cl, DrawCurveSegment, (void *)_A);
}
