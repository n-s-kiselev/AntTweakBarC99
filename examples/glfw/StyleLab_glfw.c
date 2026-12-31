//  ---------------------------------------------------------------------------
//
//  @file       StyleLab_glfw.c
//  @brief      Every AntTweakBar widget in one bar, and a second bar that
//              changes the first one's look while the program runs.
//
//              The "Widgets" bar holds one of each kind of widget: numbers,
//              booleans, lists, text, colors, rotations, a struct, an XY
//              plot and buttons. The "Style" bar changes only parameters the
//              library already accepts at run time - the bar's color, alpha
//              and text scheme, the font, the width of the value column, the
//              label, value and button alignment, and whether the bar shows
//              its groups on tabs. "Print style" writes the current
//              settings to stdout as TwDefine() strings, ready to paste into
//              a program; "Reset style" restores the look the program
//              started with.
//
//              Built on the frame of SimpleGL21_glfw.c: an OpenGL 2.1
//              window with a rotating cube, here driven by the widgets.
//              [Esc] quits.
//
//  ---------------------------------------------------------------------------

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <AntTweakBar.h>
#include "atb_glfw.h"   // shared GLFW3 <-> AntTweakBar glue for these examples
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ---------------------------------------------------------------------------
// Data shown by the "Widgets" bar
// ---------------------------------------------------------------------------

typedef enum { SHAPE_CUBE, SHAPE_FLAT, SHAPE_TALL } ShapeKind;

typedef struct
{
    float   Shininess;
    float   Specular[3];
    int     Metallic;
} Material;

static double   g_Speed = 0.3;          // turns per second
static int      g_Steps = 12;
static float    g_Scale = 1.0f;
static unsigned g_Mask = 0x00ff00ffu;
static double   g_Time = 0;
static int      g_Wire = 0;
static int      g_Lit = 1;
static int      g_Shape = SHAPE_CUBE;
static int      g_Quality = 1;
static char     g_Title[64] = "Style lab";
static char    *g_Notes = NULL;          // TW_TYPE_CDSTRING, malloc'ed by the library
static char     g_Story[256] =
    "A full-width text field. Long text wraps to the width of the bar; "
    "the field shows three lines of it.";
static float    g_CubeColor[4] = { 1.0f, 0.67f, 0.0f, 0.95f };
static float    g_BgColor[3] = { 0.29f, 0.10f, 0.39f };
static float    g_Fog[4] = { 0.6f, 0.7f, 0.9f, 0.5f };
static unsigned char g_Tint[4] = { 255, 255, 255, 255 };
static float    g_Rotation[4] = { 0, 0, 0, 1 };
static float    g_LightDir[3] = { -0.6f, -0.5f, -0.6f };
static Material g_Material = { 40.0f, { 0.8f, 0.8f, 0.8f }, 0 };

#define WAVE_POINTS 129
static float    g_WaveX[WAVE_POINTS], g_WaveY[WAVE_POINTS];
static TwPlotXY g_Wave = { g_WaveX, g_WaveY, WAVE_POINTS };

static void UpdateWave(double time)
{
    for (int i = 0; i < WAVE_POINTS; ++i)
    {
        g_WaveX[i] = -1.0f + 2.0f*(float)i/(WAVE_POINTS-1);
        g_WaveY[i] = (float)(sin(2.0*M_PI*(2.0*g_WaveX[i] - g_Speed*time)) * exp(-2.0*g_WaveX[i]*g_WaveX[i]));
    }
}

static void TW_CALL ResetRotationCB(void *clientData)
{
    (void)clientData;
    g_Rotation[0] = g_Rotation[1] = g_Rotation[2] = 0;
    g_Rotation[3] = 1;
}

static void TW_CALL CopyCDStringToClient(char **destPtr, const char *src)
{
    size_t len = src ? strlen(src) : 0;
    char *p = (char *)realloc(*destPtr, len + 1);
    if (p == NULL)
        return;
    memcpy(p, src ? src : "", len + 1);
    *destPtr = p;
}

static void AddWidgets(TwBar *bar)
{
    // Numbers. Each has a RotoSlider: press on the value and drag around it.
    TwAddVarRW(bar, "Speed", TW_TYPE_DOUBLE, &g_Speed,
               " group=Numbers min=0 max=2 step=0.01 keyincr=s keydecr=S help='Turns per second of the cube.' ");
    TwAddVarRW(bar, "Scale", TW_TYPE_FLOAT, &g_Scale,
               " group=Numbers min=0.2 max=2 step=0.01 precision=2 help='Size of the cube.' ");
    TwAddVarRW(bar, "Steps", TW_TYPE_INT32, &g_Steps, " group=Numbers min=1 max=64 help='An integer.' ");
    TwAddVarRW(bar, "Mask", TW_TYPE_UINT32, &g_Mask, " group=Numbers hexa=true help='An integer shown in hexadecimal.' ");
    TwAddVarRO(bar, "Time", TW_TYPE_DOUBLE, &g_Time, " group=Numbers precision=1 help='Read-only: seconds since start.' ");

    // Booleans and lists.
    TwAddVarRW(bar, "Wireframe", TW_TYPE_BOOL32, &g_Wire, " group=Choices key=w help='A checkbox.' ");
    TwAddVarRW(bar, "Lighting", TW_TYPE_BOOL32, &g_Lit, " group=Choices true=On false=Off help='A boolean with its own words.' ");
    {
        const TwEnumVal shapeEV[] = { { SHAPE_CUBE, "Cube" }, { SHAPE_FLAT, "Flat" }, { SHAPE_TALL, "Tall" } };
        TwAddVarRW(bar, "Shape", TwDefineEnum("StyleLabShape", shapeEV, 3), &g_Shape, " group=Choices help='A list.' ");
    }
    TwAddVarRW(bar, "Quality", TwDefineEnumFromString("StyleLabQuality", "Low,Medium,High,Ultra"), &g_Quality,
               " group=Choices help='A list defined from a string.' ");

    // Text.
    TwAddVarRW(bar, "Title", TW_TYPE_CSSTRING(sizeof(g_Title)), g_Title, " group=Text help='A static string.' ");
    TwAddVarRW(bar, "Notes", TW_TYPE_CDSTRING, &g_Notes, " group=Text help='A dynamic string.' ");
    TwAddVarRO(bar, "Renderer", TW_TYPE_CSSTRING(sizeof("OpenGL 2.1")), "OpenGL 2.1", " group=Text help='A read-only string.' ");
    TwAddVarRW(bar, "Story", TW_TYPE_CSSTRING(sizeof(g_Story)), g_Story,
               " group=Text full_width=true lines=3 help='A full-width multiline text field.' ");

    // Colors.
    TwAddVarRW(bar, "CubeColor", TW_TYPE_COLORPICKER, g_CubeColor,
               " group=Colors label='Cube' coloralpha=true help='A color picker.' ");
    TwAddVarRW(bar, "Background", TW_TYPE_COLOR3F, g_BgColor, " group=Colors help='A 3-float color.' ");
    TwAddVarRW(bar, "Fog", TW_TYPE_COLOR4F, g_Fog, " group=Colors colormode=hls help='A 4-float color with alpha, edited as HLS.' ");
    TwAddVarRW(bar, "Tint", TW_TYPE_COLOR32, g_Tint, " group=Colors coloralpha=true help='A 32-bit color.' ");

    // Rotations and a struct.
    TwAddVarRW(bar, "Rotation", TW_TYPE_QUAT4F, g_Rotation,
               " group=Orientation help='A quaternion: drag the arcball to turn the cube.' ");
    TwAddVarRW(bar, "LightDir", TW_TYPE_DIR3F, g_LightDir,
               " group=Orientation label='Light dir' help='A direction vector.' ");
    {
        const TwStructMember members[] = {
            { "Shininess", TW_TYPE_FLOAT,   offsetof(Material, Shininess), " min=1 max=128 step=1 " },
            { "Specular",  TW_TYPE_COLOR3F, offsetof(Material, Specular),  "" },
            { "Metallic",  TW_TYPE_BOOL32,  offsetof(Material, Metallic),  "" },
        };
        TwType materialType = TwDefineStruct("StyleLabMaterial", members, 3, sizeof(Material), NULL, NULL);
        TwAddVarRW(bar, "Material", materialType, &g_Material, " group=Orientation help='A struct: its members are a group.' ");
    }

    // XY plot.
    TwAddVarRO(bar, "Wave", TW_TYPE_PLOTXY, &g_Wave,
               " group=Plot lines=8 help='An XY plot. Drag to pan, wheel to zoom.' ");

    // Buttons.
    TwAddButton(bar, "ResetRotation", ResetRotationCB, NULL,
                " group=Buttons label='Reset rotation' key=r help='A button.' ");
    TwAddButton(bar, "Caption", NULL, NULL, " group=Buttons label='A button without a callback is a caption' ");
    TwAddSeparator(bar, "ButtonsSep", " group=Buttons ");
    TwAddButton(bar, "ResetRotationWide", ResetRotationCB, NULL,
                " group=Buttons label='Full-width button' full_width=true help='A button that spans the row.' ");

    // Tabs. With "tabbed=true" (the Style bar's Tabs switch) the bar shows one
    // page at a time, picked on the tab rail at its left edge. A group's
    // variables are on the group's tab; one tab can hold several groups.
    // Without it, as at the start, the tabs change nothing.
    TwDefine(" Widgets/Numbers tab=Values ");
    TwDefine(" Widgets/Choices tab=Values ");
    TwDefine(" Widgets/Text tab=Text ");
    TwDefine(" Widgets/Colors tab=Colors ");
    TwDefine(" Widgets/Orientation tab=Orientation ");
    TwDefine(" Widgets/Plot tab=Plot ");
    TwDefine(" Widgets/Buttons tab=Buttons ");
}

// ---------------------------------------------------------------------------
// "Style" bar: callbacks that read and write the Widgets bar's parameters
// ---------------------------------------------------------------------------

static TwBar *g_Widgets = NULL;

// Bar color and alpha, edited together with a color picker.
static void TW_CALL SetBarColorCB(const void *value, void *clientData)
{
    const float *c = (const float *)value;
    int rgb[3], alpha;
    (void)clientData;
    for (int i = 0; i < 3; ++i)
        rgb[i] = (int)(c[i]*255.0f + 0.5f);
    alpha = (int)(c[3]*255.0f + 0.5f);
    TwSetParam(g_Widgets, NULL, "color", TW_PARAM_INT32, 3, rgb);
    TwSetParam(g_Widgets, NULL, "alpha", TW_PARAM_INT32, 1, &alpha);
}

static void TW_CALL GetBarColorCB(void *value, void *clientData)
{
    float *c = (float *)value;
    int rgb[3] = { 0, 0, 0 }, alpha = 255;
    (void)clientData;
    TwGetParam(g_Widgets, NULL, "color", TW_PARAM_INT32, 3, rgb);
    TwGetParam(g_Widgets, NULL, "alpha", TW_PARAM_INT32, 1, &alpha);
    for (int i = 0; i < 3; ++i)
        c[i] = (float)rgb[i]/255.0f;
    c[3] = (float)alpha/255.0f;
}

// Enum-valued parameters stored as strings: clientData names the parameter;
// the bar is the Widgets bar, or GLOBAL (NULL) for the library-wide ones.
typedef struct
{
    TwBar      **Bar;          // NULL for GLOBAL
    const char  *Param;
    const char  *Names[4];
    int          Count;
} StringParam;

static StringParam g_TextParam        = { &g_Widgets, "text",        { "dark", "light" }, 2 };
static StringParam g_LabelAlignParam  = { &g_Widgets, "labelalign",  { "left", "right" }, 2 };
static StringParam g_ValueAlignParam  = { &g_Widgets, "valuealign",  { "default", "left", "center", "right" }, 4 };
static StringParam g_ButtonAlignParam = { NULL,       "buttonalign", { "left", "center", "right" }, 3 };

static void TW_CALL SetStringParamCB(const void *value, void *clientData)
{
    const StringParam *p = (const StringParam *)clientData;
    TwSetParam(p->Bar ? *p->Bar : NULL, NULL, p->Param, TW_PARAM_CSTRING, 1, p->Names[*(const int *)value]);
}

static void TW_CALL GetStringParamCB(void *value, void *clientData)
{
    const StringParam *p = (const StringParam *)clientData;
    char s[32] = "";
    TwGetParam(p->Bar ? *p->Bar : NULL, NULL, p->Param, TW_PARAM_CSTRING, sizeof(s), s);
    *(int *)value = 0;
    for (int i = 0; i < p->Count; ++i)
        if (strcmp(s, p->Names[i]) == 0)
            *(int *)value = i;
}

// Font: the three proportional sizes (GLOBAL fontsize) and the fixed-width
// font (GLOBAL fontstyle=fixed), as one list. fontstyle=default comes first
// when leaving the fixed font, because it also makes the font resizable again.
static void TW_CALL SetFontCB(const void *value, void *clientData)
{
    int font = *(const int *)value;
    (void)clientData;
    if (font == 4)
    {
        TwDefine(" GLOBAL fontstyle=fixed ");
        return;
    }
    TwDefine(" GLOBAL fontstyle=default ");
    TwSetParam(NULL, NULL, "fontsize", TW_PARAM_INT32, 1, &font);
}

static void TW_CALL GetFontCB(void *value, void *clientData)
{
    char style[16] = "";
    int size = 2;
    (void)clientData;
    TwGetParam(NULL, NULL, "fontstyle", TW_PARAM_CSTRING, sizeof(style), style);
    TwGetParam(NULL, NULL, "fontsize", TW_PARAM_INT32, 1, &size);
    *(int *)value = (strcmp(style, "fixed") == 0) ? 4 : size;
}

// Width of the value column in pixels; 0 means "fit".
static void TW_CALL SetValuesWidthCB(const void *value, void *clientData)
{
    int width = *(const int *)value;
    (void)clientData;
    if (width <= 0)
        TwSetParam(g_Widgets, NULL, "valueswidth", TW_PARAM_CSTRING, 1, "fit");
    else
        TwSetParam(g_Widgets, NULL, "valueswidth", TW_PARAM_INT32, 1, &width);
}

static void TW_CALL GetValuesWidthCB(void *value, void *clientData)
{
    int width = 0;
    (void)clientData;
    TwGetParam(g_Widgets, NULL, "valueswidth", TW_PARAM_INT32, 1, &width);
    *(int *)value = (width > 0) ? width : 0;
}

// Tabs on or off: the bar's tabbed parameter.
static void TW_CALL SetTabbedCB(const void *value, void *clientData)
{
    (void)clientData;
    TwSetParam(g_Widgets, NULL, "tabbed", TW_PARAM_INT32, 1, value);
}

static void TW_CALL GetTabbedCB(void *value, void *clientData)
{
    (void)clientData;
    TwGetParam(g_Widgets, NULL, "tabbed", TW_PARAM_INT32, 1, value);
}

// The current style as two TwDefine() strings: one for the Widgets bar, one
// for GLOBAL.
static void FormatStyle(char *barDef, size_t barSize, char *globalDef, size_t globalSize)
{
    int rgb[3] = { 0, 0, 0 }, alpha = 255, width = 0, tabbed = 0;
    char text[16] = "", labelAlign[16] = "", valueAlign[16] = "", activeTab[32] = "";
    char fontStyle[16] = "", buttonAlign[16] = "", valuesWidth[16];
    int fontSize = 2;

    TwGetParam(g_Widgets, NULL, "color", TW_PARAM_INT32, 3, rgb);
    TwGetParam(g_Widgets, NULL, "alpha", TW_PARAM_INT32, 1, &alpha);
    TwGetParam(g_Widgets, NULL, "text", TW_PARAM_CSTRING, sizeof(text), text);
    TwGetParam(g_Widgets, NULL, "valueswidth", TW_PARAM_INT32, 1, &width);
    TwGetParam(g_Widgets, NULL, "labelalign", TW_PARAM_CSTRING, sizeof(labelAlign), labelAlign);
    TwGetParam(g_Widgets, NULL, "valuealign", TW_PARAM_CSTRING, sizeof(valueAlign), valueAlign);
    TwGetParam(g_Widgets, NULL, "tabbed", TW_PARAM_INT32, 1, &tabbed);
    TwGetParam(g_Widgets, NULL, "activetab", TW_PARAM_CSTRING, sizeof(activeTab), activeTab);
    TwGetParam(NULL, NULL, "fontsize", TW_PARAM_INT32, 1, &fontSize);
    TwGetParam(NULL, NULL, "fontstyle", TW_PARAM_CSTRING, sizeof(fontStyle), fontStyle);
    TwGetParam(NULL, NULL, "buttonalign", TW_PARAM_CSTRING, sizeof(buttonAlign), buttonAlign);

    if (width > 0)
        snprintf(valuesWidth, sizeof(valuesWidth), "%d", width);
    else
        snprintf(valuesWidth, sizeof(valuesWidth), "fit");
    snprintf(barDef, barSize,
             " %s color='%d %d %d' alpha=%d text=%s valueswidth=%s labelalign=%s valuealign=%s tabbed=%s activetab='%s' ",
             TwGetBarName(g_Widgets), rgb[0], rgb[1], rgb[2], alpha, text, valuesWidth, labelAlign, valueAlign,
             tabbed ? "true" : "false", activeTab);
    if (strcmp(fontStyle, "fixed") == 0)
        snprintf(globalDef, globalSize, " GLOBAL fontstyle=fixed buttonalign=%s ", buttonAlign);
    else
        snprintf(globalDef, globalSize, " GLOBAL fontstyle=default fontsize=%d buttonalign=%s ", fontSize, buttonAlign);
}

static char g_StartBarDef[256], g_StartGlobalDef[128];

static void TW_CALL PrintStyleCB(void *clientData)
{
    char barDef[256], globalDef[128];
    (void)clientData;
    FormatStyle(barDef, sizeof(barDef), globalDef, sizeof(globalDef));
    printf("TwDefine(\"%s\");\nTwDefine(\"%s\");\n", barDef, globalDef);
    fflush(stdout);
}

static void TW_CALL ResetStyleCB(void *clientData)
{
    (void)clientData;
    TwDefine(g_StartGlobalDef);
    TwDefine(g_StartBarDef);
}

static void AddStyleControls(TwBar *bar)
{
    TwAddVarCB(bar, "BarColor", TW_TYPE_COLORPICKER, SetBarColorCB, GetBarColorCB, NULL,
               " label='Bar color' coloralpha=true help='The color and alpha of the Widgets bar (color, alpha).' ");
    {
        const TwEnumVal textEV[] = { { 0, "Dark" }, { 1, "Light" } };
        TwAddVarCB(bar, "Text", TwDefineEnum("StyleLabText", textEV, 2), SetStringParamCB, GetStringParamCB, &g_TextParam,
                   " help='Dark or light text, for a light or dark bar color (text).' ");
    }
    {
        const TwEnumVal fontEV[] = { { 1, "Small" }, { 2, "Normal" }, { 3, "Large" }, { 4, "Fixed" } };
        TwAddVarCB(bar, "Font", TwDefineEnum("StyleLabFont", fontEV, 4), SetFontCB, GetFontCB, NULL,
                   " help='Font of every bar (GLOBAL fontsize, fontstyle).' ");
    }
    TwAddVarCB(bar, "ValuesWidth", TW_TYPE_INT32, SetValuesWidthCB, GetValuesWidthCB, NULL,
               " label='Values width' min=0 max=1000 step=5 help='Width of the value column in pixels; 0 fits it to the values (valueswidth).' ");
    {
        const TwEnumVal labelEV[] = { { 0, "Left" }, { 1, "Right" } };
        TwAddVarCB(bar, "LabelAlign", TwDefineEnum("StyleLabLabelAlign", labelEV, 2), SetStringParamCB, GetStringParamCB, &g_LabelAlignParam,
                   " label='Label align' help='Alignment of every label in the Widgets bar (labelalign).' ");
    }
    {
        const TwEnumVal valueEV[] = { { 0, "Default" }, { 1, "Left" }, { 2, "Center" }, { 3, "Right" } };
        TwAddVarCB(bar, "ValueAlign", TwDefineEnum("StyleLabValueAlign", valueEV, 4), SetStringParamCB, GetStringParamCB, &g_ValueAlignParam,
                   " label='Value align' help='Alignment of every value in the Widgets bar (valuealign).' ");
    }
    {
        const TwEnumVal buttonEV[] = { { 0, "Left" }, { 1, "Center" }, { 2, "Right" } };
        TwAddVarCB(bar, "ButtonAlign", TwDefineEnum("StyleLabButtonAlign", buttonEV, 3), SetStringParamCB, GetStringParamCB, &g_ButtonAlignParam,
                   " label='Button align' help='Alignment of every button (GLOBAL buttonalign).' ");
    }
    TwAddVarCB(bar, "Tabbed", TW_TYPE_BOOL32, SetTabbedCB, GetTabbedCB, NULL,
               " label='Tabs' help='Shows the Widgets bar one page at a time, picked on the tab rail at its left edge (tabbed).' ");
    TwAddSeparator(bar, NULL, "");
    TwAddButton(bar, "PrintStyle", PrintStyleCB, NULL,
                " label='Print style' key=p help='Writes the current style to stdout as TwDefine() strings.' ");
    TwAddButton(bar, "ResetStyle", ResetStyleCB, NULL,
                " label='Reset style' help='Restores the style the program started with.' ");
}

// ---------------------------------------------------------------------------
// Window, input and drawing (the frame of SimpleGL21_glfw.c)
// ---------------------------------------------------------------------------

static void keyHook(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    (void)scancode; (void)mods;
    if (action == GLFW_PRESS && key == GLFW_KEY_ESCAPE)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
}

// Runs on every framebuffer resize, before TwWindowSize(). Size is in pixels.
static void resizeHook(GLFWwindow *window, int width, int height)
{
    (void)window;
    if (height == 0) height = 1;
    double top = tan(45.0 * 0.01745329251) * 1.0;
    double right = top * (double)width / (double)height;
    glViewport(0, 0, width, height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-right, right, -top, top, 1.0, 100.0);
}

// Rotation matrix of the unit quaternion {x, y, z, w}, column-major.
static void QuatToMatrix(const float *q, float *m)
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1-2*(y*y+z*z); m[4] = 2*(x*y-z*w);   m[8]  = 2*(x*z+y*w);   m[12] = 0;
    m[1] = 2*(x*y+z*w);   m[5] = 1-2*(x*x+z*z); m[9]  = 2*(y*z-x*w);   m[13] = 0;
    m[2] = 2*(x*z-y*w);   m[6] = 2*(y*z+x*w);   m[10] = 1-2*(x*x+y*y); m[14] = 0;
    m[3] = 0;             m[7] = 0;             m[11] = 0;             m[15] = 1;
}

static void DrawCube(void)
{
    static const float n[6][3] = { {0,0,1}, {0,0,-1}, {-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0} };
    static const float v[6][4][3] = {
        { {-.5f,-.5f, .5f}, { .5f,-.5f, .5f}, { .5f, .5f, .5f}, {-.5f, .5f, .5f} },
        { { .5f,-.5f,-.5f}, {-.5f,-.5f,-.5f}, {-.5f, .5f,-.5f}, { .5f, .5f,-.5f} },
        { {-.5f,-.5f,-.5f}, {-.5f,-.5f, .5f}, {-.5f, .5f, .5f}, {-.5f, .5f,-.5f} },
        { { .5f,-.5f, .5f}, { .5f,-.5f,-.5f}, { .5f, .5f,-.5f}, { .5f, .5f, .5f} },
        { {-.5f,-.5f,-.5f}, { .5f,-.5f,-.5f}, { .5f,-.5f, .5f}, {-.5f,-.5f, .5f} },
        { {-.5f, .5f, .5f}, { .5f, .5f, .5f}, { .5f, .5f,-.5f}, {-.5f, .5f,-.5f} },
    };
    glBegin(GL_QUADS);
    for (int f = 0; f < 6; ++f)
    {
        glNormal3fv(n[f]);
        for (int i = 0; i < 4; ++i)
            glVertex3fv(v[f][i]);
    }
    glEnd();
}

// Draws the cube in two passes, back faces first, so it can be transparent.
static void DrawModel(void)
{
    static const float shapeScale[3][3] = { { 1, 1, 1 }, { 1.6f, 0.4f, 1.6f }, { 0.6f, 1.8f, 0.6f } };
    float rotation[16];
    float lightPos[4] = { -g_LightDir[0], -g_LightDir[1], -g_LightDir[2], 0 };
    float specular[4] = { g_Material.Specular[0], g_Material.Specular[1], g_Material.Specular[2], 1 };

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    glEnable(GL_LIGHT0);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, specular);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, g_Material.Shininess);
    glLineWidth(3.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glTranslatef(0, 0, -5.0f);
    QuatToMatrix(g_Rotation, rotation);
    glMultMatrixf(rotation);
    glRotated(360.0 * g_Speed * g_Time, 0.4, 1, 0.2);
    glScalef(g_Scale*shapeScale[g_Shape][0], g_Scale*shapeScale[g_Shape][1], g_Scale*shapeScale[g_Shape][2]);
    glColor4f(g_CubeColor[0]*g_Tint[0]/255.0f, g_CubeColor[1]*g_Tint[1]/255.0f,
              g_CubeColor[2]*g_Tint[2]/255.0f, g_CubeColor[3]*g_Tint[3]/255.0f);

    if (g_Wire)
    {
        glDisable(GL_CULL_FACE);
        glDisable(GL_LIGHTING);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        DrawCube();
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        return;
    }
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    if (g_Lit) glEnable(GL_LIGHTING); else glDisable(GL_LIGHTING);
    for (int pass = 0; pass < 2; ++pass)
    {
        glCullFace(pass == 0 ? GL_FRONT : GL_BACK);
        DrawCube();
    }
}

static void error_callback(int error, const char *description)
{
    fprintf(stderr, "GLFW error %d: %s\n", error, description);
    fflush(stderr);
}

// Size or position in "reference" (96 DPI) pixels, scaled to framebuffer pixels.
static void SetBarRect(TwBar *bar, int x, int y, int w, int h)
{
    int pos[2]  = { (int)(x * atb_glfw_ContentScaleX() + 0.5f), (int)(y * atb_glfw_ContentScaleY() + 0.5f) };
    int size[2] = { (int)(w * atb_glfw_ContentScaleX() + 0.5f), (int)(h * atb_glfw_ContentScaleY() + 0.5f) };
    TwSetParam(bar, NULL, "position", TW_PARAM_INT32, 2, pos);
    TwSetParam(bar, NULL, "size", TW_PARAM_INT32, 2, size);
}

int main(void)
{
    GLFWwindow *window;

    glfwSetErrorCallback(error_callback);
    if (!glfwInit())
    {
        fprintf(stderr, "GLFW initialization failed\n");
        return 1;
    }

    // See SimpleGL21_glfw.c: window size in reference pixels, grown to the
    // monitor's pixel density where the platform does not do it itself.
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    window = glfwCreateWindow(1000, 760, "AntTweakBar style lab (GLFW3, OpenGL 2.1)", NULL, NULL);
    if (!window)
    {
        fprintf(stderr, "Cannot open GLFW window\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        fprintf(stderr, "Failed to initialize GLAD\n");
        glfwTerminate();
        return 1;
    }

    atb_glfw_SetFontScaling(window);   // before TwInit(), see atb_glfw.h
    if (!TwInit(TW_OPENGL, NULL))
    {
        const char *err = TwGetLastError();
        fprintf(stderr, "TwInit failed: %s\n", err ? err : "Unknown error");
        glfwTerminate();
        return 1;
    }
    {
        atb_glfw_Hooks hooks = { 0 };
        hooks.key = keyHook;
        hooks.resize = resizeHook;
        atb_glfw_Attach(window, &hooks);
    }
    TwCopyCDStringToClientFunc(CopyCDStringToClient);
    TwDefine(" GLOBAL snapdistance=40 help='Every widget in one bar (Widgets), and a bar that changes its look at run time (Style). [Esc] quits.' ");

    UpdateWave(0);
    g_Widgets = TwNewBar("Widgets");
    TwDefine(" Widgets help='One widget of each kind.' ");
    SetBarRect(g_Widgets, 16, 16, 320, 728);
    AddWidgets(g_Widgets);

    TwBar *style = TwNewBar("Style");
    TwDefine(" Style help='Changes the look of the Widgets bar while the program runs.' color='60 60 60' alpha=230 ");
    SetBarRect(style, 1000 - 16 - 260, 16, 260, 300);
    AddStyleControls(style);

    double start = glfwGetTime();
    int styleSaved = 0;
    while (!glfwWindowShouldClose(window))
    {
        g_Time = glfwGetTime() - start;
        UpdateWave(g_Time);

        glClearColor(g_BgColor[0], g_BgColor[1], g_BgColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        DrawModel();
        TwDraw();

        // "Reset style" returns to the style of the first frame: the first
        // TwDraw() fits the value column to the font, so the starting
        // valueswidth is known only now.
        if (!styleSaved)
        {
            FormatStyle(g_StartBarDef, sizeof(g_StartBarDef), g_StartGlobalDef, sizeof(g_StartGlobalDef));
            styleSaved = 1;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    TwTerminate();
    atb_glfw_Detach(window);   // releases the cursors, after TwTerminate()
    glfwTerminate();
    free(g_Notes);
    return 0;
}
