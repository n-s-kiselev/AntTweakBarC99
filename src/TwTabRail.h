//  ---------------------------------------------------------------------------
//
//  @file       TwTabRail.h
//  @brief      Tab rail of a tabbed bar ("tabbed=true"): the vertical strip of
//              tabs at the bar's left edge. Where the tabs go along the rail,
//              which of them fit, the arrows that scroll the rail when they do
//              not all fit, and what is under the mouse. Knows nothing about
//              bars: TwBar.c collects the tabs, draws them and handles the mouse.
//
//  note:       Private header
//
//  ---------------------------------------------------------------------------

#if !defined ANT_TW_TABRAIL_INCLUDED
#define ANT_TW_TABRAIL_INCLUDED

#include <stdbool.h>

// What TwTabRail_HitTest finds: a tab's index (>=0), or one of these.
enum { TW_TABRAIL_NONE = -1, TW_TABRAIL_UP = -2, TW_TABRAIL_DOWN = -3 };

// Tabs m_First..m_First+m_Count-1 are shown. An arrow is shown only while
// tabs are hidden on its side: the up arrow on top, the down one at the bottom.
// Each arrow is a square of m_ArrowSide pixels whose top row is m_UpY0/m_DownY0.
// With m_Partial, the tab after the last shown one starts above the down arrow
// and shows there, cut off at row m_DownY0.
typedef struct TwTabRailLayout
{
    int     m_First;
    int     m_Count;
    bool    m_Up, m_Down;
    bool    m_Partial;
    int     m_UpY0, m_DownY0;
    int     m_ArrowSide;
} TwTabRailLayout;

// Lays out _NbTabs tabs, _Lengths[i] pixels long, from tab _First down the rail
// between rows _Y0 and _Y1 (exclusive), _Gap pixels apart. _TabY0[i] receives
// the top row of each tab shown, the cut-off one included; the others' entries
// are left as they were.
void TwTabRail_Layout(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First, int *_TabY0, TwTabRailLayout *_Out);

// _First kept within the tabs and lowered while the tabs from one before it
// still all fit: a rail made longer pulls its tabs back down instead of
// leaving a gap under the last one.
int TwTabRail_ClampFirst(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First);

// The first tab to show so that tab _Index is shown, changing _First as little
// as possible.
int TwTabRail_ScrollToShow(int _Y0, int _Y1, int _ArrowSide, int _Gap, const int *_Lengths, int _NbTabs, int _First, int _Index);

// The tab or arrow on row _Y, or TW_TABRAIL_NONE. _TabY0 and _Lengths as given
// to and filled by TwTabRail_Layout. The cut-off tab counts where it shows.
int TwTabRail_HitTest(const TwTabRailLayout *_Layout, const int *_TabY0, const int *_Lengths, int _Y);

#endif // !defined ANT_TW_TABRAIL_INCLUDED
