#include "../src/TwPrecomp.h"
#include "../src/TwMgr.h"
#include "../src/TwBar.h"
#include "../src/TwPlot.h"
#include "../src/TwColorPicker.h"
#include "../src/TwTabRail.h"
#include "record_graph.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static int checks;
static bool expecting_error;
static int reported_errors;

static void TW_CALL error_callback(const char *message)
{
    if (!expecting_error) {
        fprintf(stderr, "unexpected library error: %s\n", message);
        exit(EXIT_FAILURE);
    }
    ++reported_errors;
}

static void reject_definition(const char *definition)
{
    int previous_errors = reported_errors;
    expecting_error = true;
    CHECK(TwDefine(definition) == 0);
    expecting_error = false;
    CHECK(reported_errors > previous_errors);
    CHECK(TwGetLastError() != NULL);
    ++checks;
}

static void expect_param(TwBar *bar, const char *variable, const char *parameter, int expected)
{
    int actual = -999;
    CHECK(TwGetParam(bar, variable, parameter, TW_PARAM_INT32, 1, &actual) == 1);
    if (actual != expected) {
        fprintf(stderr, "%s/%s: expected %d, got %d\n", variable ? variable : "bar", parameter, expected, actual);
        exit(EXIT_FAILURE);
    }
    ++checks;
}

static void set_int(TwBar *bar, const char *variable, const char *parameter, int value)
{
    CHECK(TwSetParam(bar, variable, parameter, TW_PARAM_INT32, 1, &value));
    expect_param(bar, variable, parameter, value);
}

static void expect_string_param(TwBar *bar, const char *variable, const char *parameter, const char *expected)
{
    char actual[64] = "";
    CHECK(TwGetParam(bar, variable, parameter, TW_PARAM_CSTRING, (unsigned int)sizeof(actual), actual) == 1);
    if (strcmp(actual, expected) != 0) {
        fprintf(stderr, "%s/%s: expected '%s', got '%s'\n", variable ? variable : "bar", parameter, expected, actual);
        exit(EXIT_FAILURE);
    }
    ++checks;
}

static void TW_CALL button_callback(void *data) { ++*(int *)data; }

static void test_parameters(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *bar = TwNewBar("Params");
    CHECK(bar);
    int number = 7, clicks = 0, selected = 1;
    char text[128] = "alpha beta gamma";
    const TwEnumVal options[] = {{0, "Zero"}, {1, "One"}, {2, "Two"}};
    TwType enumeration = TwDefineEnum("Options", options, 3);
    CHECK(enumeration != TW_TYPE_UNDEF);
    CHECK(TwAddVarRW(bar, "number", TW_TYPE_INT32, &number, "min=0 max=10 step=1"));
    CHECK(TwAddVarRW(bar, "text", TW_TYPE_CSSTRING(sizeof(text)), text, "group=Nested lines=3"));
    CHECK(TwAddVarRW(bar, "choice", enumeration, &selected, NULL));
    CHECK(TwAddButton(bar, "action", button_callback, &clicks, NULL));
    CHECK(TwAddSeparator(bar, "separator", NULL));
    expect_param(bar, "number", "full_width", 0);
    expect_param(bar, "number", "align_right", 0);
    expect_param(bar, "number", "align_left", 1);
    // valuealign: enum lists default to centred values, everything else to left.
    expect_string_param(bar, "number", "valuealign", "left");
    expect_string_param(bar, "choice", "valuealign", "center");
    CHECK(TwDefine("Params/number valuealign=right"));
    expect_string_param(bar, "number", "valuealign", "right");
    CHECK(TwDefine("Params/choice valuealign=left"));
    expect_string_param(bar, "choice", "valuealign", "left");
    reject_definition("Params/number valuealign=middle");
    expect_string_param(bar, "number", "valuealign", "right");
    CHECK(TwDefine("Params/number valuealign=left"));
    CHECK(TwDefine("Params/choice valuealign=center"));
    // rotosteps: RotoSlider steps per turn. Automatic is 256, or three times
    // a range shorter than a third of that (0..10 step 1 -> 30); reads back
    // the steps in use, and 0 returns to automatic.
    expect_param(bar, "number", "rotosteps", 30);
    CHECK(TwDefine("Params/number rotosteps=1000"));
    expect_param(bar, "number", "rotosteps", 1000);
    reject_definition("Params/number rotosteps=-1");
    reject_definition("Params/number rotosteps=12x");
    reject_definition("Params/choice rotosteps=100");
    expect_param(bar, "number", "rotosteps", 1000);
    CHECK(TwDefine("Params/number max=1000"));
    CHECK(TwDefine("Params/number rotosteps=0"));
    expect_param(bar, "number", "rotosteps", 256);
    CHECK(TwDefine("Params/number max=10"));
    expect_param(bar, "number", "rotosteps", 30);
    // Bar-wide labelalign/valuealign copy one alignment to every variable;
    // labelalign leaves groups alone, valuealign=default restores the defaults.
    expect_string_param(bar, NULL, "labelalign", "left");
    expect_string_param(bar, NULL, "valuealign", "default");
    CHECK(TwDefine("Params labelalign=right valuealign=right"));
    expect_string_param(bar, NULL, "labelalign", "right");
    expect_param(bar, "number", "align_right", 1);
    expect_param(bar, "Nested", "align_right", 0);
    expect_string_param(bar, "number", "valuealign", "right");
    expect_string_param(bar, "choice", "valuealign", "right");
    CHECK(TwDefine("Params labelalign=left valuealign=default"));
    expect_param(bar, "number", "align_right", 0);
    expect_string_param(bar, "number", "valuealign", "left");
    expect_string_param(bar, "choice", "valuealign", "center");
    reject_definition("Params labelalign=center");
    reject_definition("Params valuealign=middle");
    expect_param(bar, "text", "lines", 3);
    expect_param(bar, "Nested", "opened", 1);
    expect_param(bar, NULL, "visible", 1);
    CHECK(TwDefine("Params/number full_width=true align_right=true"));
    expect_param(bar, "number", "full_width", 1);
    expect_param(bar, "number", "align_left", 0);
    set_int(bar, "number", "align_left", 1);
    expect_param(bar, "number", "align_right", 0);
    set_int(bar, "number", "full_width", 0);
    set_int(bar, "text", "lines", 4);
    set_int(bar, "Nested", "opened", 0);
    set_int(bar, "Nested", "opened", 1);
    set_int(bar, "choice", "full_width", 1);
    set_int(bar, "action", "full_width", 1);
    set_int(bar, "number", "readonly", 1);
    CHECK(TwDefine("Params/number readonly=false"));
    expect_param(bar, "number", "readonly", 0);
    reject_definition("Params/text lines=1");
    expect_param(bar, "text", "lines", 4);
    reject_definition("Params/number lines=3");
    reject_definition("Params/number full_width=invalid");
    expect_param(bar, "number", "full_width", 0);
    // The AntTweakBar backward-compatibility spellings were removed: they must
    // now be reported as unknown attributes and must not change anything.
    set_int(bar, "number", "readonly", 1);
    reject_definition("Params/number readwrite");
    reject_definition("Params/number decimal");
    reject_definition("Params/number hide");
    reject_definition("Params/number show");
    reject_definition("Params/choice val='0 {Zero}'");
    reject_definition("Params/Nested open");
    reject_definition("Params/Nested close");
    reject_definition("Params show");
    reject_definition("Params hide");
    reject_definition("Params iconify");
    expect_param(bar, "number", "readonly", 1);
    expect_param(bar, "Nested", "opened", 1);
    expect_param(bar, NULL, "visible", 1);
    set_int(bar, "number", "readonly", 0);
    CHECK(TwDraw());
    CHECK(TwRemoveVar(bar, "text"));
    CHECK(TwRemoveAllVars(bar));
    CHECK(TwDeleteBar(bar));
    CHECK(TwTerminate());
    CHECK(TestGraph_LiveTextObjects() == 0);
}

static int row_index(CTwBar *bar, const char *name, int subrow)
{
    for (size_t i = 0; i < bar->m_HierTags.count; ++i)
        if (!strcmp(bar->m_HierTags.items[i].m_Var->m_Name, name) && bar->m_HierTags.items[i].m_SubLine == subrow)
            return (int)i;
    fprintf(stderr, "visible row missing: %s, subrow %d\n", name, subrow);
    exit(EXIT_FAILURE);
}

static int row_y(CTwBar *bar, const char *name, int subrow)
{
    return bar->m_PosY + bar->m_VarY0 + row_index(bar, name, subrow) * (bar->m_Font->m_CharHeight + bar->m_LineSep)
           + bar->m_Font->m_CharHeight / 2;
}

static void click(int x, int y)
{
    CHECK(TwMouseMotion(x, y));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
}

static void capture(FILE *output, const char *name)
{
    CHECK(fprintf(output, "\nSCENE %s\n", name) > 0);
    /* Settle layout before recording: rebuild scheduling is not rendered appearance. */
    CHECK(TwDraw());
    TestGraph_RecordTo(output);
    CHECK(TwDraw());
    TestGraph_RecordTo(NULL);
}

static void test_scene(FILE *output, int font_size, int scale)
{
    char definition[256];
    snprintf(definition, sizeof(definition), "GLOBAL fontscaling=%d", scale);
    CHECK(TwDefine(definition));
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(1200, 1000));
    CHECK(TwDefine("TW_HELP visible=false"));
    CTwBar *bar = TwNewBar("Baseline");
    CHECK(bar);
    snprintf(definition, sizeof(definition),
             "Baseline fontsize=%d position='40 40' size='700 880' valueswidth=310 color='70 100 130'", font_size);
    CHECK(TwDefine(definition));
    int number = 3, enabled = 0, selected = 0, clicks = 0;
    float accent_color[3] = {0.25f, 0.50f, 0.75f};
    float orientation[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    char text[256] = "First line wraps with enough words to cross the column boundary.\nSecond line.\nThird line.\nFourth line.\nFifth line.";
    const TwEnumVal options[] = {{0, "Short"}, {1, "WWWW a reasonably wide popup option"}, {2, "Last"}};
    TwType enumeration = TwDefineEnum("SceneOptions", options, 3);
    CHECK(TwAddVarRW(bar, "number", TW_TYPE_INT32, &number, "min=0 max=10 step=1 label='Aligned number with a deliberately long label that exceeds the available label column' align_right=true"));
    CHECK(TwAddVarRW(bar, "enabled", TW_TYPE_BOOL32, &enabled, "label=Enabled"));
    CHECK(TwAddVarRW(bar, "choice", enumeration, &selected, "label=Choice"));
    CHECK(TwAddButton(bar, "action", button_callback, &clicks, "label='Run action' full_width=true"));
    CHECK(TwAddSeparator(bar, "separator", NULL));
    CHECK(TwAddVarRW(bar, "text", TW_TYPE_CSSTRING(sizeof(text)), text, "group=Inner lines=3"));
    CHECK(TwDefine("Baseline/Inner group=Outer"));
    CHECK(TwAddVarRO(bar, "wide", TW_TYPE_CSSTRING(sizeof(text)), text, "full_width=true lines=2"));
    CHECK(TwAddVarRW(bar, "accent", TW_TYPE_COLOR3F, accent_color, "label='Accent color' group=Appearance"));
    CHECK(TwAddVarRW(bar, "orientation", TW_TYPE_QUAT4F, orientation, "label='Orientation' group=Appearance"));
    CHECK(TwDraw());
    CHECK(row_index(bar, "accent", 0) >= 0);
    CHECK(row_index(bar, "orientation", 0) >= 0);
    CHECK(fprintf(output, "\nCASE font=%d scale=%d\n", font_size, scale) > 0);
    capture(output, "unfocused");

    int value_x = bar->m_PosX + bar->m_VarX1 + 12;
    int bool_y = row_y(bar, "enabled", 0);
    int bool_top = bool_y - bar->m_Font->m_CharHeight / 2;
    CHECK(TwMouseMotion(value_x, bool_top - 1));
    CHECK(bar->m_HighlightedLine == row_index(bar, "number", 0));
    CHECK(TwMouseMotion(value_x, bool_top));
    CHECK(bar->m_HighlightedLine == row_index(bar, "enabled", 0));
    CHECK(TwMouseMotion(value_x, bool_top + bar->m_Font->m_CharHeight + bar->m_LineSep));
    CHECK(bar->m_HighlightedLine == row_index(bar, "choice", 0));
    CHECK(TwMouseMotion(value_x, bool_y));
    CHECK(bar->m_HighlightedLine == row_index(bar, "enabled", 0));
    capture(output, "focused");
    click(value_x, bool_y);
    CHECK(enabled == 1);
    CHECK(TwDraw());
    click(bar->m_PosX + bar->m_VarX0 + 16, row_y(bar, "action", 0));
    CHECK(clicks == 1);
    CHECK(TwDraw());

    int text_row = row_index(bar, "text", 0);
    CHECK(row_index(bar, "text", 2) == text_row + 2);
    CHECK(bar->m_HierTags.items[text_row].m_Level == 2);
    CTwVarAtom *atom = (CTwVarAtom *)bar->m_HierTags.items[text_row].m_Var;
    CHECK(atom->m_Val.m_Multiline.m_NbTextLines > 3);
    CHECK(TwMouseMotion(value_x, row_y(bar, "text", 1)));
    CHECK(TwMouseWheel(-1));
    CHECK(atom->m_Val.m_Multiline.m_FirstTextLine > 0);
    capture(output, "multiline-scrolled");

    click(value_x, row_y(bar, "choice", 0));
    CHECK(g_TwMgr->m_PopupBar != NULL);
    capture(output, "enum-popup");
    CTwBar *popup = g_TwMgr->m_PopupBar;
    CHECK(!popup->m_Resizable);
    click(popup->m_PosX + popup->m_VarX0 + 12, row_y(popup, "1", 0));
    CHECK(selected == 1);
    CHECK(g_TwMgr->m_PopupBar == NULL);

    CHECK(TwDraw());
    int roto_x = bar->m_PosX + bar->m_VarX2 - 1;
    CHECK(TwMouseMotion(value_x, row_y(bar, "number", 0)));
    CHECK(TwDraw());
    CHECK(TwMouseMotion(roto_x, row_y(bar, "number", 0)));
    CHECK(bar->m_HighlightRotoBtn);
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(bar->m_Roto.m_Active);
    /* Wall-clock autorepeat is outside these deterministic input sequences. */
    g_TwMgr->m_CanRepeatMousePressed = false;
    CHECK(TwMouseMotion(bar->m_Roto.m_Origin.x + 50, bar->m_Roto.m_Origin.y));
    capture(output, "roto-active");
    /* Turn 60 degrees counter-clockwise, outside the activation radius at every
     * font size: 0..10 gives 30 steps per turn, so the value moves by +4 or +5
     * depending on rounding. The value follows one motion event late, hence
     * the repeated last position. */
    int roto_r = bar->m_Style.geometry.roto_activation_radius_px + 20;
    CPoint roto_o = bar->m_Roto.m_Origin;
    CHECK(TwMouseMotion(roto_o.x + roto_r, roto_o.y));
    CHECK(TwMouseMotion(roto_o.x + roto_r / 2, roto_o.y - roto_r * 866 / 1000));
    CHECK(TwMouseMotion(roto_o.x + roto_r / 2, roto_o.y - roto_r * 866 / 1000));
    CHECK(number == 7 || number == 8);
    capture(output, "roto-turned");
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
    CHECK(!bar->m_Roto.m_Active);
    CHECK(number >= 0 && number <= 10);

    CHECK(TwDraw());
    int title_x = bar->m_PosX + bar->m_Width / 2;
    int title_y = bar->m_PosY + bar->m_Font->m_CharHeight / 2;
    CHECK(TwMouseMotion(title_x, title_y));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(TwMouseMotion(title_x - 60, title_y));
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
    CHECK(bar->m_PosX == -20);
    CHECK(TwMouseMotion(bar->m_PosX + bar->m_Width, title_y) == 0);
    CHECK(TwMouseMotion(bar->m_PosX + bar->m_Width - 1, title_y));
    CHECK(TwMouseMotion(100, bar->m_PosY + bar->m_Height) == 0);
    CHECK(TwDefine("Baseline text=dark"));
    CHECK(TwMouseMotion(1000, 950) == 0);
    capture(output, "negative-x-dark-text");
    CHECK(TwDefine("Baseline size='700 160'"));
    capture(output, "clipped");

    CHECK(TwDefine("Baseline visible=false"));
    CHECK(TwDefine("TW_HELP visible=true iconified=false position='32 32' size='600 600'"));
    /* Bypass only the help refresh throttle, so elapsed wall time cannot select content. */
    g_TwMgr->m_HelpBarUpdateNow = true;
    g_TwMgr->m_HelpBarNotUpToDate = true;
    CHECK(TwDraw());
    CHECK(TwDefine("TW_HELP/RotoSlider opened=true"));
    capture(output, "help");

    CHECK(TwDefine("TW_HELP visible=false"));
    CHECK(TwDefine("Baseline visible=true position='40 40' size='700 880'"));
    CHECK(TwDraw());
    click(value_x, row_y(bar, "text", 1));
    CHECK(bar->m_EditInPlace.m_Active);
    CHECK(TwKeyPressed(TW_KEY_HOME, 0));
    CHECK(bar->m_EditInPlace.m_CaretPos == 0);
    CHECK(TwKeyPressed(TW_KEY_DOWN, 0));
    CHECK(bar->m_EditInPlace.m_CaretPos > 0);
    CHECK(TwKeyPressed(TW_KEY_UP, 0));
    CHECK(bar->m_EditInPlace.m_CaretPos == 0);
    CHECK(TwKeyPressed('X', 0));
    CHECK(bar->m_EditInPlace.m_String[0] == 'X');
    CHECK(TwKeyPressed(TW_KEY_ESCAPE, 0));
    CHECK(!bar->m_EditInPlace.m_Active);
    CHECK(text[0] == 'F');
    CHECK(TwTerminate());
    CHECK(TestGraph_LiveTextObjects() == 0);
    ++checks;
}

/* Drags a bar by its title from the title's centre, by (dx, dy) per step. */
static void drag_title(CTwBar *bar, int dx, int dy, int steps)
{
    int x = bar->m_PosX + bar->m_Width / 2;
    int y = bar->m_PosY + bar->m_Font->m_CharHeight / 2;
    CHECK(TwMouseMotion(x, y));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(bar->m_MouseDragTitle);
    for (int i = 0; i < steps; ++i) {
        x += dx;
        y += dy;
        TwMouseMotion(x, y);
    }
    TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT);
    CHECK(!bar->m_MouseDragTitle);
}

/* GLOBAL snapdistance and the per-bar snap flag (title button U). Runs in its
 * own TwInit/TwTerminate cycle, so it cannot affect the drawing baseline. */
static void test_snap(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("Snap");
    CHECK(handle);
    CTwBar *bar = (CTwBar *)handle;
    CHECK(TwDefine("Snap position='100 100' size='200 150'"));
    CHECK(TwDraw());

    expect_param(NULL, NULL, "snapdistance", 0);
    expect_param(handle, NULL, "snap", 1);
    reject_definition("GLOBAL snapdistance=-1");
    reject_definition("GLOBAL snapdistance=abc");
    reject_definition("Snap snap=maybe");
    expect_param(NULL, NULL, "snapdistance", 0);

    /* snapdistance=0: plain dragging, no snapping. */
    drag_title(bar, -1, 0, 92);
    CHECK(bar->m_PosX == 8);

    set_int(NULL, NULL, "snapdistance", 10);
    CHECK(TwDraw());

    /* Within 10 px of the left edge: snapped flush to it. */
    drag_title(bar, -1, 0, 1);
    CHECK(bar->m_PosX == 0);
    /* Pulling off slowly: held at the edge until the free position passes 10. */
    drag_title(bar, 1, 0, 2);
    CHECK(bar->m_PosX == 0);
    {
        int x = bar->m_PosX + bar->m_Width / 2;
        int y = bar->m_PosY + bar->m_Font->m_CharHeight / 2;
        CHECK(TwMouseMotion(x, y));
        CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
        for (int i = 1; i <= 10; ++i) {
            TwMouseMotion(x + i, y);
            CHECK(bar->m_PosX == 0);
        }
        TwMouseMotion(x + 11, y);
        CHECK(bar->m_PosX == 11);
        TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT);
    }

    /* Right edge and bottom-right corner, approached from inside. */
    CHECK(TwDefine("Snap position='100 100'"));
    CHECK(TwDraw());
    int w = bar->m_Width, h = bar->m_Height; /* the library may adjust the size */
    drag_title(bar, 800 - w - 100 - 5, 0, 1);
    CHECK(bar->m_PosX == 800 - w);
    CHECK(TwDefine("Snap position='100 100'"));
    CHECK(TwDraw());
    drag_title(bar, 800 - w - 100 - 7, 600 - h - 100 - 4, 1);
    CHECK(bar->m_PosX == 800 - w);
    CHECK(bar->m_PosY == 600 - h);

    /* From outside the window (contained=false is the default). */
    CHECK(TwDefine("Snap position='20 100'"));
    CHECK(TwDraw());
    drag_title(bar, -26, 0, 1);
    CHECK(bar->m_PosX == 0);

    /* The S button sits right of F; clicking it toggles the flag, not a drag. */
    CHECK(TwDefine("Snap position='100 100'"));
    CHECK(TwDraw());
    int ux = bar->m_PosX + 2 * bar->m_Font->m_CharHeight + bar->m_Font->m_CharHeight / 2;
    int uy = bar->m_PosY + bar->m_Font->m_CharHeight / 2;
    CHECK(TwMouseMotion(ux, uy));
    CHECK(bar->m_HighlightSnap); /* hovering U highlights it, not the title */
    CHECK(!bar->m_HighlightTitle);
    click(ux, uy);
    CHECK(!bar->m_MouseDragTitle);
    expect_param(handle, NULL, "snap", 0);
    drag_title(bar, -1, 0, 95);
    CHECK(bar->m_PosX == 5);
    click(bar->m_PosX + 2 * bar->m_Font->m_CharHeight + bar->m_Font->m_CharHeight / 2, uy);
    expect_param(handle, NULL, "snap", 1);
    CHECK(TwDefine("Snap snap=false"));
    expect_param(handle, NULL, "snap", 0);

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
    CHECK(TestGraph_LiveTextObjects() == 0);
    ++checks;
}

/* Drags a bar's corner by (dx, dy) per step: right/bottom pick the corner. */
static void drag_corner(CTwBar *bar, int right, int bottom, int dx, int dy, int steps)
{
    int ch = bar->m_Font->m_CharHeight;
    int x = right ? bar->m_PosX + bar->m_Width - ch / 2 : bar->m_PosX + ch / 2;
    int y = bottom ? bar->m_PosY + bar->m_Height - ch / 2 : bar->m_PosY + ch / 2;
    CHECK(TwMouseMotion(x, y));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(bar->m_MouseDragResizeUL || bar->m_MouseDragResizeUR || bar->m_MouseDragResizeLL || bar->m_MouseDragResizeLR);
    for (int i = 0; i < steps; ++i) {
        x += dx;
        y += dy;
        TwMouseMotion(x, y);
    }
    TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT);
    CHECK(!bar->m_MouseDrag);
}

/* Places a bar with TwDefine and redraws, so its geometry is up to date. */
static void place(const char *name, int x, int y, int w, int h)
{
    char def[128];
    snprintf(def, sizeof def, "%s position='%d %d' size='%d %d'", name, x, y, w, h);
    CHECK(TwDefine(def));
    CHECK(TwDraw());
}

/* Bars snap to each other, flush and corner to corner, and corner resizing snaps
 * too. Own TwInit/TwTerminate cycle, like test_snap. */
static void test_snap_bars(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *ha = TwNewBar("A");
    TwBar *hb = TwNewBar("B");
    CHECK(ha && hb);
    CTwBar *a = (CTwBar *)ha, *b = (CTwBar *)hb;
    place("A", 100, 100, 200, 150);
    place("B", 400, 300, 200, 150);
    int w = b->m_Width, h = b->m_Height;
    int ax1 = a->m_PosX + a->m_Width, ay1 = a->m_PosY + a->m_Height;

    /* snapdistance=0: corner resizing follows the mouse exactly. */
    drag_corner(b, 1, 1, 15, 7, 1);
    CHECK(b->m_PosX == 400 && b->m_PosY == 300 && b->m_Width == w + 15 && b->m_Height == h + 7);
    drag_corner(b, 0, 0, -9, -4, 1);
    CHECK(b->m_PosX == 391 && b->m_PosY == 296 && b->m_Width == w + 24 && b->m_Height == h + 11);

    set_int(NULL, NULL, "snapdistance", 10);
    place("B", 400, 300, 200, 150);

    /* Flush right of A; tops 30 px apart, so only the X axis snaps. */
    drag_title(b, ax1 + 6 - 400, a->m_PosY + 30 - 300, 1);
    CHECK(b->m_PosX == ax1 && b->m_PosY == a->m_PosY + 30);
    /* Tops 4 px apart: they line up too, corner to corner. */
    place("B", 400, 300, 200, 150);
    drag_title(b, ax1 + 6 - 400, a->m_PosY + 4 - 300, 1);
    CHECK(b->m_PosX == ax1 && b->m_PosY == a->m_PosY);

    /* Pulled off slowly: held until the free position passes 10 px. */
    {
        int x = b->m_PosX + b->m_Width / 2, y = b->m_PosY + b->m_Font->m_CharHeight / 2;
        CHECK(TwMouseMotion(x, y));
        CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
        for (int i = 1; i <= 10; ++i) {
            TwMouseMotion(x + i, y);
            CHECK(b->m_PosX == ax1);
        }
        TwMouseMotion(x + 11, y);
        CHECK(b->m_PosX == ax1 + 11);
        TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT);
    }

    /* Stacked below A: flush under it, left edges lined up. */
    place("B", 400, 400, 200, 150);
    drag_title(b, a->m_PosX + 7 - 400, ay1 + 5 - 400, 1);
    CHECK(b->m_PosY == ay1 && b->m_PosX == a->m_PosX);

    /* Far below A, next to its right edge: A is not near, nothing snaps. */
    place("B", 400, 420, 200, 100);
    drag_title(b, ax1 + 5 - 400, 0, 1);
    CHECK(b->m_PosX == ax1 + 5 && b->m_PosY == 420);

    /* A minimized or hidden is no target; B with snap=false does not snap;
     * A's own snap flag does not matter. */
    CHECK(TwDefine("A iconified=true"));
    place("B", 400, 130, 200, 150);
    drag_title(b, ax1 + 6 - 400, 0, 1);
    CHECK(b->m_PosX == ax1 + 6);
    CHECK(TwDefine("A iconified=false"));
    CHECK(TwDefine("A visible=false"));
    place("B", 400, 130, 200, 150);
    drag_title(b, ax1 + 6 - 400, 0, 1);
    CHECK(b->m_PosX == ax1 + 6);
    CHECK(TwDefine("A visible=true"));
    CHECK(TwDefine("B snap=false"));
    place("B", 400, 130, 200, 150);
    drag_title(b, ax1 + 6 - 400, 0, 1);
    CHECK(b->m_PosX == ax1 + 6);
    CHECK(TwDefine("B snap=true"));
    CHECK(TwDefine("A snap=false"));
    place("B", 400, 130, 200, 150);
    drag_title(b, ax1 + 6 - 400, 0, 1);
    CHECK(b->m_PosX == ax1);
    CHECK(TwDefine("A snap=true"));

    /* Corner resizing: the right edge to the window's right edge... */
    place("B", 400, 300, 200, 150);
    w = b->m_Width;
    drag_corner(b, 1, 1, 800 - 6 - (400 + w), 0, 1);
    CHECK(b->m_PosX == 400 && b->m_PosX + b->m_Width == 800);
    /* ...held there while pulled back up to 10 px, then let go. */
    {
        int ch = b->m_Font->m_CharHeight;
        int x = b->m_PosX + b->m_Width - ch / 2, y = b->m_PosY + b->m_Height - ch / 2;
        CHECK(TwMouseMotion(x, y));
        CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
        CHECK(b->m_MouseDragResizeLR);
        for (int i = 1; i <= 10; ++i) {
            TwMouseMotion(x - i, y);
            CHECK(b->m_PosX + b->m_Width == 800);
        }
        TwMouseMotion(x - 11, y);
        CHECK(b->m_PosX + b->m_Width == 789);
        TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT);
    }
    /* ...the right edge flush against A's left edge, from the left of A... */
    place("A", 500, 100, 200, 150);
    place("B", 100, 120, 200, 150);
    drag_corner(b, 1, 1, a->m_PosX - 6 - (b->m_PosX + b->m_Width), 0, 1);
    CHECK(b->m_PosX + b->m_Width == a->m_PosX);
    /* ...and the top-left corner to the window's top-left corner. */
    {
        place("B", 7, 5, 200, 150);
        int x1 = b->m_PosX + b->m_Width, y1 = b->m_PosY + b->m_Height;
        CHECK(TwDefine("A visible=false")); /* A would be a target for B's top edge */
        drag_corner(b, 0, 0, -1, -1, 1);
        CHECK(b->m_PosX == 0 && b->m_PosY == 0);
        CHECK(b->m_PosX + b->m_Width == x1 && b->m_PosY + b->m_Height == y1);
        CHECK(TwDefine("A visible=true"));
    }
    /* A snap that would make the bar smaller than its minimum is skipped. */
    {
        int mw = 8 * b->m_Font->m_CharHeight;
        place("B", 800 - mw + 4, 400, mw, 150);
        CHECK(b->m_Width == mw);
        drag_corner(b, 1, 1, 2, 0, 1);
        CHECK(b->m_PosX == 800 - mw + 4 && b->m_Width == mw + 2);
    }

    set_int(NULL, NULL, "snapdistance", 0);
    CHECK(TwDeleteBar(hb));
    CHECK(TwDeleteBar(ha));
    CHECK(TwTerminate());
    CHECK(TestGraph_LiveTextObjects() == 0);
    ++checks;
}

/* The wheel over a bar belongs to the bar even when it scrolls nothing, so an
 * application zooming its scene on unhandled wheel events leaves it alone. */
static void test_wheel(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("Wheel");
    CHECK(handle);
    int number = 1;
    CHECK(TwAddVarRW(handle, "number", TW_TYPE_INT32, &number, NULL));
    CHECK(TwDefine("Wheel position='100 100' size='200 150'"));
    CHECK(TwDraw());

    TwMouseMotion(150, 150);                /* over the bar */
    CHECK(TwMouseWheel(1) == 1);            /* nothing to scroll: still the bar's */
    CHECK(TwMouseWheel(1) == 1);            /* position unchanged (trackpad step) */
    CHECK(TwMouseWheel(40) == 1);           /* crazy jump */
    TwMouseMotion(500, 500);                /* off the bar */
    CHECK(TwMouseWheel(41) == 0);
    CHECK(TwMouseWheel(41) == 0);
    checks += 5;

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
}

static bool near(double a, double b) { return fabs(a - b) <= 1e-9 * (1 + fabs(a) + fabs(b)); }

static void count_segment(void *ctx, double x0, double y0, double x1, double y1)
{
    (void)x0; (void)y0; (void)x1; (void)y1;
    ++*(int *)ctx;
}

/* Graph math (TwPlot.c), without a bar. */
static void test_plot_math(void)
{
    CHECK(near(TwPlot_NiceStep(10, 5), 2));
    CHECK(near(TwPlot_NiceStep(1, 4), 0.5));
    CHECK(near(TwPlot_NiceStep(0.03, 3), 0.01));
    CHECK(near(TwPlot_NiceStep(700, 3), 500));
    CHECK(near(TwPlot_NiceStep(9, 1), 10));
    checks += 5;

    /* Autoscale: exactly the extent of the points, on both axes. */
    float px5[5] = { 10, 10.5f, 11, 11.5f, 12 };
    float py5[5] = { 1, -3, 5, 2, 0 };
    TwPlotXY data = { px5, py5, 5 };
    double range[2];
    TwPlot_AutoRange(&data, TW_PLOT_X, range);
    CHECK(near(range[0], 10) && near(range[1], 12));
    TwPlot_AutoRange(&data, TW_PLOT_Y, range);
    CHECK(near(range[0], -3) && near(range[1], 5));
    float px3[3] = { 0, 1, 2 }, flat[3] = { 2, 2, 2 };
    TwPlotXY flatData = { px3, flat, 3 };
    TwPlot_AutoRange(&flatData, TW_PLOT_Y, range);
    CHECK(near(range[0], 1.5) && near(range[1], 2.5));            /* flat: +-0.5 */
    float px4[4] = { 0, 1, 2, 3 };
    float holes[4] = { NAN, 1, INFINITY, 3 };                     /* lone points (1, 1) and (3, 3) */
    TwPlotXY holeData = { px4, holes, 4 };
    TwPlot_AutoRange(&holeData, TW_PLOT_Y, range);
    CHECK(near(range[0], 1) && near(range[1], 3));
    TwPlot_AutoRange(&holeData, TW_PLOT_X, range);
    CHECK(near(range[0], 1) && near(range[1], 3));
    TwPlotXY empty = { NULL, NULL, 0 };
    TwPlot_AutoRange(&empty, TW_PLOT_Y, range);
    CHECK(near(range[0], 0) && near(range[1], 1));
    checks += 6;
    /* Fitted to the line within a window on the other axis; a window over NaN
       only, or past the data, falls back to all of it. */
    double win[2] = { 1.5, 5 };
    TwPlot_AutoRangeIn(&holeData, TW_PLOT_Y, win, range);
    CHECK(near(range[0], 2.5) && near(range[1], 3.5));
    win[0] = -0.2; win[1] = 0.2;
    TwPlot_AutoRangeIn(&holeData, TW_PLOT_Y, win, range);
    CHECK(near(range[0], 1) && near(range[1], 3));
    win[0] = 1e30; win[1] = 2e30;
    TwPlot_AutoRangeIn(&holeData, TW_PLOT_Y, win, range);
    CHECK(near(range[0], 1) && near(range[1], 3));
    /* x of a ramp (0,0)..(3,3) below y = 1.5: up to the crossing at x = 1.5. */
    float ramp[4] = { 0, 1, 2, 3 };
    TwPlotXY rampData = { px4, ramp, 4 };
    win[0] = -INFINITY; win[1] = 1.5;
    CHECK(TwPlot_CurveExtent(&rampData, TW_PLOT_X, win, range));
    CHECK(near(range[0], 0) && near(range[1], 1.5));
    TwPlot_AutoRangeIn(&rampData, TW_PLOT_X, win, range);
    CHECK(near(range[0], 0) && near(range[1], 1.5));
    /* y of the ramp over x in [0.5, 2.25]: the segments cut there. */
    win[0] = 0.5; win[1] = 2.25;
    TwPlot_AutoRangeIn(&rampData, TW_PLOT_Y, win, range);
    CHECK(near(range[0], 0.5) && near(range[1], 2.25));
    win[0] = 5; win[1] = 6;                                       /* none of it there: all of it */
    TwPlot_AutoRangeIn(&rampData, TW_PLOT_X, win, range);
    CHECK(near(range[0], 0) && near(range[1], 3));
    /* A NaN x breaks the line too: (0,0) alone, then (2,2)-(3,3). */
    float nanx[4] = { 0, NAN, 2, 3 };
    TwPlotXY nanxData = { nanx, ramp, 4 };
    win[0] = 0.5; win[1] = 10;
    CHECK(TwPlot_CurveExtent(&nanxData, TW_PLOT_X, win, range));
    CHECK(near(range[0], 2) && near(range[1], 3));
    checks += 8;

    double r[2] = { -1, 3 };
    CHECK(near(TwPlot_ToPixel(r, 100, 0, 1), 50));                /* y: bottom is P0 */
    CHECK(near(TwPlot_FromPixel(r, 100, 0, 50), 1));
    TwPlot_Zoom(r, 0.5, 1);
    CHECK(near(r[0], 0) && near(r[1], 2));
    checks += 3;

    TwPlotRect clip = { 0, 0, 10, 10 };
    double x0 = -5, y0 = 5, x1 = 15, y1 = 5;
    CHECK(TwPlot_ClipSegment(&x0, &y0, &x1, &y1, &clip));
    CHECK(near(x0, 0) && near(x1, 10) && near(y0, 5));
    x0 = -5; y0 = -5; x1 = -1; y1 = 20;
    CHECK(!TwPlot_ClipSegment(&x0, &y0, &x1, &y1, &clip));
    x0 = 2; y0 = 3; x1 = 4; y1 = 5;
    CHECK(TwPlot_ClipSegment(&x0, &y0, &x1, &y1, &clip) && near(x0, 2) && near(y1, 5));
    checks += 4;

    /* The line: one segment per pair of neighbours, none across a NaN; lone
       points are dots. */
    TwPlotRect area = { 0, 0, 99, 49 };
    double view[2][2] = { { 0, 3 }, { -1, 4 } };
    int count = 0;
    CHECK(TwPlot_EmitCurve(&holeData, view, &area, &area, count_segment, &count) == 2 && count == 2);
    count = 0;
    CHECK(TwPlot_EmitCurve(&rampData, view, &area, &area, count_segment, &count) == 3 && count == 3);
    double zoomed[2][2] = { { 1.2, 1.8 }, { -1, 4 } };            /* only what crosses the view */
    CHECK(TwPlot_EmitCurve(&rampData, zoomed, &area, &area, NULL, NULL) == 1);
    /* Any order: x going backwards, and a closed square. */
    float back[4] = { 3, 2, 1, 0 };
    TwPlotXY backData = { back, ramp, 4 };
    CHECK(TwPlot_EmitCurve(&backData, view, &area, &area, NULL, NULL) == 3);
    CHECK(TwPlot_EmitCurve(&backData, zoomed, &area, &area, NULL, NULL) == 1);
    float sqx[5] = { 0, 1, 1, 0, 0 }, sqy[5] = { 0, 0, 1, 1, 0 };
    TwPlotXY square = { sqx, sqy, 5 };
    double sview[2][2] = { { -1, 2 }, { -1, 2 } };
    CHECK(TwPlot_EmitCurve(&square, sview, &area, &area, NULL, NULL) == 4);
    TwPlot_AutoRange(&square, TW_PLOT_X, range);
    CHECK(near(range[0], 0) && near(range[1], 1));
    /* A segment whose ends both lie outside the view still crosses it. */
    float farx[2] = { -10, 10 }, fary[2] = { 1, 1 };
    TwPlotXY across = { farx, fary, 2 };
    double narrow[2][2] = { { 0, 1 }, { 0, 2 } };
    CHECK(TwPlot_EmitCurve(&across, narrow, &area, &area, NULL, NULL) == 1);
    checks += 7;

    /* Dense points: one in the same pixel as the last drawn adds nothing. */
    static float manyx[10000], manyy[10000];
    for (int i = 0; i < 10000; ++i) {
        manyx[i] = (float)i;
        manyy[i] = (float)sin(i * 0.01) + (i % 7) * 0.01f;
    }
    TwPlotXY manyData = { manyx, manyy, 10000 };
    double all[2][2] = { { 0, 9999 }, { -2, 2 } };
    int segments = TwPlot_EmitCurve(&manyData, all, &area, &area, NULL, NULL);
    CHECK(segments > 100 && segments < 1000);
    checks += 1;

    double npx = 0, npy = 0;
    /* The point nearest the mouse on screen, among those in view; the first of
       two at the same place. The square's (1, 1) is at pixel (66, 16.33). */
    CHECK(TwPlot_NearestPoint(&square, sview, &area, &area, 60, 20, &npx, &npy) == 2);
    CHECK(fabs(npx - 66) < 1e-9 && fabs(npy - 16.0 - 1.0 / 3.0) < 1e-6);   /* and where it is */
    CHECK(TwPlot_NearestPoint(&square, sview, &area, &area, 30, 35, &npx, &npy) == 0);
    CHECK(TwPlot_NearestPoint(&holeData, view, &area, &area, 0, 0, &npx, &npy) == 1);   /* NaN points skipped */
    CHECK(TwPlot_NearestPoint(&holeData, view, &area, &area, 99, 0, &npx, &npy) == 3);
    double away[2][2] = { { 5, 6 }, { 5, 6 } };
    CHECK(TwPlot_NearestPoint(&square, away, &area, &area, 50, 25, &npx, &npy) == -1);
    CHECK(TwPlot_NearestPoint(&empty, sview, &area, &area, 50, 25, &npx, &npy) == -1);
    checks += 7;
}

static int plot_rows(CTwBar *bar, const char *name)
{
    int rows = 0;
    for (size_t i = 0; i < bar->m_HierTags.count; ++i)
        if (!strcmp(bar->m_HierTags.items[i].m_Var->m_Name, name)) ++rows;
    return rows;
}

/* HSV conversions (TwColors.c) and the color picker's logic (TwColorPicker.c), without a bar. */
static bool nearf(float a, float b) { return fabsf(a - b) <= 1e-5f; }

static void test_picker_math(void)
{
    /* Reference colors, then a round trip over a grid of colors. */
    float h, s, v, r, g, b;
    ColorRGBToHSVf(1, 0, 0, &h, &s, &v);
    CHECK(nearf(h, 0) && nearf(s, 1) && nearf(v, 1));
    ColorRGBToHSVf(0, 1, 0, &h, &s, &v);
    CHECK(nearf(h, 1.0f / 3) && nearf(s, 1) && nearf(v, 1));
    ColorRGBToHSVf(0, 0, 0.5f, &h, &s, &v);
    CHECK(nearf(h, 2.0f / 3) && nearf(s, 1) && nearf(v, 0.5f));
    ColorRGBToHSVf(1, 0, 1, &h, &s, &v);
    CHECK(nearf(h, 5.0f / 6));
    ColorRGBToHSVf(0.5f, 0.5f, 0.5f, &h, &s, &v);        /* gray: hue 0, no saturation */
    CHECK(nearf(h, 0) && nearf(s, 0) && nearf(v, 0.5f));
    ColorHSVToRGBf(1.0f / 6, 1, 1, &r, &g, &b);            /* yellow */
    CHECK(nearf(r, 1) && nearf(g, 1) && nearf(b, 0));
    ColorHSVToRGBf(1, 1, 1, &r, &g, &b);                   /* hue 1 is red again */
    CHECK(nearf(r, 1) && nearf(g, 0) && nearf(b, 0));
    bool roundTrip = true;
    for (int i = 0; i <= 10; ++i)
        for (int j = 0; j <= 10; ++j)
            for (int k = 0; k <= 10; ++k) {
                float c[3] = { i / 10.0f, j / 10.0f, k / 10.0f }, back[3];
                ColorRGBToHSVf(c[0], c[1], c[2], &h, &s, &v);
                ColorHSVToRGBf(h, s, v, &back[0], &back[1], &back[2]);
                roundTrip = roundTrip && nearf(back[0], c[0]) && nearf(back[1], c[1]) && nearf(back[2], c[2]);
            }
    CHECK(roundTrip);
    checks += 8;

    /* Layout: eight rows of 20 pixels, 2 of them the gap under the text. */
    TwPlotRect block = { 10, 100, 209, 100 + 8 * 20 - 1 };
    TwPickerLayout L, La;
    TwColorPicker_Layout(&block, 20, 2, false, &L);
    TwColorPicker_Layout(&block, 20, 2, true, &La);
    CHECK(L.m_Header.y0 == 100 && L.m_Header.y1 == 117);
    CHECK(L.m_Hue.x0 == 13 && L.m_Hue.x1 == 206 && L.m_Hue.y0 == 121 && L.m_Hue.y1 == 136);
    CHECK(L.m_SV.y0 == 141 && L.m_SV.y1 == 237 && La.m_SV.y1 == 217);  /* without alpha one row more */
    CHECK(L.m_Alpha.x1 < L.m_Alpha.x0 && La.m_Alpha.y0 == 221 && La.m_Alpha.y1 == 236);
    CHECK(L.m_Hex.y0 == 240 && L.m_Hex.y1 == 257);
    CHECK(TwColorPicker_PartAt(&L, 50, 125) == TW_PICKER_HUE);
    CHECK(TwColorPicker_PartAt(&L, 50, 230) == TW_PICKER_SV);
    CHECK(TwColorPicker_PartAt(&La, 50, 230) == TW_PICKER_ALPHA);
    CHECK(TwColorPicker_PartAt(&L, 50, 245) == TW_PICKER_HEX);
    CHECK(TwColorPicker_PartAt(&L, 50, 105) == TW_PICKER_NONE);
    checks += 10;

    /* Picking: the right edge of the hue strip is red again, the top-right of
       saturation x value the pure hue, its bottom black; clamped outside. */
    TwPickerState st;
    memset(&st, 0, sizeof(st));
    float rgba[4] = { 0, 0, 1, 0.25f };
    TwColorPicker_Sync(&st, rgba, false);
    CHECK(nearf(st.m_HSV[0], 2.0f / 3) && nearf(st.m_Alpha, 1));
    float out[4];
    CHECK(TwColorPicker_PickAt(&st, &L, TW_PICKER_SV, 206, 141, out));
    CHECK(nearf(out[0], 0) && nearf(out[1], 0) && nearf(out[2], 1));
    CHECK(TwColorPicker_PickAt(&st, &L, TW_PICKER_HUE, 13 + 193 / 2, 0, out));  /* half way: cyan-ish */
    CHECK(nearf(st.m_HSV[0], 96.0f / 193) && out[0] < 0.05f);
    CHECK(TwColorPicker_PickAt(&st, &L, TW_PICKER_SV, -500, 9999, out));        /* clamped: black */
    CHECK(nearf(out[0], 0) && nearf(out[1], 0) && nearf(out[2], 0));
    CHECK(!TwColorPicker_PickAt(&st, &L, TW_PICKER_HEX, 50, 245, out));
    checks += 8;

    /* Hue kept on gray and black; a color the client changes itself resyncs. */
    TwColorPicker_Sync(&st, out, false);                     /* black as written: unchanged */
    CHECK(nearf(st.m_HSV[0], 96.0f / 193));
    float gray[4] = { 0.4f, 0.4f, 0.4f, 1 };
    TwColorPicker_Sync(&st, gray, false);
    CHECK(nearf(st.m_HSV[0], 96.0f / 193) && nearf(st.m_HSV[1], 0) && nearf(st.m_HSV[2], 0.4f));
    float green[4] = { 0, 0.5f, 0, 0.5f };
    TwColorPicker_Sync(&st, green, true);
    CHECK(nearf(st.m_HSV[0], 1.0f / 3) && nearf(st.m_HSV[2], 0.5f) && nearf(st.m_Alpha, 0.5f));
    CHECK(TwColorPicker_PickAt(&st, &La, TW_PICKER_ALPHA, 206, 0, out) && nearf(out[3], 1));
    checks += 4;

    /* Hex codes. */
    char hex[16];
    float c1[4] = { 1, 0.5f, 0, 0.5f };
    TwColorPicker_FormatHex(c1, false, hex);
    CHECK(strcmp(hex, "#FF8000") == 0);
    TwColorPicker_FormatHex(c1, true, hex);
    CHECK(strcmp(hex, "#FF800080") == 0);
    float c2[4] = { 0, 0, 0, 0.25f };
    CHECK(TwColorPicker_ParseHex("#ff8000", false, c2) && nearf(c2[0], 1) && nearf(c2[1], 128 / 255.0f) && nearf(c2[2], 0) && nearf(c2[3], 0.25f));
    CHECK(TwColorPicker_ParseHex("  f80 ", true, c2) && nearf(c2[1], 136 / 255.0f) && nearf(c2[3], 0.25f));
    CHECK(TwColorPicker_ParseHex("#00FF0040", true, c2) && nearf(c2[1], 1) && nearf(c2[3], 64 / 255.0f));
    CHECK(TwColorPicker_ParseHex("#0000FF80", false, c2) && nearf(c2[2], 1) && nearf(c2[3], 64 / 255.0f));  /* alpha ignored */
    float keep[4] = { 0.1f, 0.2f, 0.3f, 0.4f };
    CHECK(!TwColorPicker_ParseHex("#12345", false, keep) && !TwColorPicker_ParseHex("red", false, keep)
          && !TwColorPicker_ParseHex("#12345G", false, keep) && !TwColorPicker_ParseHex("", false, keep));
    CHECK(nearf(keep[0], 0.1f) && nearf(keep[3], 0.4f));
    checks += 8;
}
/* The tab rail's logic (TwTabRail.c), without a bar: rows 100..299, arrows 20 px, gaps 2 px. */
static void test_tabrail_math(void)
{
    const int len[5] = { 50, 60, 40, 70, 30 };   /* 258 px with the gaps: they do not all fit */
    int y0[5] = { 0 };
    TwTabRailLayout L;

    /* From the first tab: three fit above the down arrow, no up arrow. The
       fourth shows above the arrow, cut off. */
    TwTabRail_Layout(100, 300, 20, 2, len, 5, 0, y0, &L);
    CHECK(L.m_First == 0 && L.m_Count == 3 && !L.m_Up && L.m_Down && L.m_DownY0 == 280);
    CHECK(y0[0] == 100 && y0[1] == 152 && y0[2] == 214);
    CHECK(L.m_Partial && y0[3] == 256);
    CHECK(TwTabRail_HitTest(&L, y0, len, 120) == 0);
    CHECK(TwTabRail_HitTest(&L, y0, len, 150) == TW_TABRAIL_NONE);   /* the gap */
    CHECK(TwTabRail_HitTest(&L, y0, len, 251) == 2);
    CHECK(TwTabRail_HitTest(&L, y0, len, 255) == TW_TABRAIL_NONE);
    CHECK(TwTabRail_HitTest(&L, y0, len, 260) == 3);
    CHECK(TwTabRail_HitTest(&L, y0, len, 279) == 3);
    CHECK(TwTabRail_HitTest(&L, y0, len, 285) == TW_TABRAIL_DOWN);

    /* No row left above the arrow for the fourth tab: none is cut off. */
    TwTabRail_Layout(100, 276, 20, 2, len, 5, 0, y0, &L);
    CHECK(L.m_Count == 3 && L.m_Down && L.m_DownY0 == 256 && !L.m_Partial);

    /* Scrolled to the third tab: the up arrow, and the rest fit without the down one. */
    TwTabRail_Layout(100, 300, 20, 2, len, 5, 2, y0, &L);
    CHECK(L.m_First == 2 && L.m_Count == 3 && L.m_Up && !L.m_Down && !L.m_Partial && L.m_UpY0 == 100);
    CHECK(y0[2] == 122 && y0[3] == 164 && y0[4] == 236);
    CHECK(TwTabRail_HitTest(&L, y0, len, 110) == TW_TABRAIL_UP);
    CHECK(TwTabRail_HitTest(&L, y0, len, 290) == TW_TABRAIL_NONE);

    /* Out of range: the last tab first. */
    TwTabRail_Layout(100, 300, 20, 2, len, 5, 9, y0, &L);
    CHECK(L.m_First == 4 && L.m_Count == 1 && L.m_Up && !L.m_Down);

    /* A longer rail pulls the tabs back down; this one only as far as they still fill it. */
    CHECK(TwTabRail_ClampFirst(100, 300, 20, 2, len, 5, 4) == 2);
    CHECK(TwTabRail_ClampFirst(100, 400, 20, 2, len, 5, 4) == 0);
    TwTabRail_Layout(100, 400, 20, 2, len, 5, 0, y0, &L);
    CHECK(L.m_Count == 5 && !L.m_Up && !L.m_Down);

    /* Showing a tab moves the rail as little as possible. */
    CHECK(TwTabRail_ScrollToShow(100, 300, 20, 2, len, 5, 0, 4) == 2);
    CHECK(TwTabRail_ScrollToShow(100, 300, 20, 2, len, 5, 3, 1) == 1);
    CHECK(TwTabRail_ScrollToShow(100, 300, 20, 2, len, 5, 0, 2) == 0);

    /* No tabs. */
    TwTabRail_Layout(100, 300, 20, 2, len, 0, 0, y0, &L);
    CHECK(L.m_Count == 0 && !L.m_Up && !L.m_Down);
    CHECK(TwTabRail_ClampFirst(100, 300, 20, 2, len, 0, 3) == 0);
    checks += 29;
}

/* The parts of picker _Name as CTwBar_PickerPlaceAt lays them out. */
static void picker_layout(CTwBar *bar, const char *name, bool hasAlpha, TwPickerLayout *out)
{
    int first = row_index(bar, name, 0);
    int rowh = bar->m_Font->m_CharHeight + bar->m_LineSep;
    TwPlotRect block;
    block.x0 = bar->m_PosX + bar->m_VarX0 + bar->m_HierTags.items[first].m_Level * bar->m_Style.geometry.group_indent_step_px;
    block.x1 = bar->m_PosX + bar->m_VarX2;
    block.y0 = bar->m_PosY + bar->m_VarY0 + first * rowh;
    block.y1 = block.y0 + TW_PICKER_LINES * rowh - bar->m_LineSep - 1;
    TwColorPicker_Layout(&block, rowh, bar->m_LineSep, hasAlpha, out);
}

static void type_text(const char *text)
{
    for (; *text; ++text)
        CHECK(TwKeyPressed((unsigned char)*text, 0));
}

static bool rgb_is(const float c[4], float r, float g, float b)
{
    return fabsf(c[0] - r) < 0.03f && fabsf(c[1] - g) < 0.03f && fabsf(c[2] - b) < 0.03f;
}

static float g_PickerCB[4] = { 0, 0, 0, 1 };
static int g_PickerSets = 0;
static void TW_CALL picker_set(const void *value, void *clientData)
{
    (void)clientData;
    memcpy(g_PickerCB, value, sizeof(g_PickerCB));
    ++g_PickerSets;
}
static void TW_CALL picker_get(void *value, void *clientData)
{
    (void)clientData;
    memcpy(value, g_PickerCB, sizeof(g_PickerCB));
}

/* The color picker in a bar: rows, parameters, and the mouse on its parts. */
static void test_colorpicker(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("Picker");
    CHECK(handle);
    CTwBar *bar = (CTwBar *)handle;
    float tint[4] = { 1, 0, 0, 0.5f };
    float ro[4] = { 0, 0, 1, 1 };
    int filler = 0;
    CHECK(TwAddVarRW(handle, "tint", TW_TYPE_COLORPICKER, tint, NULL));
    CHECK(TwAddVarRO(handle, "ro", TW_TYPE_COLORPICKER, ro, NULL));
    CHECK(TwAddVarCB(handle, "cb", TW_TYPE_COLORPICKER, picker_set, picker_get, NULL, NULL));
    CHECK(TwAddVarRW(handle, "after", TW_TYPE_INT32, &filler, NULL));
    CHECK(TwDefine("Picker position='20 20' size='300 620'"));
    CHECK(TwDraw());

    /* Eight rows each; "coloralpha" off by default; no "lines". */
    int first = row_index(bar, "tint", 0);
    CHECK(row_index(bar, "tint", 7) == first + 7 && row_index(bar, "ro", 0) == first + 8);
    double alpha = -1;
    CHECK(TwGetParam(handle, "tint", "coloralpha", TW_PARAM_DOUBLE, 1, &alpha) == 1 && alpha == 0);
    reject_definition("Picker/tint lines=8");
    reject_definition("Picker/after coloralpha=true");
    reject_definition("Picker/tint coloralpha=maybe");
    checks += 4;

    /* No row of the picker highlights. */
    TwPickerLayout L;
    picker_layout(bar, "tint", false, &L);
    int svx = (L.m_SV.x0 + L.m_SV.x1) / 2, svy = (L.m_SV.y0 + L.m_SV.y1) / 2;
    CHECK(TwMouseMotion(svx, svy));
    CHECK(bar->m_HighlightedLine == -1);
    CHECK(TwMouseMotion(svx, L.m_Hex.y0 + 2));
    CHECK(bar->m_HighlightedLine == -1);
    checks += 2;

    /* Top-left of saturation x value is white, top-right the pure hue; alpha
       (no "coloralpha") untouched. */
    click(L.m_SV.x0, L.m_SV.y0);
    CHECK(rgb_is(tint, 1, 1, 1) && tint[3] == 0.5f);
    click(L.m_SV.x1, L.m_SV.y0);
    CHECK(rgb_is(tint, 1, 0, 0));
    checks += 2;

    /* The hue of white is kept: pick green on the strip while the color is
       white, then saturate it. */
    click(L.m_SV.x0, L.m_SV.y0);
    click(L.m_Hue.x0 + (L.m_Hue.x1 - L.m_Hue.x0) / 3, (L.m_Hue.y0 + L.m_Hue.y1) / 2);
    CHECK(rgb_is(tint, 1, 1, 1));
    click(L.m_SV.x1, L.m_SV.y0);
    CHECK(rgb_is(tint, 0, 1, 0));
    checks += 2;

    /* Dragging follows the mouse past the part's edges, clamped: black, then
       the hue is still there. */
    CHECK(TwMouseMotion(svx, svy));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(bar->m_MouseDrag && bar->m_PickerDragVar != NULL);
    CHECK(TwMouseMotion(svx - 1000, svy + 1000));
    CHECK(rgb_is(tint, 0, 0, 0));
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
    CHECK(!bar->m_MouseDrag && bar->m_PickerDragVar == NULL);
    click(L.m_SV.x1, L.m_SV.y0);
    CHECK(rgb_is(tint, 0, 1, 0));
    checks += 4;

    /* The client's own change is taken at the next draw. */
    tint[0] = 0; tint[1] = 0; tint[2] = 0.5f;
    CHECK(TwDraw());
    click(L.m_SV.x1, L.m_SV.y0);
    CHECK(rgb_is(tint, 0, 0, 1));
    checks += 1;

    /* With "coloralpha", the alpha strip sets the 4th float. */
    CHECK(TwDefine("Picker/tint coloralpha=true"));
    CHECK(TwGetParam(handle, "tint", "coloralpha", TW_PARAM_DOUBLE, 1, &alpha) == 1 && alpha == 1);
    CHECK(TwDraw());
    TwPickerLayout La;
    picker_layout(bar, "tint", true, &La);
    click(La.m_Alpha.x1, (La.m_Alpha.y0 + La.m_Alpha.y1) / 2);
    CHECK(tint[3] == 1);
    click(La.m_Alpha.x0, (La.m_Alpha.y0 + La.m_Alpha.y1) / 2);
    CHECK(tint[3] == 0 && rgb_is(tint, 0, 0, 1));
    checks += 3;

    /* Read-only: clicks change nothing. */
    TwPickerLayout Lro;
    picker_layout(bar, "ro", false, &Lro);
    click(Lro.m_SV.x0, Lro.m_SV.y0);
    click((Lro.m_Hue.x0 + Lro.m_Hue.x1) / 2, (Lro.m_Hue.y0 + Lro.m_Hue.y1) / 2);
    CHECK(ro[0] == 0 && ro[1] == 0 && ro[2] == 1);
    checks += 1;

    /* The hex field: a click starts editing with the code selected, typing
       replaces it, Enter sets the color; a bad code or Esc changes nothing. */
    int hexx = bar->m_PosX + bar->m_VarX1 + 4, hexy = La.m_Hex.y0 + 2;
    click(hexx, hexy);
    CHECK(bar->m_EditInPlace.m_Active && bar->m_EditInPlace.m_Var == (CTwVarAtom *)bar->m_HierTags.items[first].m_Var);
    CHECK(strcmp(bar->m_EditInPlace.m_String, "#0000FF00") == 0);
    type_text("#00ff0080");
    CHECK(TwKeyPressed(TW_KEY_RETURN, 0));
    CHECK(!bar->m_EditInPlace.m_Active);
    CHECK(rgb_is(tint, 0, 1, 0) && fabsf(tint[3] - 128 / 255.0f) < 1e-6f);
    click(hexx, hexy);
    type_text("f00");                                            /* short form keeps alpha */
    CHECK(TwKeyPressed(TW_KEY_RETURN, 0));
    CHECK(rgb_is(tint, 1, 0, 0) && fabsf(tint[3] - 128 / 255.0f) < 1e-6f);
    click(hexx, hexy);
    type_text("nonsense");
    CHECK(TwKeyPressed(TW_KEY_RETURN, 0));
    CHECK(rgb_is(tint, 1, 0, 0));
    click(hexx, hexy);
    type_text("#0000ff");
    CHECK(TwKeyPressed(TW_KEY_ESCAPE, 0));
    CHECK(!bar->m_EditInPlace.m_Active && rgb_is(tint, 1, 0, 0));
    /* Read-only: the field opens to select and copy, typing changes nothing. */
    click(hexx, Lro.m_Hex.y0 + 2);
    CHECK(bar->m_EditInPlace.m_Active);
    type_text("#ffffff");
    CHECK(TwKeyPressed(TW_KEY_RETURN, 0));
    CHECK(ro[0] == 0 && ro[1] == 0 && ro[2] == 1);
    /* A click on the picker's knobs ends an edit, committing it. */
    click(hexx, hexy);
    type_text("#00ffff");
    click(La.m_SV.x1, La.m_SV.y0);
    CHECK(!bar->m_EditInPlace.m_Active && rgb_is(tint, 0, 1, 1));
    checks += 11;

    /* Callbacks get the four floats. */
    TwPickerLayout Lcb;
    picker_layout(bar, "cb", false, &Lcb);
    click(Lcb.m_SV.x0, Lcb.m_SV.y0);
    CHECK(g_PickerSets == 1 && rgb_is(g_PickerCB, 1, 1, 1) && g_PickerCB[3] == 1);
    checks += 1;

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
}

/* The XY plot variable: its block of rows and its parameters. */
/* The range a plot named "sig" shows on one axis now. */
static void get_range(TwBar *bar, const char *axis, double out[2])
{
    CHECK(TwGetParam(bar, "sig", axis, TW_PARAM_DOUBLE, 2, out) == 2);
}

/* Whether a variable has a row on the bar's page. */
static bool row_shown(CTwBar *bar, const char *name)
{
    for (size_t i = 0; i < bar->m_HierTags.count; ++i)
        if (bar->m_HierTags.items[i].m_Var != NULL && !strcmp(bar->m_HierTags.items[i].m_Var->m_Name, name))
            return true;
    return false;
}

/* The rows of the page shown are exactly those named in the space-separated
 * list; each of "names" must be one of the bar's variables. */
static void expect_page(CTwBar *bar, const char *all, const char *names)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%s", all);
    for (char *name = strtok(buffer, " "); name != NULL; name = strtok(NULL, " ")) {
        char key[32];
        snprintf(key, sizeof(key), " %s ", name);
        char list[128];
        snprintf(list, sizeof(list), " %s ", names);
        bool expected = strstr(list, key) != NULL;
        if (row_shown(bar, name) != expected) {
            fprintf(stderr, "page '%s': row %s %s\n", names, name, expected ? "missing" : "unexpected");
            exit(EXIT_FAILURE);
        }
    }
    ++checks;
}

/* Centre of a tab or arrow of the rail: index >= 0, TW_TABRAIL_UP or _DOWN. */
static void rail_point(CTwBar *bar, int index, int *x, int *y)
{
    int side = bar->m_Style.geometry.tab_rail_width_px;
    *x = bar->m_PosX + side / 2;
    if (index == TW_TABRAIL_UP)
        *y = bar->m_PosY + bar->m_TabRail.m_UpY0 + side / 2;
    else if (index == TW_TABRAIL_DOWN)
        *y = bar->m_PosY + bar->m_TabRail.m_DownY0 + side / 2;
    else
        *y = bar->m_PosY + bar->m_TabY0.items[index] + bar->m_TabLengths.items[index] / 2;
}

/* Counts the lines of one recorded frame that start with "prefix". */
static int count_recorded(const char *prefix)
{
    FILE *frame = tmpfile();
    CHECK(frame);
    TestGraph_RecordTo(frame);
    CHECK(TwDraw());
    TestGraph_RecordTo(NULL);
    rewind(frame);
    char line[512];
    int count = 0;
    while (fgets(line, sizeof(line), frame))
        if (!strncmp(line, prefix, strlen(prefix)))
            ++count;
    CHECK(fclose(frame) == 0);
    return count;
}

static void test_tabs(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("Tabs");
    CHECK(handle);
    CTwBar *bar = (CTwBar *)handle;
    const char *all = "G1 a b G2 c d loose";
    int a = 0, b = 0, c = 0, d = 0, loose = 0, e = 0;
    /* G1 is on tab One and b, inside it, on its own tab Two; G2 is on Two too.
       "tab" and "group" may come in either order. */
    CHECK(TwAddVarRW(handle, "a", TW_TYPE_INT32, &a, " group=G1 "));
    CHECK(TwAddVarRW(handle, "b", TW_TYPE_INT32, &b, " tab=Two group=G1 key=b "));
    CHECK(TwAddVarRW(handle, "c", TW_TYPE_INT32, &c, " group=G2 "));
    CHECK(TwAddVarRW(handle, "d", TW_TYPE_INT32, &d, " tab=Three "));
    CHECK(TwAddVarRW(handle, "loose", TW_TYPE_INT32, &loose, " key=l "));
    CHECK(TwDefine("Tabs/G1 tab=One"));
    CHECK(TwDefine("Tabs/G2 tab=Two"));
    CHECK(TwDefine("Tabs position='100 50' size='300 400'"));
    CHECK(TwDraw());

    /* Without "tabbed" the tabs change nothing. */
    expect_param(handle, NULL, "tabbed", 0);
    expect_page(bar, all, all);
    int plain_x0 = bar->m_VarX0;
    CHECK(bar->m_TabNames.count == 0 && count_recorded("rotated-text") == 0);
    checks += 1;

    /* "tab" reads back a variable's own value, not the inherited one. */
    expect_string_param(handle, "b", "tab", "Two");
    expect_string_param(handle, "a", "tab", "");
    expect_string_param(handle, "G1", "tab", "One");

    /* Tabbed: tabs in the order they first show, the first one shown, the
       rows shifted right by the rail, a turned label per tab. */
    set_int(handle, NULL, "tabbed", 1);
    CHECK(TwDraw());
    CHECK(bar->m_TabNames.count == 3 && !strcmp(bar->m_TabNames.items[0], "One")
          && !strcmp(bar->m_TabNames.items[1], "Two") && !strcmp(bar->m_TabNames.items[2], "Three"));
    expect_string_param(handle, NULL, "activetab", "One");
    expect_page(bar, all, "G1 a");
    CHECK(bar->m_VarX0 == plain_x0 + bar->m_Style.geometry.tab_rail_width_px);
    CHECK(count_recorded("rotated-text") == 3);
    checks += 3;

    /* A group shows on every tab something of it is on. */
    CHECK(TwDefine("Tabs activetab=Two"));
    CHECK(TwDraw());
    expect_string_param(handle, NULL, "activetab", "Two");
    expect_page(bar, all, "G1 b G2 c");

    /* A tab not there yet is kept, the first one shown meanwhile, and shown
       once a variable is on it; when the last one leaves, the first is back. */
    CHECK(TwDefine("Tabs activetab=Later"));
    CHECK(TwDraw());
    expect_string_param(handle, NULL, "activetab", "One");
    CHECK(TwAddVarRW(handle, "e", TW_TYPE_INT32, &e, " tab=Later "));
    expect_string_param(handle, NULL, "activetab", "Later");
    CHECK(TwDraw());
    expect_page(bar, "a b c d loose e", "e");
    CHECK(TwDefine("Tabs/e tab=''"));
    expect_string_param(handle, "e", "tab", "");
    expect_string_param(handle, NULL, "activetab", "One");
    CHECK(TwDraw());
    expect_page(bar, all, "G1 a");
    CHECK(TwRemoveVar(handle, "e"));

    /* The mouse: hovering a tab highlights it and no row; a click shows it. */
    CHECK(TwDraw());
    int x, y;
    rail_point(bar, 2, &x, &y);
    CHECK(TwMouseMotion(x, y));
    CHECK(bar->m_HighlightTab == 2 && bar->m_HighlightedLine == -1);
    rail_point(bar, 1, &x, &y);
    click(x, y);
    CHECK(TwDraw());
    expect_string_param(handle, NULL, "activetab", "Two");
    expect_page(bar, all, "G1 b G2 c");
    checks += 1;

    /* A shortcut of a variable on another page shows that page; one of a
       variable on no tab still works, and the page stays. */
    CHECK(TwDefine("Tabs activetab=One"));
    CHECK(TwDraw());
    CHECK(TwKeyPressed('b', 0) && b == 1);
    CHECK(TwDraw());
    expect_string_param(handle, NULL, "activetab", "Two");
    CHECK(TwKeyPressed('l', 0) && loose == 1);
    CHECK(TwDraw());
    expect_string_param(handle, NULL, "activetab", "Two");
    checks += 2;

    /* Too short for its tabs, the rail gets a down arrow; it and the wheel
       scroll the tabs, and a tab shown is scrolled into view. */
    for (int i = 0; i < 6; ++i) {
        char name[16], def[64];
        snprintf(name, sizeof(name), "more%d", i);
        snprintf(def, sizeof(def), " tab='More tab %d' ", i);
        CHECK(TwAddVarRW(handle, name, TW_TYPE_INT32, &e, def));
    }
    CHECK(TwDefine("Tabs activetab=One size='300 240'"));
    CHECK(TwDraw());
    CHECK(bar->m_TabNames.count == 9 && bar->m_FirstTab == 0);
    CHECK(bar->m_TabRail.m_Down && !bar->m_TabRail.m_Up && bar->m_TabRail.m_Count < 9);
    rail_point(bar, TW_TABRAIL_DOWN, &x, &y);
    click(x, y);
    CHECK(TwDraw());
    CHECK(bar->m_FirstTab == 1 && bar->m_TabRail.m_Up);
    expect_string_param(handle, NULL, "activetab", "One");    /* scrolling shows no other page */
    rail_point(bar, TW_TABRAIL_UP, &x, &y);
    CHECK(TwMouseMotion(x, y));
    CHECK(bar->m_HighlightTab == TW_TABRAIL_UP);
    CHECK(TwMouseWheel(-1) && TwMouseWheel(-2));
    CHECK(TwDraw());
    CHECK(bar->m_FirstTab == 3);
    CHECK(TwMouseWheel(-1));                               /* up again */
    CHECK(TwDraw());
    CHECK(bar->m_FirstTab == 2);
    CHECK(TwDefine("Tabs activetab='More tab 5'"));
    CHECK(TwDraw());
    CHECK(bar->m_ShownTab == 8 && bar->m_FirstTab + bar->m_TabRail.m_Count == 9 && !bar->m_TabRail.m_Down);
    /* Room for all (names are cut short only on a short rail): back to the top. */
    CHECK(TwWindowSize(800, 3000));
    CHECK(TwDefine("Tabs size='300 2900'"));
    CHECK(TwDraw());
    CHECK(bar->m_FirstTab == 0 && !bar->m_TabRail.m_Up && !bar->m_TabRail.m_Down && bar->m_TabRail.m_Count == 9);
    checks += 9;

    /* Off again: every row back, nothing shifted. */
    set_int(handle, NULL, "tabbed", 0);
    CHECK(TwDraw());
    expect_page(bar, all, all);
    CHECK(bar->m_VarX0 == plain_x0 && count_recorded("rotated-text") == 0);
    checks += 1;

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
    CHECK(TestGraph_LiveTextObjects() == 0);
}

static void test_plotxy(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("Plot");
    CHECK(handle);
    CTwBar *bar = (CTwBar *)handle;
    float xs[3] = { 0, 1, 2 };
    float values[3] = { 0, 1, 0 };
    TwPlotXY data = { xs, values, 3 };
    int after = 0;
    CHECK(TwAddVarRO(handle, "sig", TW_TYPE_PLOTXY, &data, NULL));
    CHECK(TwAddVarRW(handle, "after", TW_TYPE_INT32, &after, NULL));
    CHECK(TwDefine("Plot position='20 20' size='300 400'"));
    CHECK(TwDraw());
    CHECK(plot_rows(bar, "sig") == 8);                            /* minimum, the default */
    expect_param(handle, "sig", "lines", 8);
    CHECK(row_index(bar, "after", 0) == 8);
    set_int(handle, "sig", "lines", 10);
    CHECK(TwDraw());
    CHECK(plot_rows(bar, "sig") == 10);
    CHECK(row_index(bar, "after", 0) == 10);
    checks += 4;
    reject_definition("Plot/sig lines=7");
    reject_definition("Plot/sig xrange='2 1'");
    reject_definition("Plot/sig plotcolor='300 0 0'");
    reject_definition("Plot/after xrange='0 1'");

    /* Autoscale, then limited by a range, then free again. */
    double range[2] = { 0, 0 };
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 0) && near(range[1], 1));
    CHECK(TwDefine("Plot/sig yrange='-2 2'"));                     /* data inside: still fitted */
    CHECK(TwDraw());
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 0) && near(range[1], 1));
    values[1] = 3;                                                /* past the limit: cut there */
    CHECK(TwDraw());
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 0) && near(range[1], 2));
    CHECK(TwDefine("Plot/sig yrange='5 6'"));                      /* all outside: the limits */
    CHECK(TwDraw());
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 5) && near(range[1], 6));
    CHECK(TwDefine("Plot/sig yrange=auto"));
    CHECK(TwDraw());
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 0) && near(range[1], 3));
    /* y fits the line within the x range shown: over x in [1.5, 2] the segment
       from (1, 3) to (2, 0) runs from y = 1.5 down to 0. */
    CHECK(TwDefine("Plot/sig xrange='1.5 2'"));
    CHECK(TwDraw());
    get_range(handle, "yrange", range);
    CHECK(near(range[0], 0) && near(range[1], 1.5));
    CHECK(TwDefine("Plot/sig xrange=auto"));
    checks += 6;

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
}

/* Hover, panning, zooming, the A and lock buttons on an XY plot. */
static void test_plotxy_mouse(void)
{
    CHECK(TwInit(TW_OPENGL_CORE, NULL));
    CHECK(TwWindowSize(800, 600));
    TwBar *handle = TwNewBar("PlotMouse");
    CHECK(handle);
    CTwBar *bar = (CTwBar *)handle;
    float xs[4] = { 0, 1, 2, 3 };
    float values[4] = { 0, 1, 2, 3 };
    TwPlotXY data = { xs, values, 4 };
    int filler[20] = { 0 };
    CHECK(TwAddVarRO(handle, "sig", TW_TYPE_PLOTXY, &data, "lines=10"));
    for (int i = 0; i < 20; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "n%d", i);
        CHECK(TwAddVarRW(handle, name, TW_TYPE_INT32, &filler[i], NULL));
    }
    CHECK(TwDefine("PlotMouse position='20 20' size='300 560'"));
    CHECK(TwDraw());

    /* The graph inside its frame, as CTwBar_PlotPlaceAt lays it out: below the
       header row, above the row of x locks, right of the column of y locks. */
    int first = row_index(bar, "sig", 0);
    int rowh = bar->m_Font->m_CharHeight + bar->m_LineSep;
    int level = bar->m_HierTags.items[first].m_Level;
    int ch = bar->m_Font->m_CharHeight;
    int wm = TitleBtnSide(ch);
    int ax0 = bar->m_PosX + bar->m_VarX0 + level * bar->m_Style.geometry.group_indent_step_px + wm + 5 + 1;
    int ax1 = bar->m_PosX + bar->m_VarX2 - 1;
    int by0 = bar->m_PosY + bar->m_VarY0 + first * rowh;
    int ay0 = by0 + rowh + 1;
    int ay1 = by0 + 9 * rowh - bar->m_LineSep - 2;
    int mx = (ax0 + ax1) / 2, my = (ay0 + ay1) / 2;
    double x[2], y[2];
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], 0) && near(x[1], 3) && near(y[0], 0) && near(y[1], 3));

    /* No part of the graph's rows is a plain row: not the margin left of the
       frame, not the gap under its last row. */
    CHECK(TwMouseMotion(bar->m_PosX + 4, my));
    CHECK(bar->m_HighlightedLine == -1);
    CHECK(TwMouseMotion(mx, by0 + 10 * rowh - 1));
    CHECK(bar->m_HighlightedLine == -1);
    CHECK(TwMouseMotion(mx, by0 + 10 * rowh + rowh / 2));     /* the next row is one */
    CHECK(bar->m_HighlightedLine == first + 10);
    checks += 3;

    /* Drag 30 px right and 10 px down: the data follows the mouse. */
    CHECK(TwMouseMotion(mx, my));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));
    CHECK(TwMouseMotion(mx + 15, my + 5));
    CHECK(TwMouseMotion(mx + 30, my + 10));
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
    CHECK(!bar->m_MouseDrag && bar->m_PlotDragVar == NULL);
    double sx = 30.0 * 3 / (ax1 - ax0), sy = 10.0 * 3 / (ay1 - ay0);
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], -sx) && near(x[1], 3 - sx));
    CHECK(near(y[0], sy) && near(y[1], 3 + sy));
    /* Off autoscale: new data no longer moves the view. */
    values[3] = 30;
    CHECK(TwDraw());
    get_range(handle, "yrange", y);
    CHECK(near(y[1], 3 + sy));
    checks += 4;

    /* Each axis has its own A button, half way between its lock buttons. */
    int fx0 = ax0 - 1, fx1 = ax1 + 1, fy0 = ay0 - 1, fy1 = ay1 + 1;   /* the frame */
    int xbtn_y = fy1 + 3 + wm / 2, ybtn_x = fx0 - 3 - wm - 1 + wm / 2;
    int xauto_x = (fx0 + fx1 - wm - 1) / 2 + wm / 2, yauto_y = (fy0 + fy1 - wm - 1) / 2 + wm / 2;
    click(xauto_x, xbtn_y);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    /* y is still panned, so x fits the line within the y range shown: from where
       the line y = x enters at the bottom, y = sy, to where the segment from
       (2, 2) to (3, 30) leaves at the top. */
    CHECK(sy > 0 && sy < 1);
    double ex = 2 + (y[1] - 2) / 28;
    CHECK(near(x[0], sy) && near(x[1], ex) && near(y[1], 3 + sy));
    click(ybtn_x, yauto_y);                                       /* both follow the data again */
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], 0) && near(x[1], 3) && near(y[0], 0) && near(y[1], 30));
    checks += 3;

    /* Wheel: both axes inside, only x over the x numbers, only y over the y numbers. */
    int wheel = 0;
    CHECK(TwMouseMotion(mx, my));
    CHECK(TwMouseWheel(++wheel));
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[1] - x[0], 3 * 0.8) && near(y[1] - y[0], 30 * 0.8));
    double yspan = y[1] - y[0];
    CHECK(TwMouseMotion(mx, ay1 - 2));
    CHECK(TwMouseWheel(++wheel));
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[1] - x[0], 3 * 0.8 * 0.8) && near(y[1] - y[0], yspan));
    double xspan = x[1] - x[0];
    CHECK(TwMouseMotion(ax0 + 3, my));
    CHECK(TwMouseWheel(++wheel));
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[1] - x[0], xspan) && near(y[1] - y[0], yspan * 0.8));
    /* Over the header the wheel neither zooms nor scrolls the bar. */
    CHECK(TwMouseMotion(mx, by0 + ch / 2));
    CHECK(TwMouseWheel(++wheel) == 1);
    CHECK(bar->m_FirstLine == 0);
    get_range(handle, "xrange", x);
    CHECK(near(x[1] - x[0], xspan));
    --wheel;
    CHECK(TwMouseWheel(wheel) == 1);
    checks += 1;
    /* Wheel down over the graph zooms out instead of scrolling the bar. */
    CHECK(bar->m_NbDisplayedLines < bar->m_NbHierLines);
    CHECK(TwMouseMotion(mx, my));
    CHECK(TwMouseWheel(--wheel) == 1);
    CHECK(bar->m_FirstLine == 0);
    get_range(handle, "xrange", x);
    CHECK(near(x[1] - x[0], xspan / 0.8));
    checks += 5;

    /* Bound lock buttons: the x ones under the frame, the y ones left of it. */
    struct CTwPlotVal *plot = &((CTwVarAtom *)bar->m_HierTags.items[first].m_Var)->m_Val.m_Plot;
    int xlock_y = xbtn_y, ylock_x = ybtn_x;
    int xmin_x = fx0 + wm / 2, xmax_x = fx1 - wm - 1 + wm / 2;
    int ymax_y = fy0 + wm / 2;
    click(xmin_x, xlock_y);
    CHECK(plot->m_Lock[0][0] && !plot->m_Lock[0][1] && !plot->m_Lock[1][0] && !plot->m_Lock[1][1]);
    get_range(handle, "xrange", x);
    double xmin = x[0];
    CHECK(TwMouseMotion(mx, my));
    CHECK(TwMouseWheel(++wheel) == 1);                            /* zooms around the locked minimum */
    get_range(handle, "xrange", x);
    CHECK(near(x[0], xmin) && near(x[1] - x[0], xspan));
    CHECK(TwMouseButton(TW_MOUSE_PRESSED, TW_MOUSE_LEFT));        /* x does not pan, y does */
    CHECK(TwMouseMotion(mx + 20, my + 20));
    CHECK(TwMouseButton(TW_MOUSE_RELEASED, TW_MOUSE_LEFT));
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], xmin) && !near(y[1] - y[0], 0));
    click(xmax_x, xlock_y);                                       /* both x bounds locked */
    CHECK(plot->m_Lock[0][1]);
    double yspan2 = y[1] - y[0];
    CHECK(TwMouseMotion(mx, my));
    CHECK(TwMouseWheel(++wheel) == 1);
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], xmin) && near(x[1] - x[0], xspan) && near(y[1] - y[0], yspan2 * 0.8));
    /* Autoscale keeps a locked bound: lock the y maximum, then press both A. */
    click(ylock_x, ymax_y);
    CHECK(plot->m_Lock[1][1]);
    double ymax = y[1];
    click(xauto_x, xlock_y);
    click(ybtn_x, yauto_y);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    double fit[2];                                                /* y fits the line in the x range shown */
    TwPlot_AutoRangeIn(&data, TW_PLOT_Y, x, fit);
    CHECK(near(x[0], xmin) && near(x[1], xmin + xspan) && near(y[1], ymax) && near(y[0], fit[0]));
    /* x unlocked and both refitted: x follows the line, but only below the
       locked y maximum. (Unlocking x would have moved y's fit too, so y left
       autoscale and needs its A as well.) */
    click(xmin_x, xlock_y);
    CHECK(!plot->m_Lock[0][0]);
    click(xmax_x, xlock_y);
    CHECK(!plot->m_Auto[0] && !plot->m_Auto[1]);
    click(xauto_x, xlock_y);
    click(ybtn_x, yauto_y);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    CHECK(ymax > 2 && ymax < 30);
    ex = 2 + (ymax - 2) / 28;
    CHECK(near(x[0], 0) && near(x[1], ex));
    click(ylock_x, ymax_y);                                       /* y unlocked too, both refitted: all of it */
    click(xauto_x, xlock_y);
    click(ybtn_x, yauto_y);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    CHECK(near(x[0], 0) && near(x[1], 3));
    checks += 12;

    /* A lock button never moves the view, even on axes in autoscale: lock the y
       minimum, let the data go below it, unlock. The axes the unlock would have
       moved leave autoscale instead; their A buttons refit them. */
    int ymin_y = fy1 - wm - 1 + wm / 2;
    click(ylock_x, ymin_y);
    CHECK(plot->m_Lock[1][0] && plot->m_Auto[0] && plot->m_Auto[1]);
    values[0] = -10;
    CHECK(TwDraw());
    double xb[2], yb[2];
    get_range(handle, "xrange", xb);
    get_range(handle, "yrange", yb);
    CHECK(near(yb[0], 0) && near(xb[0], 10.0 / 11));                /* x starts where the line crosses y = 0 */
    click(ylock_x, ymin_y);
    CHECK(!plot->m_Lock[1][0]);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], xb[0]) && near(x[1], xb[1]) && near(y[0], yb[0]) && near(y[1], yb[1]));
    CHECK(!plot->m_Auto[0] && !plot->m_Auto[1]);
    click(ybtn_x, yauto_y);
    click(xauto_x, xbtn_y);
    CHECK(TwDraw());
    get_range(handle, "xrange", x);
    get_range(handle, "yrange", y);
    CHECK(near(x[0], 0) && near(y[0], -10));
    checks += 7;

    CHECK(TwDeleteBar(handle));
    CHECK(TwTerminate());
}

static int compare_files(const char *expected_path, const char *actual_path)
{
    /* Text mode tolerates native CRLF checkouts on Windows. */
    FILE *expected = fopen(expected_path, "r");
    FILE *actual = fopen(actual_path, "r");
    if (!expected || !actual) {
        fprintf(stderr, "cannot open drawing baseline or actual trace\n");
        if (expected) fclose(expected);
        if (actual) fclose(actual);
        return 0;
    }
    size_t line = 1;
    int a, b;
    do {
        a = fgetc(expected);
        b = fgetc(actual);
        if (a != b) {
            fprintf(stderr, "drawing baseline differs at line %zu; compare %s and %s\n", line, expected_path, actual_path);
            fclose(expected);
            fclose(actual);
            return 0;
        }
        if (a == '\n') ++line;
    } while (a != EOF);
    int ok = !ferror(expected) && !ferror(actual);
    fclose(expected);
    fclose(actual);
    return ok;
}

int main(int argc, char **argv)
{
    /* nob passes the trace path: the build directory is per platform. */
    bool record = argc == 3 && !strcmp(argv[2], "--record");
    CHECK(argc == 2 || record);
    const char *actual_path = argv[1];
    const char *baseline_path = "tests/widget-layout.txt";
    FILE *output = fopen(actual_path, "wb");
    CHECK(output);
    TwHandleErrors(error_callback);
    test_parameters();
    for (int scale = 1; scale <= 2; ++scale)
        for (int font = 1; font <= 3; ++font)
            test_scene(output, font, scale);
    test_snap();
    test_snap_bars();
    test_wheel();
    test_plot_math();
    test_picker_math();
    test_tabrail_math();
    test_tabs();
    test_plotxy();
    test_plotxy_mouse();
    test_colorpicker();
    CHECK(fclose(output) == 0);
    if (record) {
        FILE *actual = fopen(actual_path, "rb");
        FILE *baseline = fopen(baseline_path, "wb");
        CHECK(actual && baseline);
        int byte;
        while ((byte = fgetc(actual)) != EOF) CHECK(fputc(byte, baseline) != EOF);
        CHECK(!ferror(actual));
        CHECK(fclose(actual) == 0);
        CHECK(fclose(baseline) == 0);
        printf("Recorded %s; review the fixture diff before accepting it.\n", baseline_path);
    } else {
        CHECK(compare_files(baseline_path, actual_path));
    }
    printf("PASS: %d parameter/scene checks and drawing baseline\n", checks);
    return EXIT_SUCCESS;
}
