//  ---------------------------------------------------------------------------
//
//  @file       TwTabRail.c
//  @brief      Tab rail of a tabbed bar: see TwTabRail.h.
//
//  ---------------------------------------------------------------------------

#include "TwTabRail.h"
#include <stddef.h>

// Puts tabs from _First down from row _Y while they end at or above _Limit;
// returns how many, and in *_Next (if not NULL) the row the next tab would start
// on. _TabY0 may be NULL when only the count is wanted.
static int PlaceTabs(int _Y, int _Limit, int _Gap, const int *_Lengths, int _NbTabs, int _First, int *_TabY0, int *_Next)
{
    int n = 0;
    for( int i=_First; i<_NbTabs; ++i )
    {
        if( _Y+_Lengths[i]>_Limit )
            break;
        if( _TabY0!=NULL )
            _TabY0[i] = _Y;
        _Y += _Lengths[i]+_Gap;
        ++n;
    }
    if( _Next!=NULL )
        *_Next = _Y;
    return n;
}

// _First kept among the _NbTabs (>0) tabs.
static int FirstInRange(int _First, int _NbTabs)
{
    return (_First<0) ? 0 : (_First>=_NbTabs ? _NbTabs-1 : _First);
}

void TwTabRail_Layout(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First, int *_TabY0, TwTabRailLayout *_Out)
{
    TwTabRailLayout L = { 0, 0, false, false, false, 0, 0, _ArrowSide };
    if( _NbTabs<=0 )
    {
        *_Out = L;
        return;
    }
    L.m_First = FirstInRange(_First, _NbTabs);
    int y = _Y0;
    if( L.m_First>0 )
    {
        L.m_Up = true;
        L.m_UpY0 = y;
        y += _ArrowSide+_Gap;
    }
    int limit = _Y1;
    if( L.m_First+PlaceTabs(y, limit, _Gap, _Lengths, _NbTabs, L.m_First, NULL, NULL)<_NbTabs )
    {
        L.m_Down = true;
        L.m_DownY0 = _Y1-_ArrowSide;
        limit = L.m_DownY0-_Gap;
    }
    int next;
    L.m_Count = PlaceTabs(y, limit, _Gap, _Lengths, _NbTabs, L.m_First, _TabY0, &next);
    // The next tab shows above the down arrow, as far as it reaches there.
    if( L.m_Down && next<L.m_DownY0 )
    {
        L.m_Partial = true;
        if( _TabY0!=NULL )
            _TabY0[L.m_First+L.m_Count] = next;
    }
    *_Out = L;
}

int TwTabRail_ClampFirst(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First)
{
    if( _NbTabs<=0 )
        return 0;
    int first = FirstInRange(_First, _NbTabs);
    while( first>0 )
    {
        TwTabRailLayout L;
        TwTabRail_Layout(_Y0, _Y1, _ArrowSide, _Gap, _Lengths, _NbTabs, first-1, NULL, &L);
        if( L.m_Down )
            break;
        --first;
    }
    return first;
}

int TwTabRail_ScrollToShow(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First, int _Index)
{
    if( _Index<0 || _Index>=_NbTabs )
        return _First;
    if( _Index<=_First )
        return _Index;
    int first = _First;
    while( first<_Index )
    {
        TwTabRailLayout L;
        TwTabRail_Layout(_Y0, _Y1, _ArrowSide, _Gap, _Lengths, _NbTabs, first, NULL, &L);
        if( _Index<L.m_First+L.m_Count )
            break;
        ++first;
    }
    return first;
}

int TwTabRail_HitTest(const TwTabRailLayout *_Layout, const int *_TabY0, const int *_Lengths, int _Y)
{
    const TwTabRailLayout *L = _Layout;
    if( L->m_Up && _Y>=L->m_UpY0 && _Y<L->m_UpY0+L->m_ArrowSide )
        return TW_TABRAIL_UP;
    if( L->m_Down && _Y>=L->m_DownY0 && _Y<L->m_DownY0+L->m_ArrowSide )
        return TW_TABRAIL_DOWN;
    for( int i=L->m_First; i<L->m_First+L->m_Count; ++i )
        if( _Y>=_TabY0[i] && _Y<_TabY0[i]+_Lengths[i] )
            return i;
    int p = L->m_First+L->m_Count;
    if( L->m_Partial && _Y>=_TabY0[p] && _Y<L->m_DownY0 )
        return p;
    return TW_TABRAIL_NONE;
}
