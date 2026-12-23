#include "../src/TwPrecomp.h"
#include "../src/TwMgr.h"
#include "../src/TwBar.h"
#include "../src/TwPlot.h"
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

    /* The U button sits right of F; clicking it toggles the flag, not a drag. */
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

/* The XY plot variable: its block of rows and its parameters. */
/* The range a plot named "sig" shows on one axis now. */
static void get_range(TwBar *bar, const char *axis, double out[2])
{
    CHECK(TwGetParam(bar, "sig", axis, TW_PARAM_DOUBLE, 2, out) == 2);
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
    test_plotxy();
    test_plotxy_mouse();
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
