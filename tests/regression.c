#include "../src/TwPrecomp.h"
#include "../src/TwMgr.h"
#include "../src/TwBar.h"
#include "record_graph.h"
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
