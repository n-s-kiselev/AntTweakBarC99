//  ---------------------------------------------------------------------------
//
//  @file       TwBar.cpp
//  @author     Philippe Decaudin
//  @license    This file is part of the AntTweakBar library.
//              For conditions of distribution and use, see License.txt
//
//  ---------------------------------------------------------------------------


#include "TwPrecomp.h"
#include <AntTweakBar.h>
#include "TwMgr.h"
#include "TwBar.h"
#include "TwColors.h"
#include "TwTime.h"
#include "TwPlot.h"

extern const char *g_ErrNotFound;
const char *g_ErrUnknownAttrib  = "Unknown parameter"; // shared with TwMgr.c (see its own `extern const char *g_ErrUnknownAttrib;`)
static const char *g_ErrInvalidAttrib  = "Invalid parameter";
static const char *g_ErrNotGroup       = "Value is not a group";
const char *g_ErrNoValue        = "Value required"; // shared with TwMgr.c (see its own `extern const char *g_ErrNoValue;`)
const char *g_ErrBadValue       = "Bad value"; // shared with TwMgr.c (see its own `extern const char *g_ErrBadValue;`)
static const char *g_ErrUnknownType    = "Unknown type";

#undef PERF         // comment to print benchs
#define PERF(cmd)

// Was PerfTimer g_BarTimer - a free-running clock never Reset() after
// construction, so "elapsed since construction" was really just "elapsed
// since program start," identical to what TwGetTimeSeconds() (TwTime.h)
// already provides. All call sites now call it directly.

// Maps each named native cursor to the toolkit-agnostic ETwCursor value
// reported to a callback installed via TwSetCursorCallback (see
// AntTweakBar.h and CTwMgr_SetCursor).
#define ANT_CURSOR_SEMANTIC_Arrow           TW_CURSOR_ARROW
#define ANT_CURSOR_SEMANTIC_Move            TW_CURSOR_MOVE
#define ANT_CURSOR_SEMANTIC_WE              TW_CURSOR_RESIZE_WE
#define ANT_CURSOR_SEMANTIC_NS              TW_CURSOR_RESIZE_NS
#define ANT_CURSOR_SEMANTIC_TopRight        TW_CURSOR_RESIZE_NESW
#define ANT_CURSOR_SEMANTIC_BottomLeft      TW_CURSOR_RESIZE_NESW
#define ANT_CURSOR_SEMANTIC_TopLeft         TW_CURSOR_RESIZE_NWSE
#define ANT_CURSOR_SEMANTIC_BottomRight     TW_CURSOR_RESIZE_NWSE
#define ANT_CURSOR_SEMANTIC_Help            TW_CURSOR_HELP
#define ANT_CURSOR_SEMANTIC_Hand            TW_CURSOR_HAND
#define ANT_CURSOR_SEMANTIC_Cross           TW_CURSOR_CROSS
#define ANT_CURSOR_SEMANTIC_UpArrow         TW_CURSOR_UPARROW
#define ANT_CURSOR_SEMANTIC_No              TW_CURSOR_NO
#define ANT_CURSOR_SEMANTIC_IBeam           TW_CURSOR_IBEAM
#define ANT_CURSOR_SEMANTIC_Hidden          TW_CURSOR_HIDDEN

#define ANT_SET_CURSOR(_Name)       CTwMgr_SetCursor(ANT_CURSOR_SEMANTIC_##_Name)

#if !defined(ANT_WINDOWS)
#   define _stricmp strcasecmp
#   define _strdup  strdup
#endif  // defined(ANT_WINDOWS)

#if !defined(M_PI)
#   define M_PI 3.1415926535897932384626433832795
#endif  // !defined(M_PI)

static const float  FLOAT_MAX  = 3.0e+38f;
static const double DOUBLE_MAX = 1.0e+308;
static const double DOUBLE_EPS = 1.0e-307;

bool IsCustomType(int _Type)
{
    return (g_TwMgr && _Type>=(int)TW_TYPE_CUSTOM_BASE && _Type<(int)TW_TYPE_CUSTOM_BASE+g_TwMgr->m_NbCustoms);
}

bool IsCSStringType(int _Type)
{
    return (_Type>(int)TW_TYPE_CSSTRING_BASE && _Type<=(int)TW_TYPE_CSSTRING_MAX);
}

bool IsEnumType(int _Type)
{
    return (g_TwMgr && _Type>=(int)TW_TYPE_ENUM_BASE && _Type<(int)TW_TYPE_ENUM_BASE+(int)g_TwMgr->m_Enums.count);
}

//  ---------------------------------------------------------------------------

void CTwVar_InitBase(CTwVar *_Var, ETwVarKind _Kind)
{
    _Var->m_Kind = _Kind;
    _Var->m_Name = sdsempty();
    _Var->m_Label = sdsempty();
    _Var->m_Help = sdsempty();
    _Var->m_Tab = sdsempty();
    _Var->m_IsRoot = false;
    _Var->m_DontClip = false;
    _Var->m_Visible = true;
    _Var->m_FullWidth = false;
    _Var->m_AlignRight = false;
    _Var->m_ValueAlign = TW_ALIGN_AUTO;
    _Var->m_LeftMargin = 0;
    _Var->m_TopMargin = 0;
    _Var->m_ColorPtr = &COLOR32_WHITE;
    _Var->m_BgColorPtr = &COLOR32_ZERO;   // default
}

void CTwVar_FreeBase(CTwVar *_Var)
{
    sdsfree(_Var->m_Name);
    sdsfree(_Var->m_Label);
    sdsfree(_Var->m_Help);
    sdsfree(_Var->m_Tab);
}

// Dispatchers: forward to the concrete kind's own (ordinary, non-virtual)
// method, replacing the C++ virtual calls this project used to rely on.
bool CTwVar_IsCustom(const CTwVar *_Var)
{
    return _Var->m_Kind==TW_VARKIND_ATOM && IsCustomType(((const CTwVarAtom *)_Var)->m_Type);
}

const CTwVar *CTwVar_Find(const CTwVar *_Var, const char *_Name, CTwVarGroup **_Parent, int *_Index)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        return CTwVarAtom_Find((const CTwVarAtom *)_Var, _Name, _Parent, _Index);
    else
        return CTwVarGroup_Find((const CTwVarGroup *)_Var, _Name, _Parent, _Index);
}

int CTwVar_HasAttrib(const CTwVar *_Var, const char *_Attrib, bool *_HasValue)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        return CTwVarAtom_HasAttrib((const CTwVarAtom *)_Var, _Attrib, _HasValue);
    else
        return CTwVarGroup_HasAttrib((const CTwVarGroup *)_Var, _Attrib, _HasValue);
}

int CTwVar_SetAttrib(CTwVar *_Var, int _AttribID, const char *_Value, TwBar *_Bar, CTwVarGroup *_VarParent, int _VarIndex)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        return CTwVarAtom_SetAttrib((CTwVarAtom *)_Var, _AttribID, _Value, _Bar, _VarParent, _VarIndex);
    else
        return CTwVarGroup_SetAttrib((CTwVarGroup *)_Var, _AttribID, _Value, _Bar, _VarParent, _VarIndex);
}

ERetType CTwVar_GetAttrib(const CTwVar *_Var, int _AttribID, TwBar *_Bar, CTwVarGroup *_VarParent, int _VarIndex, CDoubleArray *outDouble, sds *outString)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        return CTwVarAtom_GetAttrib((const CTwVarAtom *)_Var, _AttribID, _Bar, _VarParent, _VarIndex, outDouble, outString);
    else
        return CTwVarGroup_GetAttrib((const CTwVarGroup *)_Var, _AttribID, _Bar, _VarParent, _VarIndex, outDouble, outString);
}

void CTwVar_SetReadOnly(CTwVar *_Var, bool _ReadOnly)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        CTwVarAtom_SetReadOnly((CTwVarAtom *)_Var, _ReadOnly);
    else
        CTwVarGroup_SetReadOnly((CTwVarGroup *)_Var, _ReadOnly);
}

bool CTwVar_IsReadOnly(const CTwVar *_Var)
{
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        return CTwVarAtom_IsReadOnly((const CTwVarAtom *)_Var);
    else
        return CTwVarGroup_IsReadOnly((const CTwVarGroup *)_Var);
}

void CTwVar_Delete(CTwVar *_Var)
{
    if( _Var==NULL )
        return;
    if( _Var->m_Kind==TW_VARKIND_ATOM )
        CTwVarAtom_Free((CTwVarAtom *)_Var);
    else
        CTwVarGroup_Free((CTwVarGroup *)_Var);
    free(_Var);
}

void CTwVarAtom_Init(CTwVarAtom *_Atom)
{
    CTwVar_InitBase(&_Atom->m_Base, TW_VARKIND_ATOM);
    _Atom->m_Type = TW_TYPE_UNDEF;
    _Atom->m_Ptr = NULL;
    _Atom->m_SetCallback = NULL;
    _Atom->m_GetCallback = NULL;
    _Atom->m_ClientData = NULL;
    _Atom->m_ReadOnly = false;
    _Atom->m_NoSlider = false;
    _Atom->m_RotoSteps = 0;
    _Atom->m_KeyIncr[0] = 0;
    _Atom->m_KeyIncr[1] = 0;
    _Atom->m_KeyDecr[0] = 0;
    _Atom->m_KeyDecr[1] = 0;
    memset(&_Atom->m_Val, 0, sizeof(union CTwVal));
}

void CTwVarAtom_Free(CTwVarAtom *_Atom)
{
    if( _Atom->m_Type==TW_TYPE_BOOL8 || _Atom->m_Type==TW_TYPE_BOOL16 || _Atom->m_Type==TW_TYPE_BOOL32 || _Atom->m_Type==TW_TYPE_BOOLCPP )
    {
        if( _Atom->m_Val.m_Bool.m_FreeTrueString && _Atom->m_Val.m_Bool.m_TrueString!=NULL )
        {
            free(_Atom->m_Val.m_Bool.m_TrueString);
            _Atom->m_Val.m_Bool.m_TrueString = NULL;
        }
        if( _Atom->m_Val.m_Bool.m_FreeFalseString && _Atom->m_Val.m_Bool.m_FalseString!=NULL )
        {
            free(_Atom->m_Val.m_Bool.m_FalseString);
            _Atom->m_Val.m_Bool.m_FalseString = NULL;
        }
    }
    // TW_TYPE_CDSTDSTRING (the internal type TW_TYPE_STDSTRING variables
    // were converted to) cleanup removed along with TW_TYPE_STDSTRING.
    CTwVar_FreeBase(&_Atom->m_Base);
}

CTwVarAtom *CTwVarAtom_New(void)
{
    CTwVarAtom *Atom = (CTwVarAtom *)malloc(sizeof(CTwVarAtom));
    CTwVarAtom_Init(Atom);
    return Atom;
}

//  ---------------------------------------------------------------------------

// The client's color of a TW_TYPE_COLORPICKER atom, read anew on every use: from
// its pointer or its get callback (which gets a buffer holding opaque black).
static void CTwVarAtom_PickerRead(const CTwVarAtom *_Atom, float _Rgba[4])
{
    _Rgba[0] = _Rgba[1] = _Rgba[2] = 0;
    _Rgba[3] = 1;
    if( _Atom->m_Ptr!=NULL )
        memcpy(_Rgba, _Atom->m_Ptr, 4*sizeof(float));
    else if( _Atom->m_GetCallback!=NULL )
        _Atom->m_GetCallback(_Rgba, _Atom->m_ClientData);
}

void CTwVarAtom_ValueToString(const CTwVarAtom *_Atom, sds *_Str)
{
    assert(_Str!=NULL);
    static const char *ErrStr = "unreachable";
    char Tmp[1024];
    if( _Atom->m_Type==TW_TYPE_UNDEF || _Atom->m_Type==TW_TYPE_HELP_ATOM || _Atom->m_Type==TW_TYPE_HELP_GRP || _Atom->m_Type==TW_TYPE_BUTTON || _Atom->m_Type==TW_TYPE_PLOTXY )  // has no value
    {
        *_Str = sdscpy(*_Str, "");
        return;
    }
    else if( _Atom->m_Type==TW_TYPE_COLORPICKER )   // the color as hex code
    {
        float Rgba[4];
        char Hex[16];
        CTwVarAtom_PickerRead(_Atom, Rgba);
        TwColorPicker_FormatHex(Rgba, _Atom->m_Val.m_Picker.m_HasAlpha, Hex);
        *_Str = sdscpy(*_Str, Hex);
        return;
    }
    else if( _Atom->m_Type==TW_TYPE_HELP_HEADER )
    {
        *_Str = sdscpy(*_Str, "SHORTCUTS");
        return;
    }
    else if( _Atom->m_Type==TW_TYPE_SHORTCUT ) // special case for help bar: display shortcut
    {
        *_Str = sdscpy(*_Str, "");
        if( _Atom->m_ReadOnly && _Atom->m_Val.m_Shortcut.m_Incr[0]==0 && _Atom->m_Val.m_Shortcut.m_Decr[0]==0 )
            *_Str = sdscpy(*_Str, "(read only)");
        else
        {
            if( _Atom->m_Val.m_Shortcut.m_Incr[0]>0 )
                TwGetKeyString(_Str, _Atom->m_Val.m_Shortcut.m_Incr[0], _Atom->m_Val.m_Shortcut.m_Incr[1]);
            else
                *_Str = sdscat(*_Str, "(none)");
            if( _Atom->m_Val.m_Shortcut.m_Decr[0]>0 )
            {
                *_Str = sdscat(*_Str, "  ");
                TwGetKeyString(_Str, _Atom->m_Val.m_Shortcut.m_Decr[0], _Atom->m_Val.m_Shortcut.m_Decr[1]);
            }
        }
        return;
    }
    else if( _Atom->m_Type==TW_TYPE_HELP_STRUCT )
    {
        int idx = _Atom->m_Val.m_HelpStruct.m_StructType - TW_TYPE_STRUCT_BASE;
        if( idx>=0 && idx<(int)g_TwMgr->m_Structs.count )
        {
            if( sdslen(g_TwMgr->m_Structs.items[idx].m_Name)>0 )
            {
                *_Str = sdscpy(*_Str, "{");
                *_Str = sdscat(*_Str, g_TwMgr->m_Structs.items[idx].m_Name);
                *_Str = sdscat(*_Str, "}");
            }
            else
                *_Str = sdscpy(*_Str, "{struct}");
        }
        return;
    }

    if( _Atom->m_Ptr==NULL && _Atom->m_GetCallback==NULL )
    {
        *_Str = sdscpy(*_Str, ErrStr);
        return;
    }
    bool UseGet = (_Atom->m_GetCallback!=NULL);
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOLCPP:
        {
            bool Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(bool *)_Atom->m_Ptr;
            if( Val )
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_TrueString!=NULL) ? _Atom->m_Val.m_Bool.m_TrueString : "1");
            else
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_FalseString!=NULL) ? _Atom->m_Val.m_Bool.m_FalseString : "0");
        }
        break;
    case TW_TYPE_BOOL8:
        {
            char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(char *)_Atom->m_Ptr;
            if( Val )
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_TrueString!=NULL) ? _Atom->m_Val.m_Bool.m_TrueString : "1");
            else
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_FalseString!=NULL) ? _Atom->m_Val.m_Bool.m_FalseString : "0");
        }
        break;
    case TW_TYPE_BOOL16:
        {
            short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(short *)_Atom->m_Ptr;
            if( Val )
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_TrueString!=NULL) ? _Atom->m_Val.m_Bool.m_TrueString : "1");
            else
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_FalseString!=NULL) ? _Atom->m_Val.m_Bool.m_FalseString : "0");
        }
        break;
    case TW_TYPE_BOOL32:
        {
            int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(int *)_Atom->m_Ptr;
            if( Val )
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_TrueString!=NULL) ? _Atom->m_Val.m_Bool.m_TrueString : "1");
            else
                *_Str = sdscpy(*_Str, (_Atom->m_Val.m_Bool.m_FalseString!=NULL) ? _Atom->m_Val.m_Bool.m_FalseString : "0");
        }
        break;
    case TW_TYPE_CHAR:
        {
            unsigned char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned char *)_Atom->m_Ptr;
            if( Val!=0 )
            {
                int d = Val;
                if( _Atom->m_Val.m_Char.m_Hexa )
                    sprintf(Tmp, "%c (0x%.2X)", Val, d);
                else
                    sprintf(Tmp, "%c (%d)", Val, d);
                *_Str = sdscpy(*_Str, Tmp);
            }
            else
            {
                *_Str = sdscpy(*_Str, "  (0)");
                (*_Str)[0] = '\0';
            }
        }
        break;
    case TW_TYPE_INT8:
        {
            signed char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(signed char *)_Atom->m_Ptr;
            int d = Val;
            if( _Atom->m_Val.m_Int8.m_Hexa )
                sprintf(Tmp, "0x%.2X", d&0xff);
            else
                sprintf(Tmp, "%d", d);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_UINT8:
        {
            unsigned char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned char *)_Atom->m_Ptr;
            unsigned int d = Val;
            if( _Atom->m_Val.m_UInt8.m_Hexa )
                sprintf(Tmp, "0x%.2X", d);
            else        
                sprintf(Tmp, "%u", d);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_INT16:
        {
            short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(short *)_Atom->m_Ptr;
            int d = Val;
            if( _Atom->m_Val.m_Int16.m_Hexa )
                sprintf(Tmp, "0x%.4X", d&0xffff);
            else
                sprintf(Tmp, "%d", d);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_UINT16:
        {
            unsigned short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned short *)_Atom->m_Ptr;
            unsigned int d = Val;
            if( _Atom->m_Val.m_UInt16.m_Hexa )
                sprintf(Tmp, "0x%.4X", d);
            else
                sprintf(Tmp, "%u", d);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_INT32:
        {
            int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(int *)_Atom->m_Ptr;
            if( _Atom->m_Val.m_Int32.m_Hexa )
                sprintf(Tmp, "0x%.8X", Val);
            else
                sprintf(Tmp, "%d", Val);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_UINT32:
        {
            unsigned int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned int *)_Atom->m_Ptr;
            if( _Atom->m_Val.m_UInt32.m_Hexa )
                sprintf(Tmp, "0x%.8X", Val);
            else
                sprintf(Tmp, "%u", Val);
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    case TW_TYPE_FLOAT:
        {
            float Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(float *)_Atom->m_Ptr;
            if( _Atom->m_Val.m_Float32.m_Precision<0 )
                sprintf(Tmp, "%g", Val);
            else
            {
                char Fmt[64];
                sprintf(Fmt, "%%.%df", (int)_Atom->m_Val.m_Float32.m_Precision);
                sprintf(Tmp, Fmt, Val);
            }
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;  
    case TW_TYPE_DOUBLE:
        {
            double Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(double *)_Atom->m_Ptr;
            if( _Atom->m_Val.m_Float64.m_Precision<0 )
                sprintf(Tmp, "%g", Val);
            else
            {
                char Fmt[128];
                sprintf(Fmt, "%%.%dlf", (int)_Atom->m_Val.m_Float64.m_Precision);
                sprintf(Tmp, Fmt, Val);
            }
            *_Str = sdscpy(*_Str, Tmp);
        }
        break;
    // TW_TYPE_STDSTRING case removed along with the type itself.
    default:
        if( IsEnumType(_Atom->m_Type) )
        {
            unsigned int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned int *)_Atom->m_Ptr;

            CEnum *e = &g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE];
            sds Label = CEnum_Find(e, Val);
            if( Label!=NULL )
                *_Str = sdscpy(*_Str, Label);
            else
            {
                sprintf(Tmp, "%u", Val);
                *_Str = sdscpy(*_Str, Tmp);
            }
        }
        else if( IsCSStringType(_Atom->m_Type) )
        {
            char *Val = NULL;
            if( UseGet )
            {
                int n = TW_CSSTRING_SIZE(_Atom->m_Type);
                if( n+32>(int)g_TwMgr->m_CSStringBuffer.count )
                    tw_da_resize(&g_TwMgr->m_CSStringBuffer, (size_t)(n+32));
                Val = g_TwMgr->m_CSStringBuffer.items;
                _Atom->m_GetCallback(Val , _Atom->m_ClientData);
                Val[n] = '\0';
            }
            else
                Val = (char *)_Atom->m_Ptr;
            if( Val!=NULL )
                *_Str = sdscpy(*_Str, Val);
            else
                *_Str = sdscpy(*_Str, "");
        }
        else if( _Atom->m_Type==TW_TYPE_CDSTRING )
        {
            char *Val = NULL;
            if( UseGet )
                _Atom->m_GetCallback(&Val , _Atom->m_ClientData);
            else
                Val = *(char **)_Atom->m_Ptr;
            if( Val!=NULL )
                *_Str = sdscpy(*_Str, Val);
            else
                *_Str = sdscpy(*_Str, "");
        }
        else if( IsCustomType(_Atom->m_Type) ) // _Atom->m_Type>=TW_TYPE_CUSTOM_BASE && _Atom->m_Type<TW_TYPE_CUSTOM_BASE+(int)g_TwMgr->m_Customs.size() )
        {
            *_Str = sdscpy(*_Str, "");
        }
        else
        {
            *_Str = sdscpy(*_Str, "unknown type");
            ((CTwVarAtom *)(_Atom))->m_ReadOnly = true;
        }
    }
    #pragma GCC diagnostic pop
}

//  ---------------------------------------------------------------------------

double CTwVarAtom_ValueToDouble(const CTwVarAtom *_Atom)
{
    if( _Atom->m_Ptr==NULL && _Atom->m_GetCallback==NULL )
        return 0;   // unreachable
    bool UseGet = (_Atom->m_GetCallback!=NULL);
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOLCPP:
        {
            bool Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(bool *)_Atom->m_Ptr;
            if( Val )
                return 1;
            else
                return 0;
        }
        break;
    case TW_TYPE_BOOL8:
        {
            char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(char *)_Atom->m_Ptr;
            if( Val )
                return 1;
            else
                return 0;
        }
        break;
    case TW_TYPE_BOOL16:
        {
            short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(short *)_Atom->m_Ptr;
            if( Val )
                return 1;
            else
                return 0;
        }
        break;
    case TW_TYPE_BOOL32:
        {
            int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(int *)_Atom->m_Ptr;
            if( Val )
                return 1;
            else
                return 0;
        }
        break;
    case TW_TYPE_CHAR:
        {
            unsigned char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned char *)_Atom->m_Ptr;
            return Val;
        }
        break;
    case TW_TYPE_INT8:
        {
            signed char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(signed char *)_Atom->m_Ptr;
            int d = Val;
            return d;
        }
        break;
    case TW_TYPE_UINT8:
        {
            unsigned char Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned char *)_Atom->m_Ptr;
            unsigned int d = Val;
            return d;
        }
        break;
    case TW_TYPE_INT16:
        {
            short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(short *)_Atom->m_Ptr;
            int d = Val;
            return d;
        }
        break;
    case TW_TYPE_UINT16:
        {
            unsigned short Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned short *)_Atom->m_Ptr;
            unsigned int d = Val;
            return d;
        }
        break;
    case TW_TYPE_INT32:
        {
            int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(int *)_Atom->m_Ptr;
            return Val;
        }
        break;
    case TW_TYPE_UINT32:
        {
            unsigned int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned int *)_Atom->m_Ptr;
            return Val;
        }
        break;
    case TW_TYPE_FLOAT:
        {
            float Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(float *)_Atom->m_Ptr;
            return Val;
        }
        break;  
    case TW_TYPE_DOUBLE:
        {
            double Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(double *)_Atom->m_Ptr;
            return Val;
        }
        break;
    default:
        if( IsEnumType(_Atom->m_Type) )
        {
            unsigned int Val = 0;
            if( UseGet )
                _Atom->m_GetCallback(&Val, _Atom->m_ClientData);
            else
                Val = *(unsigned int *)_Atom->m_Ptr;
            return Val;
        }
        else
            return 0; // unknown type
    }
    #pragma GCC diagnostic pop
}

//  ---------------------------------------------------------------------------

void CTwVarAtom_ValueFromDouble(CTwVarAtom *_Atom, double _Val)
{
    if( _Atom->m_Ptr==NULL && _Atom->m_SetCallback==NULL )
        return; // unreachable
    bool UseSet = (_Atom->m_SetCallback!=NULL);
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOLCPP:
        {
            bool Val = (_Val!=0);
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(bool*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_BOOL8:
        {
            char Val = (_Val!=0) ? 1 : 0;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(char*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_BOOL16:
        {
            short Val = (_Val!=0) ? 1 : 0;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(short*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_BOOL32:
        {
            int Val = (_Val!=0) ? 1 : 0;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(int*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_CHAR:
        {
            unsigned char Val = (unsigned char)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(unsigned char*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_INT8:
        {
            signed char Val = (signed char)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(signed char*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_UINT8:
    //case TW_TYPE_ENUM8:
        {
            unsigned char Val = (unsigned char)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(unsigned char*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_INT16:
        {
            short Val = (short)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(short*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_UINT16:
    //case TW_TYPE_ENUM16:
        {
            unsigned short Val = (unsigned short)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(unsigned short*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_INT32:
        {
            int Val = (int)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(int*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_UINT32:
    //case TW_TYPE_ENUM32:
        {
            unsigned int Val = (unsigned int)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(unsigned int*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_FLOAT:
        {
            float Val = (float)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(float*)_Atom->m_Ptr = Val;
        }
        break;
    case TW_TYPE_DOUBLE:
        {
            double Val = (double)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(double*)_Atom->m_Ptr = Val;
        }
        break;
    default:
        if( IsEnumType(_Atom->m_Type) )
        {
            unsigned int Val = (unsigned int)_Val;
            if( UseSet )
                _Atom->m_SetCallback(&Val, _Atom->m_ClientData);
            else
                *(unsigned int*)_Atom->m_Ptr = Val;
        }
    }
    #pragma GCC diagnostic pop
}

//  ---------------------------------------------------------------------------

void CTwVarAtom_MinMaxStepToDouble(const CTwVarAtom *_Atom, double *_Min, double *_Max, double *_Step)
{
    double max = DOUBLE_MAX;
    double min = -DOUBLE_MAX;
    double step = 1;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOLCPP:
    case TW_TYPE_BOOL8:
    case TW_TYPE_BOOL16:
    case TW_TYPE_BOOL32:
        min = 0;
        max = 1;
        step = 1;
        break;
    case TW_TYPE_CHAR:
        min = (double)_Atom->m_Val.m_Char.m_Min;
        max = (double)_Atom->m_Val.m_Char.m_Max;
        step = (double)_Atom->m_Val.m_Char.m_Step;
        break;
    case TW_TYPE_INT8:
        min = (double)_Atom->m_Val.m_Int8.m_Min;
        max = (double)_Atom->m_Val.m_Int8.m_Max;
        step = (double)_Atom->m_Val.m_Int8.m_Step;
        break;
    case TW_TYPE_UINT8:
        min = (double)_Atom->m_Val.m_UInt8.m_Min;
        max = (double)_Atom->m_Val.m_UInt8.m_Max;
        step = (double)_Atom->m_Val.m_UInt8.m_Step;
        break;
    case TW_TYPE_INT16:
        min = (double)_Atom->m_Val.m_Int16.m_Min;
        max = (double)_Atom->m_Val.m_Int16.m_Max;
        step = (double)_Atom->m_Val.m_Int16.m_Step;
        break;
    case TW_TYPE_UINT16:
        min = (double)_Atom->m_Val.m_UInt16.m_Min;
        max = (double)_Atom->m_Val.m_UInt16.m_Max;
        step = (double)_Atom->m_Val.m_UInt16.m_Step;
        break;
    case TW_TYPE_INT32:
        min = (double)_Atom->m_Val.m_Int32.m_Min;
        max = (double)_Atom->m_Val.m_Int32.m_Max;
        step = (double)_Atom->m_Val.m_Int32.m_Step;
        break;
    case TW_TYPE_UINT32:
        min = (double)_Atom->m_Val.m_UInt32.m_Min;
        max = (double)_Atom->m_Val.m_UInt32.m_Max;
        step = (double)_Atom->m_Val.m_UInt32.m_Step;
        break;
    case TW_TYPE_FLOAT:
        min = (double)_Atom->m_Val.m_Float32.m_Min;
        max = (double)_Atom->m_Val.m_Float32.m_Max;
        step = (double)_Atom->m_Val.m_Float32.m_Step;
        break;
    case TW_TYPE_DOUBLE:
        min = _Atom->m_Val.m_Float64.m_Min;
        max = _Atom->m_Val.m_Float64.m_Max;
        step = _Atom->m_Val.m_Float64.m_Step;
        break;
    default:
        {}  // nothing
    }
    #pragma GCC diagnostic pop

    if( _Min!=NULL )
        *_Min = min;
    if( _Max!=NULL )
        *_Max = max;
    if( _Step!=NULL )
        *_Step = step;
}

//  ---------------------------------------------------------------------------

const CTwVar *CTwVarAtom_Find(const CTwVarAtom *_Atom, const char *_Name, CTwVarGroup **_Parent, int *_Index)
{
    if( strcmp(_Name, _Atom->m_Base.m_Name)==0 )
    {
        if( _Parent!=NULL )
            *_Parent = NULL;
        if( _Index!=NULL )
            *_Index = -1;
        return &_Atom->m_Base;
    }
    else
        return NULL;
}

//  ---------------------------------------------------------------------------

enum EVarAttribs
{
    V_LABEL = 1,
    V_HELP,
    V_GROUP,
    V_READONLY,
    V_ORDER,
    V_VISIBLE,
    V_FULL_WIDTH,
    V_ALIGN_RIGHT,
    V_ALIGN_LEFT,
    V_VALUE_ALIGN,
    V_TAB,
    V_ENDTAG
};

int CTwVar_HasCommonAttrib(const char *_Attrib, bool *_HasValue)
{
    *_HasValue = true;
    if( _stricmp(_Attrib, "label")==0 )
        return V_LABEL;
    else if( _stricmp(_Attrib, "help")==0 )
        return V_HELP;
    else if( _stricmp(_Attrib, "group")==0 )
        return V_GROUP;
    else if( _stricmp(_Attrib, "order")==0 )
        return V_ORDER;
    else if( _stricmp(_Attrib, "visible")==0 )
        return V_VISIBLE;
    else if( _stricmp(_Attrib, "readonly")==0 )
        return V_READONLY;
    else if( _stricmp(_Attrib, "full_width")==0 )
        return V_FULL_WIDTH;
    else if( _stricmp(_Attrib, "align_right")==0 )
        return V_ALIGN_RIGHT;
    else if( _stricmp(_Attrib, "align_left")==0 )
        return V_ALIGN_LEFT;
    else if( _stricmp(_Attrib, "valuealign")==0 )
        return V_VALUE_ALIGN;
    else if( _stricmp(_Attrib, "tab")==0 )
        return V_TAB;

    return 0; // not found
}

// Parses a "valuealign" value: default (back to the per-type default), left,
// center or right. Sets the last error and returns false otherwise.
static bool ParseValueAlign(const char *_Value, ETwTextAlign *_Align)
{
    if( _Value==NULL || strlen(_Value)==0 )
    {
        CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
        return false;
    }
    if( _stricmp(_Value, "default")==0 )
        *_Align = TW_ALIGN_AUTO;
    else if( _stricmp(_Value, "left")==0 )
        *_Align = TW_ALIGN_LEFT;
    else if( _stricmp(_Value, "center")==0 )
        *_Align = TW_ALIGN_CENTER;
    else if( _stricmp(_Value, "right")==0 )
        *_Align = TW_ALIGN_RIGHT;
    else
    {
        CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
        return false;
    }
    return true;
}

static const char *const g_ValueAlignNames[] = { "default", "left", "center", "right" };

// Where _Var's value text sits in the value column: its "valuealign" param, or
// by default centred for an enum list and left-aligned for everything else.
static ETwTextAlign CTwVar_ValueAlign(const CTwVar *_Var)
{
    if( _Var->m_ValueAlign!=TW_ALIGN_AUTO )
        return (ETwTextAlign)_Var->m_ValueAlign;
    if( !CTwVar_IsGroup(_Var) && IsEnumType(((const CTwVarAtom *)_Var)->m_Type) )
        return TW_ALIGN_CENTER;
    return TW_ALIGN_LEFT;
}

// Appends blank glyphs exactly _Px pixels wide: whole spaces, then
// one-pixel hair spaces (TwFonts.h) for the rest. All rows of a text object
// are drawn from one fixed x, so aligned text can only be moved by what the
// string itself starts with.
static void TwAppendPaddingPx(sds *_Str, int _Px, const CTexFont *_Font)
{
    int space = _Font->m_CharWidth[(int)' '];
    int hair = _Font->m_CharWidth[TW_CHAR_HAIR_SPACE];
    if( space>0 )
        for( ; _Px>=space; _Px-=space )
            *_Str = sdscatlen(*_Str, " ", 1);
    if( hair>0 )
        for( ; _Px>=hair; _Px-=hair )
            *_Str = sdscatlen(*_Str, TW_STR_HAIR_SPACE, 1);
}

// Appends the padding that puts text _TextPx wide at _Align inside a span
// _SpanPx wide; nothing for left alignment or text that fills the span.
static void TwAppendAlignPadding(sds *_Str, int _SpanPx, int _TextPx, ETwTextAlign _Align, const CTexFont *_Font)
{
    int pad = _SpanPx - _TextPx;
    if( _Align==TW_ALIGN_CENTER )
        pad /= 2;
    else if( _Align!=TW_ALIGN_RIGHT )
        pad = 0;
    TwAppendPaddingPx(_Str, pad, _Font);
}

// _Invert stores the logical negation of the parsed value, for an attribute
// defined as the inverse of the field it shares ("align_left" is stored as
// !m_AlignRight, see CTwVar in TwBar.h).
static int SetBoolAttrib(bool *_Field, const char *_Value, TwBar *_Bar, bool _Invert)
{
    bool NewValue;
    if( _Value==NULL || strlen(_Value)==0 )
    {
        CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
        return 0;
    }
    if( _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
        NewValue = true;
    else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "0")==0 )
        NewValue = false;
    else
    {
        CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
        return 0;
    }
    if( _Invert )
        NewValue = !NewValue;
    if( *_Field!=NewValue )
    {
        *_Field = NewValue;
        CTwBar_NotUpToDate(_Bar);
    }
    return 1;
}

int CTwVar_SetCommonAttrib(CTwVar *_Var, int _AttribID, const char *_Value, TwBar *_Bar, struct CTwVarGroup *_VarParent, int _VarIndex)
{
    switch( _AttribID )
    {
    case V_LABEL:
    case V_HELP:
        if( _Value && strlen(_Value)>0 )
        {
            {
                CTwVarGroup *Parent = NULL;
                CTwVar *ThisVar = (CTwVar *)CTwBar_Find(_Bar, _Var->m_Name, &Parent, NULL);
                if( _Var==ThisVar && Parent!=NULL && Parent->m_StructValuePtr!=NULL )
                {
                    int Idx = Parent->m_StructType-TW_TYPE_STRUCT_BASE;
                    if( Idx>=0 && Idx<(int)g_TwMgr->m_Structs.count )
                    {
                        size_t nl = sdslen(_Var->m_Name);
                        for( size_t im=0; im<g_TwMgr->m_Structs.items[Idx].m_Members.count; ++im )
                        {
                            size_t ml = sdslen(g_TwMgr->m_Structs.items[Idx].m_Members.items[im].m_Name);
                            if( nl>=ml && strcmp(g_TwMgr->m_Structs.items[Idx].m_Members.items[im].m_Name, _Var->m_Name+(nl-ml))==0 )
                            {
                                // TODO: would have to be applied to other vars already created
                                if( _AttribID==V_LABEL )
                                {
                                    CStructMember *m = &g_TwMgr->m_Structs.items[Idx].m_Members.items[im];
                                    m->m_Label = sdscpy(m->m_Label, _Value);
//                                    _Var->m_Label = _Value;
                                }
                                else // V_HELP
                                {
                                    CStructMember *m = &g_TwMgr->m_Structs.items[Idx].m_Members.items[im];
                                    m->m_Help = sdscpy(m->m_Help, _Value);
                                }
                                break;
                            }
                        }
                    }
                }
                else
                {
                    if( _AttribID==V_LABEL )
                        _Var->m_Label = sdscpy(_Var->m_Label, _Value);
                    else // V_HELP
                        _Var->m_Help = sdscpy(_Var->m_Help, _Value);
                }
            }
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case V_GROUP:
        {
            CTwVarGroup *Grp = NULL;
            if( _Value==NULL || strlen(_Value)<=0 )
                Grp = &(_Bar->m_VarRoot);
            else
            {
                CTwVar *v = (CTwVar *)CTwBar_Find(_Bar, _Value, NULL, NULL);
                if( v && !CTwVar_IsGroup(v) )
                {
                    CTwMgr_SetLastError(g_TwMgr, g_ErrNotGroup);
                    return 0;
                }
                Grp = (CTwVarGroup *)v;
                if( Grp==NULL )
                {
                    Grp = CTwVarGroup_New();
                    Grp->m_Base.m_Name = sdscpy(Grp->m_Base.m_Name, _Value);
                    Grp->m_Open = true;
                    Grp->m_SummaryCallback = NULL;
                    Grp->m_SummaryClientData = NULL;
                    Grp->m_StructValuePtr = NULL;
                    Grp->m_Base.m_ColorPtr = &(_Bar->m_ColGrpText);
                    tw_da_append(&_Bar->m_VarRoot.m_Vars, &Grp->m_Base);
                }
            }
            tw_da_append(&Grp->m_Vars, _Var);
            if( _VarParent!=NULL && _VarIndex>=0 )
            {
                tw_da_remove_ordered(&_VarParent->m_Vars, (size_t)_VarIndex);
                if( _VarParent!=&(_Bar->m_VarRoot) && _VarParent->m_Vars.count<=0 )
                    TwRemoveVar(_Bar, _VarParent->m_Base.m_Name);
            }
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
    case V_ORDER:
        // a special case for compatibility with deprecated command 'option=ogl/dx'
        if( CTwVar_IsGroup(_Var) && _Value!=NULL && ((CTwVarGroup *)_Var)->m_SummaryCallback==CColorExt_SummaryCB && ((CTwVarGroup *)_Var)->m_StructValuePtr!=NULL ) // is tw_type_color?
        {
            if( _stricmp(_Value, "ogl")==0 )
            {
                ((CColorExt *)(((CTwVarGroup *)_Var)->m_StructValuePtr))->m_OGL = true;
                return 1;
            }
            else if( _stricmp(_Value, "dx")==0 )
            {
                ((CColorExt *)(((CTwVarGroup *)_Var)->m_StructValuePtr))->m_OGL = false;
                return 1;
            }
        }
        // todo: general 'order' command (no else)
        return 0;
    case V_VISIBLE:
        return SetBoolAttrib(&_Var->m_Visible, _Value, _Bar, false);
    case V_TAB:
        _Var->m_Tab = sdscpy(_Var->m_Tab, _Value!=NULL ? _Value : "");
        CTwBar_NotUpToDate(_Bar);
        return 1;
    case V_READONLY:
        if( _Value==NULL || strlen(_Value)==0 // no value is acceptable (for backward compatibility)
            || _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
        {
            if( !CTwVar_IsReadOnly(_Var) )
            {
                CTwVar_SetReadOnly(_Var, true);
                CTwBar_NotUpToDate(_Bar);
            }
            return 1;
        }
        else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "0")==0 )
        {
            if( CTwVar_IsReadOnly(_Var) )
            {
                CTwVar_SetReadOnly(_Var, false);
                CTwBar_NotUpToDate(_Bar);
            }
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
            return 0;
        }
    case V_FULL_WIDTH:
        return SetBoolAttrib(&_Var->m_FullWidth, _Value, _Bar, false);
    case V_ALIGN_RIGHT:
        return SetBoolAttrib(&_Var->m_AlignRight, _Value, _Bar, false);
    case V_ALIGN_LEFT:
        return SetBoolAttrib(&_Var->m_AlignRight, _Value, _Bar, true);
    case V_VALUE_ALIGN:
    {
        ETwTextAlign Align;
        if( !ParseValueAlign(_Value, &Align) )
            return 0;
        if( _Var->m_ValueAlign!=Align )
        {
            _Var->m_ValueAlign = (unsigned char)Align;
            CTwBar_NotUpToDate(_Bar);
        }
        return 1;
    }
    default:
        CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownAttrib);
        return 0;
    }
}


ERetType CTwVar_GetCommonAttrib(const CTwVar *_Var, int _AttribID, TwBar *_Bar, CTwVarGroup *_VarParent, int _VarIndex, CDoubleArray *outDoubles, sds *outString)
{
    (void)_Bar, (void)_VarIndex;
    outDoubles->count = 0;
    sdsclear(*outString);

    switch( _AttribID )
    {
    case V_LABEL:
        *outString = sdscat(*outString, _Var->m_Label);
        return RET_STRING;
    case V_HELP:
        *outString = sdscat(*outString, _Var->m_Help);
        return RET_STRING;
    case V_GROUP:
        if( _VarParent!=NULL )
            *outString = sdscat(*outString, _VarParent->m_Base.m_Name);
        return RET_STRING;
    case V_VISIBLE:
        tw_da_append(outDoubles, _Var->m_Visible ? 1 : 0);
        return RET_DOUBLE;
    case V_READONLY:
        tw_da_append(outDoubles, CTwVar_IsReadOnly(_Var) ? 1 : 0);
        return RET_DOUBLE;
    case V_FULL_WIDTH:
        tw_da_append(outDoubles, _Var->m_FullWidth ? 1 : 0);
        return RET_DOUBLE;
    case V_ALIGN_RIGHT:
        tw_da_append(outDoubles, _Var->m_AlignRight ? 1 : 0);
        return RET_DOUBLE;
    case V_ALIGN_LEFT:
        tw_da_append(outDoubles, _Var->m_AlignRight ? 0 : 1);
        return RET_DOUBLE;
    case V_VALUE_ALIGN:
    {
        *outString = sdscat(*outString, g_ValueAlignNames[CTwVar_ValueAlign(_Var)]);
        return RET_STRING;
    }
    case V_TAB:
        *outString = sdscat(*outString, _Var->m_Tab);
        return RET_STRING;
    default:
        CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownAttrib);
        return RET_ERROR;
    }
}


//  ---------------------------------------------------------------------------

enum EVarAtomAttribs
{
    VA_KEY_INCR = V_ENDTAG+1,
    VA_KEY_DECR,
    VA_MIN,
    VA_MAX,
    VA_STEP,
    VA_PRECISION,
    VA_HEXA,
    VA_TRUE,
    VA_FALSE,
    VA_ENUM,
    VA_VALUE,
    VA_LINES,
    VA_ROTO_STEPS,
    VA_XRANGE,      // TW_TYPE_PLOTXY only
    VA_YRANGE,      // TW_TYPE_PLOTXY only
    VA_PLOTCOLOR,   // TW_TYPE_PLOTXY only
    VA_COLORALPHA   // TW_TYPE_COLORPICKER only
};

static inline bool IsNumericAtomType(ETwType _Type)
{
    return _Type>=TW_TYPE_CHAR && _Type<=TW_TYPE_DOUBLE;
}

// RotoSlider steps per turn for _Atom: its "rotosteps" if set, otherwise the
// bar's default (m_RotoNbSubdiv), or three turns per range for ranges shorter than a
// third of that, so a small range fits in a third of a turn.
static int CTwBar_RotoStepsFor(const CTwBar *_Bar, const CTwVarAtom *_Atom)
{
    if( _Atom->m_RotoSteps>0 )
        return _Atom->m_RotoSteps;
    int Steps = _Bar->m_RotoNbSubdiv;
    double min=-DOUBLE_MAX, max=DOUBLE_MAX, step=1;
    CTwVarAtom_MinMaxStepToDouble(_Atom, &min, &max, &step);
    if( fabs(step)>0 && min>-DOUBLE_MAX && max<DOUBLE_MAX )
    {
        double dsubdiv = fabs(max-min)/fabs(step)+0.5;
        if( dsubdiv<_Bar->m_RotoNbSubdiv/3 )
            Steps = 3*(int)dsubdiv;
    }
    return Steps;
}

int CTwVarAtom_HasAttrib(const CTwVarAtom *_Atom, const char *_Attrib, bool *_HasValue)
{
    (void)_Atom;
    *_HasValue = true;
    if( _stricmp(_Attrib, "keyincr")==0 || _stricmp(_Attrib, "key")==0 )
        return VA_KEY_INCR;
    else if( _stricmp(_Attrib, "keydecr")==0 )
        return VA_KEY_DECR;
    else if( _stricmp(_Attrib, "min")==0 )
        return VA_MIN;
    else if( _stricmp(_Attrib, "max")==0 )
        return VA_MAX;
    else if( _stricmp(_Attrib, "step")==0 )
        return VA_STEP;
    else if( _stricmp(_Attrib, "precision")==0 )
        return VA_PRECISION;
    else if( _stricmp(_Attrib, "hexa")==0 )
        return VA_HEXA;
    else if( _stricmp(_Attrib, "true")==0 )
        return VA_TRUE;
    else if( _stricmp(_Attrib, "false")==0 )
        return VA_FALSE;
    else if( _stricmp(_Attrib, "enum")==0 )
        return VA_ENUM;
    else if( _stricmp(_Attrib, "value")==0 )
        return VA_VALUE;
    else if( _stricmp(_Attrib, "lines")==0 )
        return VA_LINES;
    else if( _stricmp(_Attrib, "rotosteps")==0 )
        return VA_ROTO_STEPS;
    else if( _stricmp(_Attrib, "xrange")==0 )
        return VA_XRANGE;
    else if( _stricmp(_Attrib, "yrange")==0 )
        return VA_YRANGE;
    else if( _stricmp(_Attrib, "plotcolor")==0 )
        return VA_PLOTCOLOR;
    else if( _stricmp(_Attrib, "coloralpha")==0 )
        return VA_COLORALPHA;

    return CTwVar_HasCommonAttrib(_Attrib, _HasValue);
}

// A "color" or "plotcolor" value: "r g b" (with _DefaultAlpha) or "a r g b", each 0-255.
static bool ParseColorParam(const char *_Value, int _DefaultAlpha, color32 *_Out)
{
    int v[4];
    int n = sscanf(_Value, "%d%d%d%d", &v[0], &v[1], &v[2], &v[3]);
    if( n!=3 && n!=4 )
        return false;
    for( int i=0; i<n; ++i )
        if( v[i]<0 || v[i]>255 )
            return false;
    *_Out = (n==3) ? Color32FromARGBi(_DefaultAlpha, v[0], v[1], v[2]) : Color32FromARGBi(v[0], v[1], v[2], v[3]);
    return true;
}

int CTwVarAtom_SetAttrib(CTwVarAtom *_Atom, int _AttribID, const char *_Value, TwBar *_Bar, struct CTwVarGroup *_VarParent, int _VarIndex)
{
    switch( _AttribID )
    {
    case VA_KEY_INCR:
        {
            int Key = 0;
            int Mod = 0;
            if( TwGetKeyCode(&Key, &Mod, _Value) )
            {
                _Atom->m_KeyIncr[0] = Key;
                _Atom->m_KeyIncr[1] = Mod;
                return 1;
            }
            else
                return 0;
        }
    case VA_KEY_DECR:
        {
            int Key = 0;
            int Mod = 0;
            if( TwGetKeyCode(&Key, &Mod, _Value) )
            {
                _Atom->m_KeyDecr[0] = Key;
                _Atom->m_KeyDecr[1] = Mod;
                return 1;
            }
            else
                return 0;
        }
    case VA_TRUE:
        if( (_Atom->m_Type==TW_TYPE_BOOL8 || _Atom->m_Type==TW_TYPE_BOOL16 || _Atom->m_Type==TW_TYPE_BOOL32 || _Atom->m_Type==TW_TYPE_BOOLCPP) && _Value!=NULL )
        {
            if( _Atom->m_Val.m_Bool.m_FreeTrueString && _Atom->m_Val.m_Bool.m_TrueString!=NULL )
                free(_Atom->m_Val.m_Bool.m_TrueString);
            _Atom->m_Val.m_Bool.m_TrueString = _strdup(_Value);
            _Atom->m_Val.m_Bool.m_FreeTrueString = true;
            return 1;
        }
        else
            return 0;
    case VA_FALSE:
        if( (_Atom->m_Type==TW_TYPE_BOOL8 || _Atom->m_Type==TW_TYPE_BOOL16 || _Atom->m_Type==TW_TYPE_BOOL32 || _Atom->m_Type==TW_TYPE_BOOLCPP) && _Value!=NULL )
        {
            if( _Atom->m_Val.m_Bool.m_FreeFalseString && _Atom->m_Val.m_Bool.m_FalseString!=NULL )
                free(_Atom->m_Val.m_Bool.m_FalseString);
            _Atom->m_Val.m_Bool.m_FalseString = _strdup(_Value);
            _Atom->m_Val.m_Bool.m_FreeFalseString = true;
            return 1;
        }
        else
            return 0;
    case VA_MIN:
    case VA_MAX:
    case VA_STEP:
        if( _Value && strlen(_Value)>0 )
        {
            void *Ptr = NULL;
            const char *Fmt = NULL;
            int d = 0;
            unsigned int u = 0;
            int Num = (_AttribID==VA_STEP) ? 2 : ((_AttribID==VA_MAX) ? 1 : 0);
            switch( _Atom->m_Type )
            {
            case TW_TYPE_CHAR:
                //Ptr = (&_Atom->m_Val.m_Char.m_Min) + Num;
                //Fmt = "%c";
                Ptr = &u;
                Fmt = "%u";
                break;
            case TW_TYPE_INT16:
                Ptr = (&_Atom->m_Val.m_Int16.m_Min) + Num;
                Fmt = "%hd";
                break;
            case TW_TYPE_INT32:
                Ptr = (&_Atom->m_Val.m_Int32.m_Min) + Num;
                Fmt = "%d";
                break;
            case TW_TYPE_UINT16:
                Ptr = (&_Atom->m_Val.m_UInt16.m_Min) + Num;
                Fmt = "%hu";
                break;
            case TW_TYPE_UINT32:
                Ptr = (&_Atom->m_Val.m_UInt32.m_Min) + Num;
                Fmt = "%u";
                break;
            case TW_TYPE_FLOAT:
                Ptr = (&_Atom->m_Val.m_Float32.m_Min) + Num;
                Fmt = "%f";
                break;
            case TW_TYPE_DOUBLE:
                Ptr = (&_Atom->m_Val.m_Float64.m_Min) + Num;
                Fmt = "%lf";
                break;
            case TW_TYPE_INT8:
                Ptr = &d;
                Fmt = "%d";
                break;
            case TW_TYPE_UINT8:
                Ptr = &u;
                Fmt = "%u";
                break;
            default:
                CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
                return 0;
            }

            if( Fmt!=NULL && Ptr!=NULL && sscanf(_Value, Fmt, Ptr)==1 )
            {
                if( _Atom->m_Type==TW_TYPE_CHAR )
                    *((&_Atom->m_Val.m_Char.m_Min)+Num) = (unsigned char)(u);
                else if( _Atom->m_Type==TW_TYPE_INT8 )
                    *((&_Atom->m_Val.m_Int8.m_Min)+Num) = (signed char)(d);
                else if( _Atom->m_Type==TW_TYPE_UINT8 )
                    *((&_Atom->m_Val.m_UInt8.m_Min)+Num) = (unsigned char)(u);

                // set precision
                if( _AttribID==VA_STEP && ((_Atom->m_Type==TW_TYPE_FLOAT && _Atom->m_Val.m_Float32.m_Precision<0) || (_Atom->m_Type==TW_TYPE_DOUBLE && _Atom->m_Val.m_Float64.m_Precision<0)) )
                {
                    double Step = fabs( (_Atom->m_Type==TW_TYPE_FLOAT) ? _Atom->m_Val.m_Float32.m_Step : _Atom->m_Val.m_Float64.m_Step );
                    signed char *Precision = (_Atom->m_Type==TW_TYPE_FLOAT) ? &_Atom->m_Val.m_Float32.m_Precision : &_Atom->m_Val.m_Float64.m_Precision;
                    const double K_EPS = 1.0 - 1.0e-6;
                    if( Step>=1 )
                        *Precision = 0;
                    else if( Step>=0.1*K_EPS )
                        *Precision = 1;
                    else if( Step>=0.01*K_EPS )
                        *Precision = 2;
                    else if( Step>=0.001*K_EPS )
                        *Precision = 3;
                    else if( Step>=0.0001*K_EPS )
                        *Precision = 4;
                    else if( Step>=0.00001*K_EPS )
                        *Precision = 5;
                    else if( Step>=0.000001*K_EPS )
                        *Precision = 6;
                    else if( Step>=0.0000001*K_EPS )
                        *Precision = 7;
                    else if( Step>=0.00000001*K_EPS )
                        *Precision = 8;
                    else if( Step>=0.000000001*K_EPS )
                        *Precision = 9;
                    else if( Step>=0.0000000001*K_EPS )
                        *Precision = 10;
                    else if( Step>=0.00000000001*K_EPS )
                        *Precision = 11;
                    else if( Step>=0.000000000001*K_EPS )
                        *Precision = 12;
                    else
                        *Precision = -1;
                }

                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case VA_PRECISION:
        if( _Value && strlen(_Value)>0 )
        {
            int Precision = 0;
            if( sscanf(_Value, "%d", &Precision)==1 && Precision>=-1 && Precision<=12 )
            {
                if( _Atom->m_Type==TW_TYPE_FLOAT )
                    _Atom->m_Val.m_Float32.m_Precision = (signed char)Precision;
                else if ( _Atom->m_Type==TW_TYPE_DOUBLE )
                    _Atom->m_Val.m_Float64.m_Precision = (signed char)Precision;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case VA_HEXA:
        {
            bool hexa = false;
            if( _Value==NULL || strlen(_Value)==0 // no value is acceptable (for backward compatibility)
                || _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
                hexa = true;

            switch( _Atom->m_Type )
            {
            case TW_TYPE_CHAR:
                _Atom->m_Val.m_Char.m_Hexa = hexa;
                return 1;
            case TW_TYPE_INT8:
                _Atom->m_Val.m_Int8.m_Hexa = hexa;
                return 1;
            case TW_TYPE_INT16:
                _Atom->m_Val.m_Int16.m_Hexa = hexa;
                return 1;
            case TW_TYPE_INT32:
                _Atom->m_Val.m_Int32.m_Hexa = hexa;
                return 1;
            case TW_TYPE_UINT8:
                _Atom->m_Val.m_UInt8.m_Hexa = hexa;
                return 1;
            case TW_TYPE_UINT16:
                _Atom->m_Val.m_UInt16.m_Hexa = hexa;
                return 1;
            case TW_TYPE_UINT32:
                _Atom->m_Val.m_UInt32.m_Hexa = hexa;
                return 1;
            default:
                return 0;
            }
        }
    case VA_ENUM:
        if( _Value && strlen(_Value)>0 && IsEnumType(_Atom->m_Type) )
        {
            const char *s = _Value;
            int n = 0, i = 0;
            unsigned int u;
            bool Cont;
            CEnum_Clear(&g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE]); // anyway reset entries
            do
            {
                Cont = false;
                i = 0;
                char Sep;
                n = sscanf(s, "%u %c%n", &u, &Sep, &i);
                if( n==2 && i>0 && ( Sep=='<' || Sep=='{' || Sep=='[' || Sep=='(' ) )
                {
                    if( Sep=='<' )  // Change to closing separator
                        Sep = '>';
                    else if( Sep=='{' )
                        Sep = '}';
                    else if( Sep=='[' )
                        Sep = ']';
                    else if( Sep=='(' )
                        Sep = ')';
                    s += i;
                    i = 0;
                    while( s[i]!=Sep && s[i]!=0 )
                        ++i;
                    if( s[i]==Sep )
                    {
                        // CEnum_InsertOrReplaceLen already overwrites the
                        // label if u is already present (was: insert, then
                        // erase+reinsert on collision).
                        if( i>0 )
                            CEnum_InsertOrReplaceLen(&g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE], u, s, (size_t)i);
                        else
                            CEnum_InsertOrReplace(&g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE], u, "");

                        s += i+1;
                        i = 0;
                        n = sscanf(s, " ,%n", &i);
                        if( n==0 && i>=1 )
                        {
                            s += i;
                            Cont = true;
                        }
                    }
                    else
                    {
                        CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                        return 0;
                    }
                }
                else
                {
                    CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                    return 0;
                }
            } while( Cont );
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        break;
    case VA_VALUE:
        if( _Value!=NULL && strlen(_Value)>0 ) // do not check ReadOnly here.
        {
            if( !( _Atom->m_Type==TW_TYPE_BUTTON || IsCustomType(_Atom->m_Type) ) ) // || (_Atom->m_Type>=TW_TYPE_CUSTOM_BASE && _Atom->m_Type<TW_TYPE_CUSTOM_BASE+(int)g_TwMgr->m_Customs.size()) ) )
            {
                if( _Atom->m_Type==TW_TYPE_CDSTRING )
                {
                    if( _Atom->m_SetCallback!=NULL )
                    {
                        _Atom->m_SetCallback(&_Value, _Atom->m_ClientData);
                        if( g_TwMgr!=NULL ) // Mgr might have been destroyed by the client inside a callback call
                            CTwBar_NotUpToDate(_Bar);
                        return 1;
                    }
                    else
                    {
                        char **StringPtr = (char **)_Atom->m_Ptr;
                        if( StringPtr!=NULL && g_TwMgr->m_CopyCDStringToClient!=NULL )
                        {
                            g_TwMgr->m_CopyCDStringToClient(StringPtr, _Value);
                            CTwBar_NotUpToDate(_Bar);
                            return 1;
                        }
                    }
                }
                else if( IsCSStringType(_Atom->m_Type) )
                {
                    int n = TW_CSSTRING_SIZE(_Atom->m_Type);
                    if( n>0 )
                    {
                        sds str = sdsnew(_Value);
                        if( (int)sdslen(str)>n-1 )
                            sdsrange(str, 0, n-2);
                        if( _Atom->m_SetCallback!=NULL )
                        {
                            _Atom->m_SetCallback(str, _Atom->m_ClientData);
                            sdsfree(str);
                            if( g_TwMgr!=NULL ) // Mgr might have been destroyed by the client inside a callback call
                                CTwBar_NotUpToDate(_Bar);
                            return 1;
                        }
                        else if( _Atom->m_Ptr!=NULL )
                        {
                            if( n>1 )
                                strncpy((char *)_Atom->m_Ptr, str, n-1);
                            ((char *)_Atom->m_Ptr)[n-1] = '\0';
                            sdsfree(str);
                            CTwBar_NotUpToDate(_Bar);
                            return 1;
                        }
                        else
                            sdsfree(str);
                    }
                }
                else
                {
                    double dbl;
                    if( sscanf(_Value, "%lf", &dbl)==1 )
                    {
                        CTwVarAtom_ValueFromDouble(_Atom, dbl);
                        if( g_TwMgr!=NULL ) // Mgr might have been destroyed by the client inside a callback call
                            CTwBar_NotUpToDate(_Bar);
                        return 1;
                    }
                }
            }
        }
        return 0;
    case VA_LINES:
        if( _Value==NULL || strlen(_Value)==0 )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        else if( _Atom->m_Type==TW_TYPE_PLOTXY )
        {
            int NbLines = 0;
            char Extra;
            if( sscanf(_Value, "%d%c", &NbLines, &Extra)!=1 || NbLines<TW_PLOT_MIN_LINES )
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            _Atom->m_Val.m_Plot.m_NbLines = NbLines;
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else if( _Atom->m_Type!=TW_TYPE_CDSTRING && !IsCSStringType(_Atom->m_Type) )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
            return 0;
        }
        else
        {
            int NbLines = 0;
            if( sscanf(_Value, "%d", &NbLines)!=1 || NbLines<2 )
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            _Atom->m_Val.m_Multiline.m_NbLines = NbLines;
            _Atom->m_Val.m_Multiline.m_FirstTextLine = 0;
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
    case VA_ROTO_STEPS:
        if( _Value==NULL || strlen(_Value)==0 )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        else if( !IsNumericAtomType(_Atom->m_Type) )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
            return 0;
        }
        else
        {
            int Steps = 0;
            char Extra;
            if( sscanf(_Value, "%d%c", &Steps, &Extra)!=1 || Steps<0 )   // 0: automatic again
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            _Atom->m_RotoSteps = Steps;
            return 1;
        }
    case VA_XRANGE:
    case VA_YRANGE:
        if( _Value==NULL || strlen(_Value)==0 )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        else if( _Atom->m_Type!=TW_TYPE_PLOTXY )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
            return 0;
        }
        else
        {
            int Axis = (_AttribID==VA_XRANGE) ? TW_PLOT_X : TW_PLOT_Y;
            struct CTwPlotVal *Plot = &_Atom->m_Val.m_Plot;
            double Lo = 0, Hi = 0;
            char Extra;
            if( _stricmp(_Value, "auto")==0 )   // back to following the data, without limits
            {
                Plot->m_Limit[Axis][0] = -INFINITY;
                Plot->m_Limit[Axis][1] = INFINITY;
                Plot->m_Auto[Axis] = true;
                return 1;
            }
            if( sscanf(_Value, "%lf %lf %c", &Lo, &Hi, &Extra)!=2 || !isfinite(Lo) || !isfinite(Hi) || !(Lo<Hi) )
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            Plot->m_Limit[Axis][0] = Plot->m_View[Axis][0] = Lo;
            Plot->m_Limit[Axis][1] = Plot->m_View[Axis][1] = Hi;
            Plot->m_Auto[Axis] = true;
            return 1;
        }
    case VA_PLOTCOLOR:
        if( _Value==NULL || strlen(_Value)==0 )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        else if( _Atom->m_Type!=TW_TYPE_PLOTXY )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
            return 0;
        }
        else
        {
            if( !ParseColorParam(_Value, 255, &_Atom->m_Val.m_Plot.m_Color) )
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            return 1;
        }
    case VA_COLORALPHA:
        if( _Atom->m_Type!=TW_TYPE_COLORPICKER )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownType);
            return 0;
        }
        else if( _Value==NULL || strlen(_Value)==0 || _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
            _Atom->m_Val.m_Picker.m_HasAlpha = true;
        else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "0")==0 )
            _Atom->m_Val.m_Picker.m_HasAlpha = false;
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
            return 0;
        }
        CTwBar_NotUpToDate(_Bar);
        return 1;
    default:
        return CTwVar_SetCommonAttrib(&_Atom->m_Base, _AttribID, _Value, _Bar, _VarParent, _VarIndex);
    }
}

ERetType CTwVarAtom_GetAttrib(const CTwVarAtom *_Atom, int _AttribID, TwBar *_Bar, CTwVarGroup *_VarParent, int _VarIndex, CDoubleArray *outDoubles, sds *outString)
{
    outDoubles->count = 0;
    sdsclear(*outString);
    int num = 0;

    switch( _AttribID )
    {
    case VA_KEY_INCR:
        {
            sds str = sdsempty();
            if( TwGetKeyString(&str, _Atom->m_KeyIncr[0], _Atom->m_KeyIncr[1]) )
                *outString = sdscat(*outString, str);
            sdsfree(str);
        }
        return RET_STRING;
    case VA_KEY_DECR:
        {
            sds str = sdsempty();
            if( TwGetKeyString(&str, _Atom->m_KeyDecr[0], _Atom->m_KeyDecr[1]) )
                *outString = sdscat(*outString, str);
            sdsfree(str);
        }
        return RET_STRING;
    case VA_TRUE:
        if( _Atom->m_Type==TW_TYPE_BOOL8 || _Atom->m_Type==TW_TYPE_BOOL16 || _Atom->m_Type==TW_TYPE_BOOL32 || _Atom->m_Type==TW_TYPE_BOOLCPP )
        {
            *outString = sdscat(*outString, _Atom->m_Val.m_Bool.m_TrueString);
            return RET_STRING;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_FALSE:
        if( _Atom->m_Type==TW_TYPE_BOOL8 || _Atom->m_Type==TW_TYPE_BOOL16 || _Atom->m_Type==TW_TYPE_BOOL32 || _Atom->m_Type==TW_TYPE_BOOLCPP )
        {
            *outString = sdscat(*outString, _Atom->m_Val.m_Bool.m_FalseString);
            return RET_STRING;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_MIN:
    case VA_MAX:
    case VA_STEP:
        num = (_AttribID==VA_STEP) ? 2 : ((_AttribID==VA_MAX) ? 1 : 0);
        switch( _Atom->m_Type )
        {
        case TW_TYPE_CHAR:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Char.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_INT8:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Int8.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_UINT8:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_UInt8.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_INT16:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Int16.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_INT32:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Int32.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_UINT16:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_UInt16.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_UINT32:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_UInt32.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_FLOAT:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Float32.m_Min) + num) );
            return RET_DOUBLE;
        case TW_TYPE_DOUBLE:
            tw_da_append(outDoubles,  *((&_Atom->m_Val.m_Float64.m_Min) + num) );
            return RET_DOUBLE;
        default:
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_PRECISION:
        if( _Atom->m_Type==TW_TYPE_FLOAT )
        {
            tw_da_append(outDoubles,  _Atom->m_Val.m_Float32.m_Precision );
            return RET_DOUBLE;
        }
        else if ( _Atom->m_Type==TW_TYPE_DOUBLE )
        {
            tw_da_append(outDoubles,  _Atom->m_Val.m_Float64.m_Precision );
            return RET_DOUBLE;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_HEXA:
        switch( _Atom->m_Type )
        {
        case TW_TYPE_CHAR:
            tw_da_append(outDoubles,  _Atom->m_Val.m_Char.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_INT8:
            tw_da_append(outDoubles,  _Atom->m_Val.m_Int8.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_INT16:
            tw_da_append(outDoubles,  _Atom->m_Val.m_Int16.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_INT32:
            tw_da_append(outDoubles,  _Atom->m_Val.m_Int32.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_UINT8:
            tw_da_append(outDoubles,  _Atom->m_Val.m_UInt8.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_UINT16:
            tw_da_append(outDoubles,  _Atom->m_Val.m_UInt16.m_Hexa );
            return RET_DOUBLE;
        case TW_TYPE_UINT32:
            tw_da_append(outDoubles,  _Atom->m_Val.m_UInt32.m_Hexa );
            return RET_DOUBLE;
        default:
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_ENUM:
        if( IsEnumType(_Atom->m_Type) )
        {
            CEnum *e = &g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE];
            for( size_t k=0; k<e->m_Entries.count; ++k )
            {
                unsigned int Value = e->m_Entries.items[k].Value;
                sds Label = e->m_Entries.items[k].Label;
                if( k>0 )
                    *outString = sdscat(*outString, ",");
                *outString = sdscatprintf(*outString, "%u ", Value);
                if( strpbrk(Label, "{}")==NULL )
                    *outString = sdscatprintf(*outString, "{%s}", Label);
                else if ( strpbrk(Label, "<>")==NULL )
                    *outString = sdscatprintf(*outString, "<%s>", Label);
                else if ( strpbrk(Label, "()")==NULL )
                    *outString = sdscatprintf(*outString, "(%s)", Label);
                else if ( strpbrk(Label, "[]")==NULL )
                    *outString = sdscatprintf(*outString, "[%s]", Label);
                else
                    *outString = sdscatprintf(*outString, "{%s}", Label); // should not occured (use braces)
            }
            return RET_STRING;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VA_VALUE:
        if( !( _Atom->m_Type==TW_TYPE_BUTTON || IsCustomType(_Atom->m_Type) ) ) // || (_Atom->m_Type>=TW_TYPE_CUSTOM_BASE && _Atom->m_Type<TW_TYPE_CUSTOM_BASE+(int)g_TwMgr->m_Customs.size()) ) )
        {
            if( _Atom->m_Type==TW_TYPE_CDSTRING || IsCSStringType(_Atom->m_Type) )
            {
                sds str = sdsempty();
                CTwVarAtom_ValueToString(_Atom, &str);
                *outString = sdscat(*outString, str);
                sdsfree(str);
                return RET_STRING;
            }
            else
            {
                tw_da_append(outDoubles,  CTwVarAtom_ValueToDouble(_Atom) );
                return RET_DOUBLE;
            }
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VA_LINES:
        if( _Atom->m_Type==TW_TYPE_PLOTXY )
        {
            tw_da_append(outDoubles,  _Atom->m_Val.m_Plot.m_NbLines );
            return RET_DOUBLE;
        }
        else if( _Atom->m_Type==TW_TYPE_CDSTRING || IsCSStringType(_Atom->m_Type) )
        {
            tw_da_append(outDoubles,  _Atom->m_Val.m_Multiline.m_NbLines );
            return RET_DOUBLE;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
            return RET_ERROR;
        }
    case VA_ROTO_STEPS:
        if( IsNumericAtomType(_Atom->m_Type) && _Bar!=NULL )
        {
            // The steps actually used: automatic ones depend on min/max/step.
            tw_da_append(outDoubles, CTwBar_RotoStepsFor((const CTwBar *)_Bar, _Atom));
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VA_XRANGE:
    case VA_YRANGE:
        if( _Atom->m_Type==TW_TYPE_PLOTXY )
        {
            // The range shown now, whether autoscaled, panned or zoomed.
            int Axis = (_AttribID==VA_XRANGE) ? TW_PLOT_X : TW_PLOT_Y;
            tw_da_append(outDoubles, _Atom->m_Val.m_Plot.m_View[Axis][0]);
            tw_da_append(outDoubles, _Atom->m_Val.m_Plot.m_View[Axis][1]);
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VA_PLOTCOLOR:
        if( _Atom->m_Type==TW_TYPE_PLOTXY )
        {
            int a = 0, r = 0, g = 0, b = 0;
            Color32ToARGBi(_Atom->m_Val.m_Plot.m_Color, &a, &r, &g, &b);
            tw_da_append(outDoubles, r);
            tw_da_append(outDoubles, g);
            tw_da_append(outDoubles, b);
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VA_COLORALPHA:
        if( _Atom->m_Type==TW_TYPE_COLORPICKER )
        {
            tw_da_append(outDoubles, _Atom->m_Val.m_Picker.m_HasAlpha ? 1 : 0);
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    default:
        return CTwVar_GetCommonAttrib(&_Atom->m_Base, _AttribID, _Bar, _VarParent, _VarIndex, outDoubles, outString);
    }
}

//  ---------------------------------------------------------------------------

void CTwVarAtom_Increment(CTwVarAtom *_Atom, int _Step)
{
    if( _Step==0 )
        return;
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOL8:
        {
            char v = false;
            if( _Atom->m_Ptr!=NULL )
                v = *((char *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            if( v )
                v = false;
            else
                v = true;
            if( _Atom->m_Ptr!=NULL )
                *((char *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_BOOL16:
        {
            short v = false;
            if( _Atom->m_Ptr!=NULL )
                v = *((short *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            if( v )
                v = false;
            else
                v = true;
            if( _Atom->m_Ptr!=NULL )
                *((short *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_BOOL32:
        {
            int v = false;
            if( _Atom->m_Ptr!=NULL )
                v = *((int *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            if( v )
                v = false;
            else
                v = true;
            if( _Atom->m_Ptr!=NULL )
                *((int *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_BOOLCPP:
        {
            bool v = false;
            if( _Atom->m_Ptr!=NULL )
                v = *((bool *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            if( v )
                v = false;
            else
                v = true;
            if( _Atom->m_Ptr!=NULL )
                *((bool *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_CHAR:
        {
            unsigned char v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((unsigned char *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            int iv = _Step*(int)_Atom->m_Val.m_Char.m_Step + (int)v;
            if( iv<_Atom->m_Val.m_Char.m_Min )
                iv = _Atom->m_Val.m_Char.m_Min;
            if( iv>_Atom->m_Val.m_Char.m_Max )
                iv = _Atom->m_Val.m_Char.m_Max;
            if( iv<0 )
                iv = 0;
            else if( iv>0xff )
                iv = 0xff;
            v = (unsigned char)iv;
            if( _Atom->m_Ptr!=NULL )
                *((unsigned char *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_INT8:
        {
            signed char v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((signed char *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            int iv = _Step*(int)_Atom->m_Val.m_Int8.m_Step + (int)v;
            if( iv<_Atom->m_Val.m_Int8.m_Min )
                iv = _Atom->m_Val.m_Int8.m_Min;
            if( iv>_Atom->m_Val.m_Int8.m_Max )
                iv = _Atom->m_Val.m_Int8.m_Max;
            v = (signed char)iv;
            if( _Atom->m_Ptr!=NULL )
                *((signed char *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_UINT8:
        {
            unsigned char v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((unsigned char *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            int iv = _Step*(int)_Atom->m_Val.m_UInt8.m_Step + (int)v;
            if( iv<_Atom->m_Val.m_UInt8.m_Min )
                iv = _Atom->m_Val.m_UInt8.m_Min;
            if( iv>_Atom->m_Val.m_UInt8.m_Max )
                iv = _Atom->m_Val.m_UInt8.m_Max;
            if( iv<0 )
                iv = 0;
            else if( iv>0xff )
                iv = 0xff;
            v = (unsigned char)iv;
            if( _Atom->m_Ptr!=NULL )
                *((unsigned char *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_INT16:
        {
            short v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((short *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            int iv = _Step*(int)_Atom->m_Val.m_Int16.m_Step + (int)v;
            if( iv<_Atom->m_Val.m_Int16.m_Min )
                iv = _Atom->m_Val.m_Int16.m_Min;
            if( iv>_Atom->m_Val.m_Int16.m_Max )
                iv = _Atom->m_Val.m_Int16.m_Max;
            v = (short)iv;
            if( _Atom->m_Ptr!=NULL )
                *((short *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_UINT16:
        {
            unsigned short v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((unsigned short *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            int iv = _Step*(int)_Atom->m_Val.m_UInt16.m_Step + (int)v;
            if( iv<_Atom->m_Val.m_UInt16.m_Min )
                iv = _Atom->m_Val.m_UInt16.m_Min;
            if( iv>_Atom->m_Val.m_UInt16.m_Max )
                iv = _Atom->m_Val.m_UInt16.m_Max;
            if( iv<0 )
                iv = 0;
            else if( iv>0xffff )
                iv = 0xffff;
            v = (unsigned short)iv;
            if( _Atom->m_Ptr!=NULL )
                *((unsigned short *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_INT32:
        {
            int v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((int *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            double dv = (double)_Step*(double)_Atom->m_Val.m_Int32.m_Step + (double)v;
            if( dv>(double)0x7fffffff )
                v = 0x7fffffff;
            else if( dv<(double)(-0x7fffffff-1) )
                v = -0x7fffffff-1;
            else
                v = _Step*_Atom->m_Val.m_Int32.m_Step + v;
            if( v<_Atom->m_Val.m_Int32.m_Min )
                v = _Atom->m_Val.m_Int32.m_Min;
            if( v>_Atom->m_Val.m_Int32.m_Max )
                v = _Atom->m_Val.m_Int32.m_Max;
            if( _Atom->m_Ptr!=NULL )
                *((int *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_UINT32:
        {
            unsigned int v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((unsigned int *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            double dv = (double)_Step*(double)_Atom->m_Val.m_UInt32.m_Step + (double)v;
            if( dv>(double)0xffffffff )
                v = 0xffffffff;
            else if( dv<0 )
                v = 0;
            else
                v = _Step*_Atom->m_Val.m_UInt32.m_Step + v;
            if( v<_Atom->m_Val.m_UInt32.m_Min )
                v = _Atom->m_Val.m_UInt32.m_Min;
            if( v>_Atom->m_Val.m_UInt32.m_Max )
                v = _Atom->m_Val.m_UInt32.m_Max;
            if( _Atom->m_Ptr!=NULL )
                *((unsigned int *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_FLOAT:
        {
            float v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((float *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            v += _Step*_Atom->m_Val.m_Float32.m_Step;
            if( v<_Atom->m_Val.m_Float32.m_Min )
                v = _Atom->m_Val.m_Float32.m_Min;
            if( v>_Atom->m_Val.m_Float32.m_Max )
                v = _Atom->m_Val.m_Float32.m_Max;
            if( _Atom->m_Ptr!=NULL )
                *((float *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    case TW_TYPE_DOUBLE:
        {
            double v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((double *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            v += _Step*_Atom->m_Val.m_Float64.m_Step;
            if( v<_Atom->m_Val.m_Float64.m_Min )
                v = _Atom->m_Val.m_Float64.m_Min;
            if( v>_Atom->m_Val.m_Float64.m_Max )
                v = _Atom->m_Val.m_Float64.m_Max;
            if( _Atom->m_Ptr!=NULL )
                *((double *)_Atom->m_Ptr) = v;
            else if( _Atom->m_SetCallback!=NULL )
                _Atom->m_SetCallback(&v, _Atom->m_ClientData);
        }
        break;
    default:
        if( _Atom->m_Type==TW_TYPE_BUTTON )
        {
            if( _Atom->m_Val.m_Button.m_Callback!=NULL )
            {
                _Atom->m_Val.m_Button.m_Callback(_Atom->m_ClientData);
                if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                    return;
            }
        }
        else if( IsEnumType(_Atom->m_Type) )
        {
            assert(_Step==1 || _Step==-1);
            unsigned int v = 0;
            if( _Atom->m_Ptr!=NULL )
                v = *((unsigned int *)_Atom->m_Ptr);
            else if( _Atom->m_GetCallback!=NULL )
                _Atom->m_GetCallback(&v, _Atom->m_ClientData);
            CEnum *e = &g_TwMgr->m_Enums.items[_Atom->m_Type-TW_TYPE_ENUM_BASE];
            size_t n = e->m_Entries.count;
            size_t idx = n; // sentinel meaning "not found" (was It==end())
            for( size_t k=0; k<n; ++k )
                if( e->m_Entries.items[k].Value==v )
                {
                    idx = k;
                    break;
                }
            if( idx==n )
            {
                if( n>0 )
                    idx = 0; // was It=begin(); stays ==n (==end()) when n==0, since begin()==end() then
            }
            else if( _Step==1 )
            {
                ++idx;
                if( idx==n )
                    idx = 0;
            }
            else if( _Step==-1 )
                idx = (idx==0) ? n-1 : idx-1;
            if( idx<n ) // was It!=end()
            {
                v = e->m_Entries.items[idx].Value;
                if( _Atom->m_Ptr!=NULL )
                    *((unsigned int *)_Atom->m_Ptr) = v;
                else if( _Atom->m_SetCallback!=NULL )
                    _Atom->m_SetCallback(&v, _Atom->m_ClientData);
            }
        }
        else
            fprintf(stderr, "CTwVarAtom_Increment : unknown or unimplemented type\n");
    }
    #pragma GCC diagnostic pop
}

//  ---------------------------------------------------------------------------

void CTwVarAtom_SetDefaults(CTwVarAtom *_Atom)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Atom->m_Type )
    {
    case TW_TYPE_BOOL8:
    case TW_TYPE_BOOL16:
    case TW_TYPE_BOOL32:
    case TW_TYPE_BOOLCPP:
        _Atom->m_NoSlider = true;
        break;
    case TW_TYPE_CHAR:
        _Atom->m_Val.m_Char.m_Max = 0xff;
        _Atom->m_Val.m_Char.m_Min = 0;
        _Atom->m_Val.m_Char.m_Step = 1;
        _Atom->m_Val.m_Char.m_Precision = -1;
        _Atom->m_Val.m_Char.m_Hexa = false;
        break;
    case TW_TYPE_INT8:
        _Atom->m_Val.m_Int8.m_Max = 0x7f;
        _Atom->m_Val.m_Int8.m_Min = -_Atom->m_Val.m_Int8.m_Max-1;
        _Atom->m_Val.m_Int8.m_Step = 1;
        _Atom->m_Val.m_Int8.m_Precision = -1;
        _Atom->m_Val.m_Int8.m_Hexa = false;
        break;
    case TW_TYPE_UINT8:
        _Atom->m_Val.m_UInt8.m_Max = 0xff;
        _Atom->m_Val.m_UInt8.m_Min = 0;
        _Atom->m_Val.m_UInt8.m_Step = 1;
        _Atom->m_Val.m_UInt8.m_Precision = -1;
        _Atom->m_Val.m_UInt8.m_Hexa = false;
        break;
    case TW_TYPE_INT16:
        _Atom->m_Val.m_Int16.m_Max = 0x7fff;
        _Atom->m_Val.m_Int16.m_Min = -_Atom->m_Val.m_Int16.m_Max-1;
        _Atom->m_Val.m_Int16.m_Step = 1;
        _Atom->m_Val.m_Int16.m_Precision = -1;
        _Atom->m_Val.m_Int16.m_Hexa = false;
        break;
    case TW_TYPE_UINT16:
        _Atom->m_Val.m_UInt16.m_Max = 0xffff;
        _Atom->m_Val.m_UInt16.m_Min = 0;
        _Atom->m_Val.m_UInt16.m_Step = 1;
        _Atom->m_Val.m_UInt16.m_Precision = -1;
        _Atom->m_Val.m_UInt16.m_Hexa = false;
        break;
    case TW_TYPE_INT32:
        _Atom->m_Val.m_Int32.m_Max = 0x7fffffff;
        _Atom->m_Val.m_Int32.m_Min = -_Atom->m_Val.m_Int32.m_Max-1;
        _Atom->m_Val.m_Int32.m_Step = 1;
        _Atom->m_Val.m_Int32.m_Precision = -1;
        _Atom->m_Val.m_Int32.m_Hexa = false;
        break;
    case TW_TYPE_UINT32:
        _Atom->m_Val.m_UInt32.m_Max = 0xffffffff;
        _Atom->m_Val.m_UInt32.m_Min = 0;
        _Atom->m_Val.m_UInt32.m_Step = 1;
        _Atom->m_Val.m_UInt32.m_Precision = -1;
        _Atom->m_Val.m_UInt32.m_Hexa = false;
        break;
    case TW_TYPE_FLOAT:
        _Atom->m_Val.m_Float32.m_Max = FLOAT_MAX;
        _Atom->m_Val.m_Float32.m_Min = -FLOAT_MAX;
        _Atom->m_Val.m_Float32.m_Step = 1;
        _Atom->m_Val.m_Float32.m_Precision = -1;
        _Atom->m_Val.m_Float32.m_Hexa = false;
        break;
    case TW_TYPE_DOUBLE:
        _Atom->m_Val.m_Float64.m_Max = DOUBLE_MAX;
        _Atom->m_Val.m_Float64.m_Min = -DOUBLE_MAX;
        _Atom->m_Val.m_Float64.m_Step = 1;
        _Atom->m_Val.m_Float64.m_Precision = -1;
        _Atom->m_Val.m_Float64.m_Hexa = false;
        break;
    case TW_TYPE_CDSTRING:
        _Atom->m_NoSlider = true;
        break;
    case TW_TYPE_PLOTXY:
        // A plot always spans the row; its label is drawn in its header row.
        _Atom->m_NoSlider = true;
        _Atom->m_Base.m_FullWidth = true;
        _Atom->m_Val.m_Plot.m_NbLines = TW_PLOT_MIN_LINES;
        _Atom->m_Val.m_Plot.m_Auto[0] = _Atom->m_Val.m_Plot.m_Auto[1] = true;
        _Atom->m_Val.m_Plot.m_View[TW_PLOT_X][1] = _Atom->m_Val.m_Plot.m_View[TW_PLOT_Y][1] = 1;
        for( int a=0; a<2; ++a )
        {
            _Atom->m_Val.m_Plot.m_Limit[a][0] = -INFINITY;
            _Atom->m_Val.m_Plot.m_Limit[a][1] = INFINITY;
        }
        break;
    case TW_TYPE_COLORPICKER:
        // Like a plot, the picker spans the row with its label in its header row.
        _Atom->m_NoSlider = true;
        _Atom->m_Base.m_FullWidth = true;
        memset(&_Atom->m_Val.m_Picker, 0, sizeof(_Atom->m_Val.m_Picker));
        break;
    default:
        {} // nothing
    }
    #pragma GCC diagnostic pop

    // special types
    if(    _Atom->m_Type==TW_TYPE_BUTTON 
        || IsEnumType(_Atom->m_Type) // (_Atom->m_Type>=TW_TYPE_ENUM_BASE && _Atom->m_Type<TW_TYPE_ENUM_BASE+(int)g_TwMgr->m_Enums.size()) 
        || IsCSStringType(_Atom->m_Type) // (_Atom->m_Type>=TW_TYPE_CSSTRING_BASE && _Atom->m_Type<=TW_TYPE_CSSTRING_MAX)
        || IsCustomType(_Atom->m_Type) ) // (_Atom->m_Type>=TW_TYPE_CUSTOM_BASE && _Atom->m_Type<TW_TYPE_CUSTOM_BASE+(int)g_TwMgr->m_Customs.size()) )
        _Atom->m_NoSlider = true;
}

//  ---------------------------------------------------------------------------

enum EVarGroupAttribs
{
    VG_OPENED = V_ENDTAG+1,
    VG_TYPEID,      // used internally for structs
    VG_VALPTR,      // used internally for structs
    VG_COLORALPHA,  // tw_type_color* only
    VG_COLORMODE,   // tw_type_color* only
    VG_COLORORDER,  // tw_type_color* only
    VG_ARROW,       // tw_type_quat* only
    VG_ARROWCOLOR,  // tw_type_quat* only
    VG_AXISX,       // tw_type_quat* only
    VG_AXISY,       // tw_type_quat* only
    VG_AXISZ,       // tw_type_quat* only
    VG_SHOWVAL      // tw_type_quat* only
};

int CTwVarGroup_HasAttrib(const CTwVarGroup *_Grp, const char *_Attrib, bool *_HasValue)
{
    (void)_Grp;
    *_HasValue = false;
    if( _stricmp(_Attrib, "opened")==0 )
    {
        *_HasValue = true;
        return VG_OPENED;
    }
    else if( _stricmp(_Attrib, "typeid")==0 )
    {
        *_HasValue = true;
        return VG_TYPEID;
    }
    else if( _stricmp(_Attrib, "valptr")==0 )
    {
        *_HasValue = true;
        return VG_VALPTR;
    }
    else if( _stricmp(_Attrib, "coloralpha")==0 )
    {
        *_HasValue = true;
        return VG_COLORALPHA;
    }
    else if( _stricmp(_Attrib, "colormode")==0 )
    {
        *_HasValue = true;
        return VG_COLORMODE;
    }
    else if( _stricmp(_Attrib, "colororder")==0 )
    {
        *_HasValue = true;
        return VG_COLORORDER;
    }
    else if( _stricmp(_Attrib, "arrow")==0 )
    {
        *_HasValue = true;
        return VG_ARROW;
    }
    else if( _stricmp(_Attrib, "arrowcolor")==0 )
    {
        *_HasValue = true;
        return VG_ARROWCOLOR;
    }
    else if( _stricmp(_Attrib, "axisx")==0 )
    {
        *_HasValue = true;
        return VG_AXISX;
    }
    else if( _stricmp(_Attrib, "axisy")==0 )
    {
        *_HasValue = true;
        return VG_AXISY;
    }
    else if( _stricmp(_Attrib, "axisz")==0 )
    {
        *_HasValue = true;
        return VG_AXISZ;
    }
    else if( _stricmp(_Attrib, "showval")==0 )
    {
        *_HasValue = true;
        return VG_SHOWVAL;
    }

    return CTwVar_HasCommonAttrib(_Attrib, _HasValue);
}

int CTwVarGroup_SetAttrib(CTwVarGroup *_Grp, int _AttribID, const char *_Value, TwBar *_Bar, struct CTwVarGroup *_VarParent, int _VarIndex)
{
    switch( _AttribID )
    {
    case VG_OPENED:
        if( _Value!=NULL && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
            {
                if( !_Grp->m_Open )
                {
                    _Grp->m_Open = true;
                    CTwBar_NotUpToDate(_Bar);
                }
                return 1;
            }
            else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "0")==0 )
            {
                if( _Grp->m_Open )
                {
                    _Grp->m_Open = false;
                    CTwBar_NotUpToDate(_Bar);
                }
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case VG_TYPEID:
        {
            int type = TW_TYPE_UNDEF;
            if( _Value!=NULL && sscanf(_Value, "%d", &type)==1 )
            {
                int idx = type - TW_TYPE_STRUCT_BASE;
                if( idx>=0 && idx<(int)g_TwMgr->m_Structs.count )
                {
                    _Grp->m_SummaryCallback   = g_TwMgr->m_Structs.items[idx].m_SummaryCallback;
                    _Grp->m_SummaryClientData = g_TwMgr->m_Structs.items[idx].m_SummaryClientData;
                    _Grp->m_StructType = (TwType)type;
                    return 1;
                }
            }
            return 0;
        }
    case VG_VALPTR:
        {
            void *structValuePtr = NULL;
            if( _Value!=NULL && sscanf(_Value, "%p", &structValuePtr)==1 )
            {
                _Grp->m_StructValuePtr = structValuePtr;
                _Grp->m_Base.m_ColorPtr = &(_Bar->m_ColStructText);
                return 1;
            }
            return 0;
        }
    case VG_COLORALPHA:
        if( _Value!=NULL && strlen(_Value)>0 )
        {
            if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
            {
                if( _stricmp(_Value, "true")==0 || _stricmp(_Value, "1")==0 )
                {
                    if( ((CColorExt *)(_Grp->m_StructValuePtr))->m_CanHaveAlpha )
                    {
                        if( !((CColorExt *)(_Grp->m_StructValuePtr))->m_HasAlpha )
                        {
                            ((CColorExt *)(_Grp->m_StructValuePtr))->m_HasAlpha = true;
                            CTwBar_NotUpToDate(_Bar);
                        }
                        return 1;
                    }
                }
                else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "0")==0 )
                {
                    if( ((CColorExt *)(_Grp->m_StructValuePtr))->m_HasAlpha )
                    {
                        ((CColorExt *)(_Grp->m_StructValuePtr))->m_HasAlpha = false;
                        CTwBar_NotUpToDate(_Bar);
                    }
                    return 1;
                }
            }
        }
        return 0;
    case VG_COLORMODE:
        if( _Value!=NULL && strlen(_Value)>0 )
        {
            if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
            {
                if( _stricmp(_Value, "hls")==0 )
                {
                    if( !((CColorExt *)(_Grp->m_StructValuePtr))->m_HLS )
                    {
                        ((CColorExt *)(_Grp->m_StructValuePtr))->m_HLS = true;
                        CTwBar_NotUpToDate(_Bar);
                    }
                    return 1;
                }
                else if( _stricmp(_Value, "rgb")==0 )
                {
                    if( ((CColorExt *)(_Grp->m_StructValuePtr))->m_HLS )
                    {
                        ((CColorExt *)(_Grp->m_StructValuePtr))->m_HLS = false;
                        CTwBar_NotUpToDate(_Bar);
                    }
                    return 1;
                }
            }
        }
        return 0;
    case VG_COLORORDER:
        if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
        {
            if( _Value!=NULL )
            {
                if( _stricmp(_Value, "rgba")==0 )
                    ((CColorExt *)(_Grp->m_StructValuePtr))->m_OGL = true;
                else if( _stricmp(_Value, "argb")==0 )
                    ((CColorExt *)(_Grp->m_StructValuePtr))->m_OGL = false;
                else
                    return 0;
                return 1;
            }
            return 0;
        }
        else
            return 0;
    case VG_ARROW:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL )    // is tw_type_quat?
        {
            if( _Value!=NULL )
            {
                double *dir = ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Dir;
                double x, y, z;
                if( sscanf(_Value, "%lf %lf %lf", &x, &y, &z)==3 )
                {
                    dir[0] = x; 
                    dir[1] = y;
                    dir[2] = z;
                }
                else if( _stricmp(_Value, "off")==0 || _stricmp(_Value, "0")==0 )
                    dir[0] = dir[1] = dir[2] = 0;
                else
                    return 0;
                return 1;
            }
            return 0;
        }
        else
            return 0;
    case VG_ARROWCOLOR:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL )    // is tw_type_quat?
        {
            if( _Value!=NULL )
            {
                int r, g, b;
                if( sscanf(_Value, "%d %d %d", &r, &g, &b)==3 )
                    ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_DirColor = Color32FromARGBi(255, r, g, b);
                else
                    return 0;
                return 1;
            }
            return 0;
        }
        else
            return 0;
    case VG_AXISX:
    case VG_AXISY:
    case VG_AXISZ:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL )    // is tw_type_quat?
        {
            if( _Value!=NULL )
            {
                float x = 0, y = 0, z = 0;
                if( _stricmp(_Value, "x")==0 || _stricmp(_Value, "+x")==0 )
                    x = 1;
                else if( _stricmp(_Value, "-x")==0 )
                    x = -1;
                else if( _stricmp(_Value, "y")==0 || _stricmp(_Value, "+y")==0 )
                    y = 1;
                else if( _stricmp(_Value, "-y")==0 )
                    y = -1;
                else if( _stricmp(_Value, "z")==0 || _stricmp(_Value, "+z")==0 )
                    z = 1;
                else if( _stricmp(_Value, "-z")==0 )
                    z = -1;
                else
                    return 0;
                int i = (_AttribID==VG_AXISX) ? 0 : ((_AttribID==VG_AXISY) ? 1 : 2);
                ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][0] = x; 
                ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][1] = y; 
                ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][2] = z;
                return 1;
            }
            return 0;
        }
        else
            return 0;
    case VG_SHOWVAL:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_quat?
        {
            if( _Value!=NULL )
            {
                if( _stricmp(_Value, "true")==0 || _stricmp(_Value, "on")==0 || _stricmp(_Value, "1")==0 )
                {
                    ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_ShowVal = true;
                    CTwBar_NotUpToDate(_Bar);
                    return 1;
                }
                else if( _stricmp(_Value, "false")==0 || _stricmp(_Value, "off")==0 || _stricmp(_Value, "0")==0 )
                {
                    ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_ShowVal = false;
                    CTwBar_NotUpToDate(_Bar);
                    return 1;
                }
            }
            return 0;
        }
        else
            return 0;
    default:
        return CTwVar_SetCommonAttrib(&_Grp->m_Base, _AttribID, _Value, _Bar, _VarParent, _VarIndex);
    }
}

ERetType CTwVarGroup_GetAttrib(const CTwVarGroup *_Grp, int _AttribID, TwBar *_Bar, struct CTwVarGroup *_VarParent, int _VarIndex, CDoubleArray *outDoubles, sds *outString)
{
    outDoubles->count = 0;
    sdsclear(*outString);

    switch( _AttribID )
    {
    case VG_OPENED:
        tw_da_append(outDoubles,  _Grp->m_Open );
        return RET_DOUBLE;
    case VG_COLORALPHA:
        if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
        {
            tw_da_append(outDoubles,  ((CColorExt *)(_Grp->m_StructValuePtr))->m_HasAlpha );
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_COLORMODE:
        if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
        {
            if( ((CColorExt *)(_Grp->m_StructValuePtr))->m_HLS )
                *outString = sdscat(*outString, "hls");
            else
                *outString = sdscat(*outString, "rgb");
            return RET_STRING;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_COLORORDER:
        if( _Grp->m_SummaryCallback==CColorExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_color?
        {
            if( ((CColorExt *)(_Grp->m_StructValuePtr))->m_OGL )
                *outString = sdscat(*outString, "rgba");
            else
                *outString = sdscat(*outString, "argb");
            return RET_STRING;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_ARROW:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_quat?
        {
            double *dir = ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Dir;
            tw_da_append(outDoubles, dir[0]);
            tw_da_append(outDoubles, dir[1]);
            tw_da_append(outDoubles, dir[2]);
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_ARROWCOLOR:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_quat?
        {
            int a, r, g, b;
            a = r = g = b = 0;
            Color32ToARGBi(((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_DirColor, &a, &r, &g, &b);
            tw_da_append(outDoubles, r);
            tw_da_append(outDoubles, g);
            tw_da_append(outDoubles, b);
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_AXISX:
    case VG_AXISY:
    case VG_AXISZ:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_quat?
        {
            int i = (_AttribID==VG_AXISX) ? 0 : ((_AttribID==VG_AXISY) ? 1 : 2);
            float x = ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][0]; 
            float y = ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][1]; 
            float z = ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_Permute[i][2]; 
            if( x>0 )
                *outString = sdscat(*outString, "+x");
            else if( x<0 )
                *outString = sdscat(*outString, "-x");
            else if( y>0 )
                *outString = sdscat(*outString, "+y");
            else if( y<0 )
                *outString = sdscat(*outString, "-y");
            else if( z>0 )
                *outString = sdscat(*outString, "+z");
            else if( z<0 )
                *outString = sdscat(*outString, "-z");
            else
                *outString = sdscat(*outString, "0"); // should not happened
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    case VG_SHOWVAL:
        if( _Grp->m_SummaryCallback==CQuaternionExt_SummaryCB && _Grp->m_StructValuePtr!=NULL ) // is tw_type_quat?
        {
            tw_da_append(outDoubles,  ((CQuaternionExt *)(_Grp->m_StructValuePtr))->m_ShowVal );
            return RET_DOUBLE;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrInvalidAttrib);
        return RET_ERROR;
    default:
        return CTwVar_GetCommonAttrib(&_Grp->m_Base, _AttribID, _Bar, _VarParent, _VarIndex, outDoubles, outString);
    }
}

//  ---------------------------------------------------------------------------

const CTwVar *CTwVarGroup_Find(const CTwVarGroup *_Grp, const char *_Name, CTwVarGroup **_Parent, int *_Index)
{
    if( strcmp(_Name, _Grp->m_Base.m_Name)==0 )
    {
        if( _Parent!=NULL )
            *_Parent = NULL;
        if( _Index!=NULL )
            *_Index = -1;
        return &_Grp->m_Base;
    }
    else
    {
        const CTwVar *v;
        for( size_t i=0; i<_Grp->m_Vars.count; ++ i )
            if( _Grp->m_Vars.items[i]!=NULL )
            {
                v = CTwVar_Find(_Grp->m_Vars.items[i], _Name, _Parent, _Index);
                if( v!=NULL )
                {
                    if( _Parent!=NULL && *_Parent==NULL )
                    {
                        *_Parent = (CTwVarGroup *)(_Grp);
                        if( _Index!=NULL )
                            *_Index  = (int)i;
                    }
                    return v;
                }
            }
        return NULL;
    }
}

//  ---------------------------------------------------------------------------

size_t CTwVar_GetDataSize(TwType _Type)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wswitch" // TW_TYPE_BOOLCPP (see TwMgr.h) is a numeric macro here, not a real ETwType enumerator, in a real-C99 build
    switch( _Type )
    {
    case TW_TYPE_BOOLCPP:
        return sizeof(bool);
    case TW_TYPE_BOOL8:
    case TW_TYPE_CHAR:
    case TW_TYPE_INT8:
    case TW_TYPE_UINT8:
    //case TW_TYPE_ENUM8:
        return 1;
    case TW_TYPE_BOOL16:
    case TW_TYPE_INT16:
    case TW_TYPE_UINT16:
    //case TW_TYPE_ENUM16:
        return 2;
    case TW_TYPE_BOOL32:
    case TW_TYPE_INT32:
    case TW_TYPE_UINT32:
    case TW_TYPE_FLOAT:
    //case TW_TYPE_ENUM32:
        return 4;
    case TW_TYPE_DOUBLE:
        return 8;
    case TW_TYPE_CDSTRING:
        return sizeof(char *);
    case TW_TYPE_PLOTXY:
        return sizeof(TwPlotXY);
    case TW_TYPE_COLORPICKER:
        return 4*sizeof(float);
    default:
        if( g_TwMgr && _Type>=TW_TYPE_STRUCT_BASE && _Type<TW_TYPE_STRUCT_BASE+(int)g_TwMgr->m_Structs.count )
        {
            const CStruct *s = &g_TwMgr->m_Structs.items[_Type-TW_TYPE_STRUCT_BASE];
            return s->m_Size;
        }
        else if( g_TwMgr && IsEnumType(_Type) )
            return 4;
        else if( IsCSStringType(_Type) )
            return TW_CSSTRING_SIZE(_Type);
        else    // includes TW_TYPE_BUTTON
            return 0;
    }
    #pragma GCC diagnostic pop
}

//  ---------------------------------------------------------------------------

// Indexed by ETwGlyph: the two group fold handles (drawn into the atlas by
// TwFonts.c), then the letters of the F, U and minimized-help buttons.
static const char *const g_GlyphStrings[TW_NUM_GLYPHS] = { TW_STR_FOLD_CLOSED, TW_STR_FOLD_OPEN, "F", "S", "?", "+", "-", "A", "L", "U" };

CTwBar *CTwBar_Create(const char *_Name)
{
    assert(g_TwMgr!=NULL && g_TwMgr->m_Graph!=NULL);

    CTwBar *Bar = (CTwBar *)malloc(sizeof(CTwBar));

    // m_VarRoot no longer has its own constructor (converted to a free
    // function as part of the C99 rewrite; it used to run automatically as
    // a member subobject before this body executed), so it must be
    // explicitly initialized first, before anything below touches it.
    CTwVarGroup_Init(&Bar->m_VarRoot);

    Bar->m_Name = sdsnew(_Name);
    Bar->m_Label = sdsempty();
    Bar->m_Help = sdsempty();
    Bar->m_Visible = true;
    Bar->m_VarRoot.m_Base.m_IsRoot = true;
    Bar->m_VarRoot.m_Open = true;
    Bar->m_VarRoot.m_SummaryCallback = NULL;
    Bar->m_VarRoot.m_SummaryClientData = NULL;
    Bar->m_VarRoot.m_StructValuePtr = NULL;

    Bar->m_UpToDate = false;
    int n = (int)g_TwMgr->m_Bars.count;
    Bar->m_PosX = 24*n-8;
    Bar->m_PosY = 24*n-8;
    Bar->m_Width = 200;
    Bar->m_Height = 320;
    int cr, cg, cb;
    if( g_TwMgr->m_UseOldColorScheme )
    {
        ColorHLSToRGBi(g_TwMgr->m_BarInitColorHue%256, 180, 200, &cr, &cg, &cb);
        Bar->m_Color = Color32FromARGBi(0xf0, cr, cg, cb);
        Bar->m_DarkText = true;
    }
    else
    {
        ColorHLSToRGBi(g_TwMgr->m_BarInitColorHue%256, 80, 200, &cr, &cg, &cb);
        Bar->m_Color = Color32FromARGBi(64, cr, cg, cb);
        Bar->m_DarkText = false;
    }
    g_TwMgr->m_BarInitColorHue -= 16;
    if( g_TwMgr->m_BarInitColorHue<0 )
        g_TwMgr->m_BarInitColorHue += 256;
    Bar->m_Font = g_TwMgr->m_CurrentFont;
    TwStyle_Init(&Bar->m_Style, Bar->m_Font);
    //m_Font = g_DefaultNormalFont;
    //m_Font = g_DefaultSmallFont;
    //m_Font = g_DefaultLargeFont;
    Bar->m_TitleWidth = 0;
    Bar->m_Sep = 1;
//#pragma warning "lineSep WIP"
    Bar->m_LineSep = 1;
    Bar->m_ValuesWidth = 10*(Bar->m_Font->m_CharHeight/2); // about 10 characters
    Bar->m_NbHierLines = 0;
    Bar->m_NbDisplayedLines = 0;
    Bar->m_FirstLine = 0;
    Bar->m_LastUpdateTime = 0;
    Bar->m_UpdatePeriod = 2;
    Bar->m_ScrollYW = 0;
    Bar->m_ScrollYH = 0;
    Bar->m_ScrollY0 = 0;
    Bar->m_ScrollY1 = 0;

    Bar->m_DrawHandles = false;
    Bar->m_DrawIncrDecrBtn = false;
    Bar->m_DrawRotoBtn = false;
    Bar->m_DrawClickBtn = false;
    Bar->m_DrawListBtn = false;
    Bar->m_DrawBoolBtn = false;
    Bar->m_MouseDrag = false;
    Bar->m_MouseDragVar = false;
    Bar->m_MouseDragTitle = false;
    Bar->m_MouseDragScroll = false;
    Bar->m_MouseDragResizeUR = false;
    Bar->m_MouseDragResizeUL = false;
    Bar->m_MouseDragResizeLR = false;
    Bar->m_MouseDragResizeLL = false;
    Bar->m_MouseDragValWidth = false;
    Bar->m_MultilineScrollDragVar = NULL;
    Bar->m_PlotDragVar = NULL;
    Bar->m_PickerDragVar = NULL;
    Bar->m_PlotHoverVar = NULL;
    Bar->m_PlotHighlightBtn = -1;
    Bar->m_MouseOriginX = 0;
    Bar->m_MouseOriginY = 0;
    Bar->m_ValuesWidthRatio = 0;
    Bar->m_VarHasBeenIncr = true;
    Bar->m_FirstLine0 = 0;
    Bar->m_HighlightedLine = -1;
    Bar->m_HighlightedLinePrev = -1;
    Bar->m_HighlightedLineLastValid = -1;
    Bar->m_HighlightIncrBtn = false;
    Bar->m_HighlightDecrBtn = false;
    Bar->m_HighlightRotoBtn = false;
    Bar->m_HighlightClickBtn = false;
    Bar->m_HighlightClickBtnAuto = 0;
    Bar->m_HighlightListBtn = false;
    Bar->m_HighlightBoolBtn = false;
    Bar->m_HighlightTitle = false;
    Bar->m_HighlightScroll = false;
    Bar->m_HighlightUpScroll = false;
    Bar->m_HighlightDnScroll = false;
    Bar->m_HighlightMinimize = false;
    Bar->m_HighlightFont = false;
    Bar->m_HighlightSnap = false;
    Bar->m_HighlightValWidth = false;
    Bar->m_HighlightLabelsHeader = false;
    Bar->m_HighlightValuesHeader = false;
    Bar->m_ButtonAlign = g_TwMgr->m_ButtonAlign;

    Bar->m_IsMinimized = false;
    Bar->m_MinNumber = 0;
    Bar->m_MinPosX = 0;
    Bar->m_MinPosY = 0;
    Bar->m_HighlightMaximize = false;
    Bar->m_IsHelpBar = false;
    Bar->m_IsPopupList = false;
    Bar->m_VarEnumLinkedToPopupList = NULL;
    Bar->m_BarLinkedToPopupList = NULL;

    Bar->m_Resizable = true;
    Bar->m_Movable = true;
    Bar->m_Iconifiable = true;
    Bar->m_Contained = g_TwMgr->m_Contained;
    Bar->m_Snap = true;
    Bar->m_LabelAlignRight = false;
    Bar->m_ValueAlign = TW_ALIGN_AUTO;
    Bar->m_DragFreeX = 0;
    Bar->m_DragFreeY = 0;
    for( int k=0; k<4; ++k )
        Bar->m_ResizeFree[k] = 0;

    Bar->m_Tabbed = false;
    Bar->m_ActiveTab = sdsempty();
    memset(&Bar->m_TabNames, 0, sizeof(Bar->m_TabNames));
    memset(&Bar->m_TabLengths, 0, sizeof(Bar->m_TabLengths));
    memset(&Bar->m_TabY0, 0, sizeof(Bar->m_TabY0));
    memset(&Bar->m_TabTextObjs, 0, sizeof(Bar->m_TabTextObjs));
    Bar->m_ShownTab = -1;
    Bar->m_FirstTab = 0;
    Bar->m_TabFollow = true;
    Bar->m_HighlightTab = TW_TABRAIL_NONE;
    memset(&Bar->m_TabRail, 0, sizeof(Bar->m_TabRail));

    Bar->m_TitleTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    for( int g=0; g<TW_NUM_GLYPHS; ++g )
        Bar->m_GlyphTextObj[g] = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_LabelsTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_ValuesTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_ShortcutTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_HeadersTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_PlotTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    Bar->m_ShortcutLine = -1;

    Bar->m_RotoMinRadius = Bar->m_Style.geometry.roto_activation_radius_px;
    Bar->m_RotoNbSubdiv = 256;   // number of steps for one turn

    Bar->m_HierTags.items = NULL;
    Bar->m_HierTags.count = 0;
    Bar->m_HierTags.capacity = 0;

    Bar->m_CustomRecords.items = NULL;
    Bar->m_CustomRecords.count = 0;
    Bar->m_CustomRecords.capacity = 0;
    Bar->m_CustomActiveStructProxy = NULL;

    // m_Roto/m_EditInPlace no longer have their own constructors (converted
    // to free functions as part of the C99 rewrite), so they must be
    // explicitly initialized here instead of relying on automatic
    // member-subobject construction.
    CRotoSlider_Init(&Bar->m_Roto);
    CEditInPlace_Init(&Bar->m_EditInPlace);

    CTwBar_UpdateColors(Bar);
    CTwBar_NotUpToDate(Bar);

    return Bar;
}

//  ---------------------------------------------------------------------------

void CTwBar_Destroy(CTwBar *_Bar)
{
    if( _Bar->m_IsMinimized )
        CTwMgr_Maximize(g_TwMgr, _Bar);
    if( _Bar->m_TitleTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_TitleTextObj);
    for( int g=0; g<TW_NUM_GLYPHS; ++g )
        if( _Bar->m_GlyphTextObj[g] )
            g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_GlyphTextObj[g]);
    if( _Bar->m_LabelsTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_LabelsTextObj);
    if( _Bar->m_ValuesTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_ValuesTextObj);
    if( _Bar->m_ShortcutTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_ShortcutTextObj);
    if( _Bar->m_HeadersTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_HeadersTextObj);
    if( _Bar->m_PlotTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_PlotTextObj);
    for( size_t t=0; t<_Bar->m_TabTextObjs.count; ++t )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Bar->m_TabTextObjs.items[t]);
    tw_da_free(&_Bar->m_TabTextObjs);
    for( size_t t=0; t<_Bar->m_TabNames.count; ++t )
        sdsfree(_Bar->m_TabNames.items[t]);
    tw_da_free(&_Bar->m_TabNames);
    tw_da_free(&_Bar->m_TabLengths);
    tw_da_free(&_Bar->m_TabY0);
    sdsfree(_Bar->m_ActiveTab);
    tw_da_free(&_Bar->m_HierTags);
    tw_da_free(&_Bar->m_CustomRecords);
    CEditInPlace_Free(&_Bar->m_EditInPlace); // no longer runs automatically - see CTwBar_Create's matching CEditInPlace_Init
    sdsfree(_Bar->m_Name);
    sdsfree(_Bar->m_Label);
    sdsfree(_Bar->m_Help);

    // m_VarRoot no longer has its own destructor (converted to a free
    // function above); in the original C++ code its destructor ran
    // automatically AFTER this body finished (member destructors run in
    // reverse declaration order after ~CTwBar()'s body), so it is freed
    // last here too, right before releasing CTwBar's own memory.
    CTwVarGroup_Free(&_Bar->m_VarRoot);
    free(_Bar);
}

//  ---------------------------------------------------------------------------

const CTwVar *CTwBar_Find(const CTwBar *_Bar, const char *_Name, CTwVarGroup **_Parent, int *_Index)
{
    return CTwVarGroup_Find(&_Bar->m_VarRoot, _Name, _Parent, _Index);
}

//  ---------------------------------------------------------------------------

// The bar's "labelalign"/"valuealign": copies one alignment to every variable
// under _Group, struct members included. Labels change only on plain rows,
// never on groups, which always keep their label on the left; values change on
// groups too, since a struct's summary is a value.
static void CTwVarGroup_SetAlignRecursive(CTwVarGroup *_Group, bool _Labels, bool _LabelRight, ETwTextAlign _ValueAlign)
{
    for( size_t i=0; i<_Group->m_Vars.count; ++i )
    {
        CTwVar *Var = _Group->m_Vars.items[i];
        if( Var==NULL )
            continue;
        if( !_Labels )
            Var->m_ValueAlign = (unsigned char)_ValueAlign;
        else if( !CTwVar_IsGroup(Var) )
            Var->m_AlignRight = _LabelRight;
        if( CTwVar_IsGroup(Var) )
            CTwVarGroup_SetAlignRecursive((CTwVarGroup *)Var, _Labels, _LabelRight, _ValueAlign);
    }
}

//  ---------------------------------------------------------------------------
//  Tabbed bar ("tabbed" param): the variables are on pages, one shown at a time,
//  picked on the tab rail at the bar's left edge (see TwTabRail.h). A variable or
//  group names its page with the "tab" param; one that does not is on its group's.

// Never the help bar's or a popup list's.
static inline bool CTwBar_IsTabbed(const CTwBar *_Bar)
{
    return _Bar->m_Tabbed && !_Bar->m_IsHelpBar && !_Bar->m_IsPopupList;
}

// Width of the tab rail, 0 when the bar has none: the variables start that much
// further right.
static inline int CTwBar_TabRailWidth(const CTwBar *_Bar)
{
    return CTwBar_IsTabbed(_Bar) ? _Bar->m_Style.geometry.tab_rail_width_px : 0;
}

// Left edge of what the bar shows under its title, right of the tab rail.
static inline int CTwBar_ContentX0(const CTwBar *_Bar)
{
    return _Bar->m_PosX + CTwBar_TabRailWidth(_Bar);
}

// The tab _Var is on, its group being on _Inherited (NULL: none).
static inline const char *CTwVar_EffectiveTab(const CTwVar *_Var, const char *_Inherited)
{
    return sdslen(_Var->m_Tab)>0 ? _Var->m_Tab : _Inherited;
}

// Whether _Var has a row on page _Page (NULL: on a bar without tabs), its group
// being on _Inherited: it is visible and, with a page, on that tab, or a group
// that has something on it.
static bool CTwVar_ShownOnPage(const CTwVar *_Var, const char *_Inherited, const char *_Page)
{
    if( !_Var->m_Visible )
        return false;
    if( _Page==NULL )
        return true;
    const char *Tab = CTwVar_EffectiveTab(_Var, _Inherited);
    if( Tab!=NULL && strcmp(Tab, _Page)==0 )
        return true;
    if( CTwVar_IsGroup(_Var) )
    {
        const CTwVarGroup *Grp = (const CTwVarGroup *)_Var;
        for( size_t i=0; i<Grp->m_Vars.count; ++i )
            if( CTwVar_ShownOnPage(Grp->m_Vars.items[i], Tab, _Page) )
                return true;
    }
    return false;
}

// Index of tab _Name in _Tabs, -1 if it is not there.
static int FindTab(const CSdsArray *_Tabs, const char *_Name)
{
    for( size_t t=0; t<_Tabs->count; ++t )
        if( strcmp(_Tabs->items[t], _Name)==0 )
            return (int)t;
    return -1;
}

// The tabs of _Grp's visible variables, in the order they are met, appended to
// _Tabs unless there already. The tabs of a bar are those of its root.
static void CTwVarGroup_CollectTabs(const CTwVarGroup *_Grp, const char *_Inherited, CSdsArray *_Tabs)
{
    for( size_t i=0; i<_Grp->m_Vars.count; ++i )
    {
        const CTwVar *Var = _Grp->m_Vars.items[i];
        if( !Var->m_Visible )
            continue;
        const char *Tab = CTwVar_EffectiveTab(Var, _Inherited);
        // The group's own tab, inherited, was listed before its rows were walked.
        if( Tab!=NULL && Tab!=_Inherited && FindTab(_Tabs, Tab)<0 )
            tw_da_append(_Tabs, sdsnew(Tab));
        if( CTwVar_IsGroup(Var) )
            CTwVarGroup_CollectTabs((const CTwVarGroup *)Var, Tab, _Tabs);
    }
}

// The page shown: "activetab" if there is such a tab, else the first; -1 without tabs.
static int ShownTabIndex(const CSdsArray *_Tabs, const char *_ActiveTab)
{
    int t = FindTab(_Tabs, _ActiveTab);
    if( t<0 && _Tabs->count>0 )
        t = 0;
    return t;
}

// What the bar's rows are filtered by: NULL (all shown) on a bar without tabs,
// else the shown page's tab, "" when there are no tabs and so nothing to show.
// Valid after CTwBar_Update.
static const char *CTwBar_PageFilter(const CTwBar *_Bar)
{
    if( !CTwBar_IsTabbed(_Bar) )
        return NULL;
    return (_Bar->m_ShownTab>=0 && _Bar->m_ShownTab<(int)_Bar->m_TabNames.count) ? _Bar->m_TabNames.items[_Bar->m_ShownTab] : "";
}

// After the page shown has changed: it opens at its top, and its tab is
// scrolled into view on the rail.
static void CTwBar_PageChanged(CTwBar *_Bar)
{
    CTwBar_StopEditInPlace(_Bar);
    _Bar->m_FirstLine = 0;
    _Bar->m_HighlightedLine = -1;
    _Bar->m_TabFollow = true;
    CTwBar_NotUpToDate(_Bar);
}

// Shows the page of tab _Tab (a copy is kept, so it may point into a variable).
static void CTwBar_ShowTab(CTwBar *_Bar, const char *_Tab)
{
    _Bar->m_ActiveTab = sdscpy(_Bar->m_ActiveTab, _Tab);
    CTwBar_PageChanged(_Bar);
}

//  ---------------------------------------------------------------------------

enum EBarAttribs
{
    BAR_LABEL = 1,
    BAR_HELP,
    BAR_COLOR,
    BAR_ALPHA,
    BAR_TEXT,
    BAR_VISIBLE,
    BAR_ICONIFIED,
    BAR_SIZE,
    BAR_POSITION,
    BAR_REFRESH,
    BAR_FONT_SIZE,
    BAR_FONT_STYLE,
    BAR_VALUES_WIDTH,
    BAR_ICON_POS,
    BAR_ICON_ALIGN,
    BAR_ICON_MARGIN,
    BAR_RESIZABLE,
    BAR_MOVABLE,
    BAR_ICONIFIABLE,
    BAR_FONT_RESIZABLE,
    BAR_ALWAYS_TOP,
    BAR_ALWAYS_BOTTOM,
    BAR_COLOR_SCHEME,
    BAR_CONTAINED,
    BAR_BUTTON_ALIGN,
    BAR_SNAP,
    BAR_LABEL_ALIGN,
    BAR_VALUE_ALIGN,
    BAR_TABBED,
    BAR_ACTIVE_TAB
};

int CTwBar_HasAttrib(const CTwBar *_Bar, const char *_Attrib, bool *_HasValue)
{
    (void)_Bar;
    *_HasValue = true;
    if( _stricmp(_Attrib, "label")==0 )
        return BAR_LABEL;
    else if( _stricmp(_Attrib, "help")==0 )
        return BAR_HELP;
    else if( _stricmp(_Attrib, "color")==0 )
        return BAR_COLOR;
    else if( _stricmp(_Attrib, "alpha")==0 )
        return BAR_ALPHA;
    else if( _stricmp(_Attrib, "text")==0 )
        return BAR_TEXT;
    else if( _stricmp(_Attrib, "size")==0 )
        return BAR_SIZE;
    else if( _stricmp(_Attrib, "position")==0 )
        return BAR_POSITION;
    else if( _stricmp(_Attrib, "refresh")==0 )
        return BAR_REFRESH;
    else if( _stricmp(_Attrib, "fontsize")==0 )
        return BAR_FONT_SIZE;
    else if( _stricmp(_Attrib, "fontstyle")==0 )
        return BAR_FONT_STYLE;
    else if( _stricmp(_Attrib, "valueswidth")==0 )
        return BAR_VALUES_WIDTH;
    else if( _stricmp(_Attrib, "iconpos")==0 )
        return BAR_ICON_POS;
    else if( _stricmp(_Attrib, "iconalign")==0 )
        return BAR_ICON_ALIGN;
    else if( _stricmp(_Attrib, "iconmargin")==0 )
        return BAR_ICON_MARGIN;
    else if( _stricmp(_Attrib, "resizable")==0 )
        return BAR_RESIZABLE;
    else if( _stricmp(_Attrib, "movable")==0 )
        return BAR_MOVABLE;
    else if( _stricmp(_Attrib, "iconifiable")==0 )
        return BAR_ICONIFIABLE;
    else if( _stricmp(_Attrib, "fontresizable")==0 )
        return BAR_FONT_RESIZABLE;
    else if( _stricmp(_Attrib, "alwaystop")==0 )
        return BAR_ALWAYS_TOP;
    else if( _stricmp(_Attrib, "alwaysbottom")==0 )
        return BAR_ALWAYS_BOTTOM;
    else if( _stricmp(_Attrib, "visible")==0 )
        return BAR_VISIBLE;
    else if( _stricmp(_Attrib, "iconified")==0 )
        return BAR_ICONIFIED;
    else if( _stricmp(_Attrib, "colorscheme")==0 )
        return BAR_COLOR_SCHEME;
    else if( _stricmp(_Attrib, "contained")==0 )
        return BAR_CONTAINED;
    else if( _stricmp(_Attrib, "buttonalign")==0 )
        return BAR_BUTTON_ALIGN;
    else if( _stricmp(_Attrib, "snap")==0 )
        return BAR_SNAP;
    else if( _stricmp(_Attrib, "labelalign")==0 )
        return BAR_LABEL_ALIGN;
    else if( _stricmp(_Attrib, "valuealign")==0 )
        return BAR_VALUE_ALIGN;
    else if( _stricmp(_Attrib, "tabbed")==0 )
        return BAR_TABBED;
    else if( _stricmp(_Attrib, "activetab")==0 )
        return BAR_ACTIVE_TAB;

    return 0; // not found
}

int CTwBar_SetAttrib(CTwBar *_Bar, int _AttribID, const char *_Value)
{
    switch( _AttribID )
    {
    case BAR_LABEL:
        if( _Value && strlen(_Value)>0 )
        {
            _Bar->m_Label = sdscpy(_Bar->m_Label, _Value);
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_HELP:
        if( _Value && strlen(_Value)>0 )
        {
            _Bar->m_Help = sdscpy(_Bar->m_Help, _Value);
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_COLOR:
        if( _Value && strlen(_Value)>0 )
        {
            color32 c;
            if( !ParseColorParam(_Value, (_Bar->m_Color>>24) & 0xff, &c) )
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            _Bar->m_Color = c;
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_ALPHA:
        if( _Value && strlen(_Value)>0 )
        {
            int alpha = 255;
            int n = sscanf(_Value, "%d", &alpha);
            if( n==1 && alpha>=0 && alpha<=255 )
                _Bar->m_Color = (alpha<<24) | (_Bar->m_Color & 0xffffff);
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_TEXT:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "dark")==0 )
                _Bar->m_DarkText = true;
            else if( _stricmp(_Value, "light")==0 )
                _Bar->m_DarkText = false;
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_SIZE:
        if( _Value && strlen(_Value)>0 )
        {
            int sx, sy;
            int n = sscanf(_Value, "%d%d", &sx, &sy);
            if( n==2 && sx>0 && sy>0 )
            {
                _Bar->m_Width = sx;
                _Bar->m_Height = sy;
                CTwBar_NotUpToDate(_Bar);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_POSITION:
        if( _Value && strlen(_Value)>0 )
        {
            int x, y;
            int n = sscanf(_Value, "%d%d", &x, &y);
            if( n==2 && x>=0 && y>=0 )
            {
                _Bar->m_PosX = x;
                _Bar->m_PosY = y;
                CTwBar_NotUpToDate(_Bar);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_REFRESH:
        if( _Value && strlen(_Value)>0 )
        {
            float r;
            int n = sscanf(_Value, "%f", &r);
            if( n==1 && r>=0 )
            {
                _Bar->m_UpdatePeriod = r;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_VALUES_WIDTH:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "fit")==0 )
            {
                _Bar->m_ValuesWidth = VALUES_WIDTH_FIT;
                CTwBar_NotUpToDate(_Bar);
                return 1;
            } 
            else
            {
                int w;
                int n = sscanf(_Value, "%d", &w);
                if( n==1 && w>0 )
                {
                    _Bar->m_ValuesWidth = w;
                    CTwBar_NotUpToDate(_Bar);
                    return 1;
                }
                else
                {
                    CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                    return 0;
                }
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_FONT_SIZE:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_FONT_SIZE, _Value);
    case BAR_FONT_STYLE:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_FONT_STYLE, _Value);
    case BAR_ICON_POS:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_ICON_POS, _Value);
    case BAR_ICON_ALIGN:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_ICON_ALIGN, _Value);
    case BAR_ICON_MARGIN:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_ICON_MARGIN, _Value);
    case BAR_RESIZABLE:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                _Bar->m_Resizable = true;
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                _Bar->m_Resizable = false;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_MOVABLE:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                _Bar->m_Movable = true;
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                _Bar->m_Movable = false;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_ICONIFIABLE:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                _Bar->m_Iconifiable = true;
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                _Bar->m_Iconifiable = false;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_FONT_RESIZABLE:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_FONT_RESIZABLE, _Value);
    case BAR_ALWAYS_TOP:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                g_TwMgr->m_BarAlwaysOnTop = sdscpy(g_TwMgr->m_BarAlwaysOnTop, _Bar->m_Name);
                if( sdslen(g_TwMgr->m_BarAlwaysOnBottom)>0 && strcmp(g_TwMgr->m_BarAlwaysOnBottom, _Bar->m_Name)==0 )
                    sdsclear(g_TwMgr->m_BarAlwaysOnBottom);
                TwSetTopBar(_Bar);
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                if( sdslen(g_TwMgr->m_BarAlwaysOnTop)>0 && strcmp(g_TwMgr->m_BarAlwaysOnTop, _Bar->m_Name)==0 )
                    sdsclear(g_TwMgr->m_BarAlwaysOnTop);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_ALWAYS_BOTTOM:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                g_TwMgr->m_BarAlwaysOnBottom = sdscpy(g_TwMgr->m_BarAlwaysOnBottom, _Bar->m_Name);
                if( sdslen(g_TwMgr->m_BarAlwaysOnTop)>0 && strcmp(g_TwMgr->m_BarAlwaysOnTop, _Bar->m_Name)==0 )
                    sdsclear(g_TwMgr->m_BarAlwaysOnTop);
                TwSetBottomBar(_Bar);
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                if( sdslen(g_TwMgr->m_BarAlwaysOnBottom)>0 && strcmp(g_TwMgr->m_BarAlwaysOnBottom, _Bar->m_Name)==0 )
                    sdsclear(g_TwMgr->m_BarAlwaysOnBottom);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_VISIBLE:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                TwSetBarState(_Bar, TW_STATE_SHOWN);
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                TwSetBarState(_Bar, TW_STATE_HIDDEN);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_ICONIFIED:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                TwSetBarState(_Bar, TW_STATE_ICONIFIED);
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                TwSetBarState(_Bar, TW_STATE_UNICONIFIED);
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_COLOR_SCHEME:
        return CTwMgr_SetAttrib(g_TwMgr, MGR_COLOR_SCHEME, _Value);
    case BAR_SNAP:
        return SetBoolAttrib(&_Bar->m_Snap, _Value, _Bar, false);
    case BAR_TABBED:
    {
        bool Was = _Bar->m_Tabbed;
        if( !SetBoolAttrib(&_Bar->m_Tabbed, _Value, _Bar, false) )
            return 0;
        if( _Bar->m_Tabbed!=Was )
            CTwBar_PageChanged(_Bar);
        return 1;
    }
    case BAR_ACTIVE_TAB:
        CTwBar_ShowTab(_Bar, _Value!=NULL ? _Value : "");
        return 1;
    case BAR_LABEL_ALIGN:
        if( _Value==NULL || strlen(_Value)==0 )
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
        if( _stricmp(_Value, "left")==0 || _stricmp(_Value, "right")==0 )
        {
            _Bar->m_LabelAlignRight = (_stricmp(_Value, "right")==0);
            CTwVarGroup_SetAlignRecursive(&_Bar->m_VarRoot, true, _Bar->m_LabelAlignRight, TW_ALIGN_AUTO);
            CTwBar_NotUpToDate(_Bar);
            return 1;
        }
        CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
        return 0;
    case BAR_VALUE_ALIGN:
    {
        ETwTextAlign Align;
        if( !ParseValueAlign(_Value, &Align) )
            return 0;
        _Bar->m_ValueAlign = (unsigned char)Align;
        CTwVarGroup_SetAlignRecursive(&_Bar->m_VarRoot, false, false, Align);
        CTwBar_NotUpToDate(_Bar);
        return 1;
    }
    case BAR_CONTAINED:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "1")==0 || _stricmp(_Value, "true")==0 )
            {
                _Bar->m_Contained = true;
                return 1;
            }
            else if( _stricmp(_Value, "0")==0 || _stricmp(_Value, "false")==0 )
            {
                _Bar->m_Contained = false;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    case BAR_BUTTON_ALIGN:
        if( _Value && strlen(_Value)>0 )
        {
            if( _stricmp(_Value, "left")==0 )
            {
                _Bar->m_ButtonAlign = BUTTON_ALIGN_LEFT;
                return 1;
            }
            else if( _stricmp(_Value, "center")==0 )
            {
                _Bar->m_ButtonAlign = BUTTON_ALIGN_CENTER;
                return 1;
            }
            if( _stricmp(_Value, "right")==0 )
            {
                _Bar->m_ButtonAlign = BUTTON_ALIGN_RIGHT;
                return 1;
            }
            else
            {
                CTwMgr_SetLastError(g_TwMgr, g_ErrBadValue);
                return 0;
            }
        }
        else
        {
            CTwMgr_SetLastError(g_TwMgr, g_ErrNoValue);
            return 0;
        }
    default:
        CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownAttrib);
        return 0;
    }
}

ERetType CTwBar_GetAttrib(const CTwBar *_Bar, int _AttribID, CDoubleArray *outDoubles, sds *outString)
{
    outDoubles->count = 0;
    sdsclear(*outString);

    switch( _AttribID )
    {
    case BAR_LABEL:
        *outString = sdscat(*outString, _Bar->m_Label);
        return RET_STRING;
    case BAR_HELP:
        *outString = sdscat(*outString, _Bar->m_Help);
        return RET_STRING;
    case BAR_COLOR:
        {
            int a, r, g, b;
            a = r = g = b = 0;
            Color32ToARGBi(_Bar->m_Color, &a, &r, &g, &b);
            tw_da_append(outDoubles, r);
            tw_da_append(outDoubles, g);
            tw_da_append(outDoubles, b);
            return RET_DOUBLE;
        }
    case BAR_ALPHA:
        {
            int a, r, g, b;
            a = r = g = b = 0;
            Color32ToARGBi(_Bar->m_Color, &a, &r, &g, &b);
            tw_da_append(outDoubles, a);
            return RET_DOUBLE;
        }
    case BAR_TEXT:
        if( _Bar->m_DarkText )
            *outString = sdscat(*outString, "dark");
        else
            *outString = sdscat(*outString, "light");
        return RET_STRING;
    case BAR_SIZE:
        tw_da_append(outDoubles, _Bar->m_Width);
        tw_da_append(outDoubles, _Bar->m_Height);
        return RET_DOUBLE;
    case BAR_POSITION:
        tw_da_append(outDoubles, _Bar->m_PosX);
        tw_da_append(outDoubles, _Bar->m_PosY);
        return RET_DOUBLE;
    case BAR_REFRESH:
        tw_da_append(outDoubles, _Bar->m_UpdatePeriod);
        return RET_DOUBLE;
    case BAR_VALUES_WIDTH:
        tw_da_append(outDoubles, _Bar->m_ValuesWidth);
        return RET_DOUBLE;
    case BAR_FONT_SIZE:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_FONT_SIZE, outDoubles, outString);
    case BAR_FONT_STYLE:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_FONT_STYLE, outDoubles, outString);
    case BAR_ICON_POS:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_ICON_POS, outDoubles, outString);
    case BAR_ICON_ALIGN:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_ICON_ALIGN, outDoubles, outString);
    case BAR_ICON_MARGIN:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_ICON_MARGIN, outDoubles, outString);
    case BAR_RESIZABLE:
        tw_da_append(outDoubles, _Bar->m_Resizable);
        return RET_DOUBLE;
    case BAR_MOVABLE:
        tw_da_append(outDoubles, _Bar->m_Movable);
        return RET_DOUBLE;
    case BAR_ICONIFIABLE:
        tw_da_append(outDoubles, _Bar->m_Iconifiable);
        return RET_DOUBLE;
    case BAR_FONT_RESIZABLE:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_FONT_RESIZABLE, outDoubles, outString);
    case BAR_ALWAYS_TOP:
        tw_da_append(outDoubles,  strcmp(g_TwMgr->m_BarAlwaysOnTop, _Bar->m_Name)==0 );
        return RET_DOUBLE;
    case BAR_ALWAYS_BOTTOM:
        tw_da_append(outDoubles,  strcmp(g_TwMgr->m_BarAlwaysOnBottom, _Bar->m_Name)==0 );
        return RET_DOUBLE;
    case BAR_VISIBLE:
        tw_da_append(outDoubles, _Bar->m_Visible);
        return RET_DOUBLE;
    case BAR_ICONIFIED:
        tw_da_append(outDoubles, _Bar->m_IsMinimized);
        return RET_DOUBLE;
    case BAR_COLOR_SCHEME:
        return CTwMgr_GetAttrib(g_TwMgr, MGR_COLOR_SCHEME, outDoubles, outString);
    case BAR_CONTAINED:
        tw_da_append(outDoubles, _Bar->m_Contained);
        return RET_DOUBLE;
    case BAR_SNAP:
        tw_da_append(outDoubles, _Bar->m_Snap);
        return RET_DOUBLE;
    case BAR_TABBED:
        tw_da_append(outDoubles, _Bar->m_Tabbed);
        return RET_DOUBLE;
    case BAR_ACTIVE_TAB:
    {
        // Worked out afresh: the tabs kept by CTwBar_Update may be older than the variables.
        CSdsArray Tabs = {0};
        CTwVarGroup_CollectTabs(&_Bar->m_VarRoot, NULL, &Tabs);
        int t = ShownTabIndex(&Tabs, _Bar->m_ActiveTab);
        if( t>=0 )
            *outString = sdscat(*outString, Tabs.items[t]);
        for( size_t i=0; i<Tabs.count; ++i )
            sdsfree(Tabs.items[i]);
        tw_da_free(&Tabs);
        return RET_STRING;
    }
    case BAR_LABEL_ALIGN:
        *outString = sdscat(*outString, _Bar->m_LabelAlignRight ? "right" : "left");
        return RET_STRING;
    case BAR_VALUE_ALIGN:
        *outString = sdscat(*outString, g_ValueAlignNames[_Bar->m_ValueAlign]);
        return RET_STRING;
    case BAR_BUTTON_ALIGN:
        if( _Bar->m_ButtonAlign==BUTTON_ALIGN_LEFT )
            *outString = sdscat(*outString, "left");
        else if( _Bar->m_ButtonAlign==BUTTON_ALIGN_CENTER )
            *outString = sdscat(*outString, "center");
        else
            *outString = sdscat(*outString, "right");
        return RET_STRING;
    default:
        CTwMgr_SetLastError(g_TwMgr, g_ErrUnknownAttrib);
        return RET_ERROR;
    }
}

//  ---------------------------------------------------------------------------

void CTwBar_NotUpToDate(CTwBar *_Bar)
{
    _Bar->m_UpToDate = false;
}

//  ---------------------------------------------------------------------------

void CTwBar_UpdateColors(CTwBar *_Bar)
{
    float a, r, g, b, h, l, s;
    Color32ToARGBf(_Bar->m_Color, &a, &r, &g, &b);
    ColorRGBToHLSf(r, g, b, &h, &l, &s);
    bool lightText = !_Bar->m_DarkText;

    // Colors independant of _Bar->m_Color

    // Highlighted line background ramp
    _Bar->m_ColHighBg0 = lightText ? Color32FromARGBf(0.4f, 0.9f, 0.9f, 0.9f) : Color32FromARGBf(0.4f, 1.0f, 1.0f, 1.0f);
    _Bar->m_ColHighBg1 = lightText ? Color32FromARGBf(0.4f, 0.2f, 0.2f, 0.2f) : Color32FromARGBf(0.1f, 0.7f, 0.7f, 0.7f);

    // Text colors & background
    _Bar->m_ColLabelText = lightText ? COLOR32_WHITE : COLOR32_BLACK;
    _Bar->m_ColStructText = lightText ? 0xffefef00 : 0xff303000;

    _Bar->m_ColValText = lightText ? 0xffc7d7ff : 0xff000080;
    _Bar->m_ColValTextRO = lightText ? 0xffb7b7b7 : 0xff505050;
    _Bar->m_ColValMin = lightText ? 0xff9797ff : 0xff0000f0;
    _Bar->m_ColValMax = _Bar->m_ColValMin;
    _Bar->m_ColValTextNE = lightText ? 0xff97f797 : 0xff004000;

    _Bar->m_ColValBg = lightText ? Color32FromARGBf(0.2f+0.3f*a, 0.1f, 0.1f, 0.1f) : Color32FromARGBf(0.2f+0.3f*a, 1, 1, 1);
    _Bar->m_ColStructBg = lightText ? Color32FromARGBf(0.4f*a, 0, 0, 0) : Color32FromARGBf(0.4f*a, 1, 1, 1);

    _Bar->m_ColLine = lightText ? Color32FromARGBf(0.6f, 1, 1, 1) : Color32FromARGBf(0.6f, 0.3f, 0.3f, 0.3f);
    _Bar->m_ColLineShadow = lightText ? Color32FromARGBf(0.6f, 0, 0, 0) : Color32FromARGBf(0.6f, 0, 0, 0);
    _Bar->m_ColUnderline = lightText ? 0xffd0d0d0 : 0xff202000;

    _Bar->m_ColGrpBg = lightText ? Color32FromARGBf(0.1f+0.25f*a, 1, 1, 1) : Color32FromARGBf(0.1f+0.05f*a, 0, 0, 0);
    _Bar->m_ColGrpText = lightText ? 0xffffff80 : 0xff000000;

    _Bar->m_ColShortcutText = lightText ? 0xffffb060 : 0xff802000;
    _Bar->m_ColShortcutBg = lightText ? Color32FromARGBf(0.4f*a, 0.2f, 0.2f, 0.2f) : Color32FromARGBf(0.4f*a, 0.8f, 0.8f, 0.8f);
    _Bar->m_ColInfoText = Color32FromARGBf(1.0f, 0.5f, 0.5f, 0.5f);

    _Bar->m_ColEditText = lightText ? COLOR32_WHITE : COLOR32_BLACK;
    _Bar->m_ColEditBg = lightText ? 0xff575757 : 0xffc7c7c7; // must be opaque
    _Bar->m_ColEditSelText = lightText ? COLOR32_BLACK : COLOR32_WHITE;
    _Bar->m_ColEditSelBg = lightText ? 0xffc7c7c7 : 0xff575757;

    // Colors dependant of m_Colors
    
    // Bar background
    ColorHLSToRGBf(h, l, s, &r, &g, &b);
    _Bar->m_ColBg = Color32FromARGBf(a, r, g, b);
    ColorHLSToRGBf(h, l-0.05f, s, &r, &g, &b);
    _Bar->m_ColBg1 = Color32FromARGBf(a, r, g, b);
    ColorHLSToRGBf(h, l-0.1f, s, &r, &g, &b);
    _Bar->m_ColBg2 = Color32FromARGBf(a, r, g, b);
    
    ColorHLSToRGBf(h, l-0.15f, s, &r, &g, &b);
    _Bar->m_ColTitleBg = Color32FromARGBf(a+0.9f, r, g, b);
    _Bar->m_ColTitleText = lightText ? COLOR32_WHITE : COLOR32_BLACK;
    _Bar->m_ColTitleShadow = lightText ? 0x40000000 : 0x00000000;
    ColorHLSToRGBf(h, l-0.25f, s, &r, &g, &b);
    _Bar->m_ColTitleHighBg = Color32FromARGBf(a+0.8f, r, g, b);
    ColorHLSToRGBf(h, l-0.3f, s, &r, &g, &b);
    _Bar->m_ColTitleUnactiveBg = Color32FromARGBf(a+0.2f, r, g, b);

    ColorHLSToRGBf(h, l-0.2f, s, &r, &g, &b);
    _Bar->m_ColHierBg = Color32FromARGBf(a, r, g, b);

    ColorHLSToRGBf(h, l+0.1f, s, &r, &g, &b);
    _Bar->m_ColBtn = Color32FromARGBf(0.2f+0.4f*a, r, g, b);
    ColorHLSToRGBf(h, l-0.35f, s, &r, &g, &b);
    _Bar->m_ColHighBtn = Color32FromARGBf(0.4f+0.4f*a, r, g, b);

    ColorHLSToRGBf(h, 0.75f, s, &r, &g, &b);
    _Bar->m_ColHelpBg = Color32FromARGBf(0.2f, 1, 1, 1);
    _Bar->m_ColHelpText = lightText ? Color32FromARGBf(1, 0.2f, 1.0f, 0.2f) : Color32FromARGBf(1, 0, 0.4f, 0);
    _Bar->m_ColSeparator = _Bar->m_ColValTextRO;
    _Bar->m_ColStaticText = _Bar->m_ColHelpText;
}

//  ---------------------------------------------------------------------------

void CTwVarGroup_Init(CTwVarGroup *_Grp)
{
    CTwVar_InitBase(&_Grp->m_Base, TW_VARKIND_GROUP);
    _Grp->m_Vars.items = NULL;
    _Grp->m_Vars.count = 0;
    _Grp->m_Vars.capacity = 0;
    _Grp->m_Open = false;
    _Grp->m_StructType = TW_TYPE_UNDEF;
    _Grp->m_SummaryCallback = NULL;
    _Grp->m_SummaryClientData = NULL;
    _Grp->m_StructValuePtr = NULL;
}

void CTwVarGroup_Free(CTwVarGroup *_Grp)
{
    for( size_t i=0; i<_Grp->m_Vars.count; ++i )
        if( _Grp->m_Vars.items[i]!=NULL )
        {
            CTwVar_Delete(_Grp->m_Vars.items[i]);
            _Grp->m_Vars.items[i] = NULL;
        }
    tw_da_free(&_Grp->m_Vars);
    CTwVar_FreeBase(&_Grp->m_Base);
}

CTwVarGroup *CTwVarGroup_New(void)
{
    CTwVarGroup *Grp = (CTwVarGroup *)malloc(sizeof(CTwVarGroup));
    CTwVarGroup_Init(Grp);
    return Grp;
}

//  ---------------------------------------------------------------------------

// Left edge of the widget drawn on row _Level of _Var: the value column as always, or - for
// a "full_width" var - the label column too, indented by the row's own nesting level with
// the same formula CTwBar_Draw's custom-type rendering and row-highlight rect use.
static inline int CTwBar_RowWidgetX0(const CTwBar *_Bar, const CTwVar *_Var, int _Level)
{
    if( _Var->m_FullWidth )
    {
        int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;
        return _Bar->m_PosX + _Bar->m_VarX0 + _Level*group_indent_px;
    }
    return _Bar->m_PosX + _Bar->m_VarX1;
}

//  ---------------------------------------------------------------------------

//  Multiline-text widget: string variables configured with the "lines=N" (N>=2)
//  param, and the help bar's own read-only help-text atoms, both laid out as a
//  block of N consecutive rows (one CHierTag each, m_SubLine 0..N-1) with their
//  own scrollbar - see docs/plans/multiline-text-widget.md. Graphs (TW_TYPE_PLOTXY)
//  take a block of rows the same way, see CTwVar_BlockLines.

// A multiline-text atom's own scrollbar column (screen X bounds), inside the value
// column at its own right edge. Recomputed from the bar's *current* layout rather than
// cached, like the bar's own scrollbar X bounds in CTwBar_Draw - only the Y thumb bounds
// are cached (in CTwBar_Update), since those need the costlier thumb-size calc.
static inline void CTwBar_MultilineScrollbarX(const CTwBar *_Bar, int *_X0, int *_X1)
{
    *_X1 = _Bar->m_PosX+_Bar->m_VarX2-2;
    *_X0 = *_X1-CTwMultilineScrollbarWidth(_Bar->m_Font);
}

// True if _Var is displayed by the multiline-text widget, whichever column its text
// actually renders through. Note that m_Val is a union, so m_Multiline's fields are only
// meaningful once the atom's type has been checked. The places that need to tell the two
// kinds apart use IsMultilineValueVar/IsMultilineHelpVar below instead.
static inline bool IsMultilineTextVar(const CTwVar *_Var)
{
    if( _Var==NULL || CTwVar_IsGroup(_Var) )
        return false;
    const CTwVarAtom *Atom = (const CTwVarAtom *)_Var;
    bool MultilineType = Atom->m_Type==TW_TYPE_CDSTRING || IsCSStringType(Atom->m_Type)
                      || Atom->m_Type==TW_TYPE_HELP_ATOM || Atom->m_Type==TW_TYPE_HELP_GRP;
    return MultilineType && Atom->m_Val.m_Multiline.m_NbLines>=2;
}

// The two kinds of multiline atom wrap a different source string and render it
// through a different column, so the code that does the wrapping/backgrounds
// (CTwBar_ListValues, CTwBar_ListLabels, CTwBar_DrawMultilineWidgets) narrows it down with these.
static inline bool IsMultilineValueVar(const CTwVar *_Var) // TW_TYPE_CDSTRING/CSSTRING: wraps CTwVarAtom_ValueToString() in the value column
{
    if( !IsMultilineTextVar(_Var) )
        return false;
    ETwType Type = ((const CTwVarAtom *)_Var)->m_Type;
    return Type==TW_TYPE_CDSTRING || IsCSStringType(Type);
}
static inline bool IsMultilineHelpVar(const CTwVar *_Var) // TW_TYPE_HELP_ATOM/HELP_GRP: wraps m_Base.m_Name in the label column, full row width
{
    if( !IsMultilineTextVar(_Var) )
        return false;
    ETwType Type = ((const CTwVarAtom *)_Var)->m_Type;
    return Type==TW_TYPE_HELP_ATOM || Type==TW_TYPE_HELP_GRP;
}

// XY plot widget (TW_TYPE_PLOTXY): like a multiline-text atom it reserves a block
// of m_Plot.m_NbLines rows, but draws the client's points joined by lines over
// them instead of text (see TwPlot.h).
static inline bool IsPlotVar(const CTwVar *_Var)
{
    return _Var!=NULL && !CTwVar_IsGroup(_Var) && ((const CTwVarAtom *)_Var)->m_Type==TW_TYPE_PLOTXY;
}

// Color picker widget (TW_TYPE_COLORPICKER): a block of TW_PICKER_LINES rows
// with a hue strip, a saturation x value rectangle, an alpha strip and the hex
// code (see TwColorPicker.h).
static inline bool IsColorPickerVar(const CTwVar *_Var)
{
    return _Var!=NULL && !CTwVar_IsGroup(_Var) && ((const CTwVarAtom *)_Var)->m_Type==TW_TYPE_COLORPICKER;
}

// Rows the hierarchy reserves for _Var: a block for multiline text, plots and
// color pickers, one otherwise.
static inline int CTwVar_BlockLines(const CTwVar *_Var)
{
    if( IsMultilineTextVar(_Var) )
        return ((const CTwVarAtom *)_Var)->m_Val.m_Multiline.m_NbLines;
    if( IsPlotVar(_Var) )
        return ((const CTwVarAtom *)_Var)->m_Val.m_Plot.m_NbLines;
    if( IsColorPickerVar(_Var) )
        return TW_PICKER_LINES;
    return 1;
}

// A plot or a color picker: a block whose rows the widget draws entirely
// itself, its label included, so the bar's own label and value text stay out.
static inline bool IsSelfDrawnBlockVar(const CTwVar *_Var)
{
    return IsPlotVar(_Var) || IsColorPickerVar(_Var);
}

// The multiline-text atom whose block starts at HierTag row _Line, or NULL if that
// row isn't the first (m_SubLine==0) row of such a block - the common prelude of
// every loop below that walks the visible rows looking for multiline blocks.
static inline CTwVarAtom *CTwBar_MultilineAtomAtLine(const CTwBar *_Bar, int _Line)
{
    const CHierTag *Tag = &_Bar->m_HierTags.items[_Line];
    if( Tag->m_SubLine!=0 || !IsMultilineTextVar(Tag->m_Var) )
        return NULL;
    return (CTwVarAtom *)Tag->m_Var;
}

// Top of the variable area, in absolute screen coordinates. Derived from m_PosY on every
// call rather than cached: m_PosY is the authoritative origin and m_VarY0 is bar-relative,
// so this cannot go stale, whereas a cached copy had to be hand-patched by every code path
// that moves a bar. Dragging the title deliberately does not go through CTwBar_Update()
// (that would re-tessellate every label and value on each mouse-move), and the one path that
// forgot to patch drew every multiline block and its scrollbar at the bar's pre-drag
// position until some later, unrelated Update happened to fix it up.
static inline int CTwBar_LayoutContentY0(const CTwBar *_Bar)
{
    return _Bar->m_PosY + _Bar->m_VarY0;
}

static inline int CTwBar_LayoutRowY(const CTwBar *_Bar, int _Line)
{
    return CTwBar_LayoutContentY0(_Bar) + _Line*_Bar->m_Layout.row_height_px;
}

static inline int CTwBar_LayoutRowAtY(const CTwBar *_Bar, int _Y)
{
    return (_Y-CTwBar_LayoutContentY0(_Bar))/_Bar->m_Layout.row_height_px;
}

// Screen Y range [*_Y0,*_Y1) of the block reserved by the multiline-text atom whose
// first row (m_SubLine==0) is HierTag row _Line, clamped to the bar's visible variable
// area since the block may be partly scrolled out of it - its text and background
// still have to render correctly for the part that is on screen.
static inline void CTwBar_MultilineBlockY(const CTwBar *_Bar, int _Line, int *_Y0, int *_Y1)
{
    const CTwVarAtom *Atom = (const CTwVarAtom *)_Bar->m_HierTags.items[_Line].m_Var;
    int MaxY1 = _Bar->m_PosY + _Bar->m_VarY1 + 1;
    *_Y0 = CTwBar_LayoutRowY(_Bar, _Line);
    *_Y1 = *_Y0+Atom->m_Val.m_Multiline.m_NbLines*_Bar->m_Layout.row_height_px;
    if( *_Y1>MaxY1 )
        *_Y1 = MaxY1;
}

// Height of the scrollbar track inside such a block: the block minus its two arrow
// boxes, as for the bar's own scrollbar (CTwBar_Update). Each arrow box is drawn square,
// so exactly CTwMultilineScrollbarWidth() tall - deriving the track from that same width
// (rather than from CharHeight) is what keeps the thumb flush against both arrows at the
// scroll extremes.
static inline int CTwBar_MultilineTrackHeight(const CTwBar *_Bar, int _BlockY0, int _BlockY1)
{
    int Track = _BlockY1-_BlockY0-2*CTwMultilineScrollbarWidth(_Bar->m_Font);
    return (Track<4) ? 4 : Track;
}

// Recomputes one multiline-text atom's scrollbar-thumb bounds. Called from CTwBar_Update for
// every block, and from CTwBar_EditInPlaceDraw too: typing does not mark the bar not-up-to-date,
// so nothing else would refresh the thumb while the live text's line count changes.
static void CTwBar_MultilineUpdateScrollThumb(const CTwBar *_Bar, struct CTwMultilineVal *_ML, int _BlockY0, int _BlockY1)
{
    int sw = CTwMultilineScrollbarWidth(_Bar->m_Font); // also the height of each arrow box
    int htrack = CTwBar_MultilineTrackHeight(_Bar, _BlockY0, _BlockY1);

    int hscrml = (_ML->m_NbTextLines>0) ? ((htrack*_ML->m_NbLines)/_ML->m_NbTextLines) : htrack;
    if( hscrml<=4 )
        hscrml = 4;
    if( hscrml>htrack )
        hscrml = htrack;
    int yscrml = (_ML->m_NbTextLines>0) ? ((htrack*_ML->m_FirstTextLine)/_ML->m_NbTextLines) : 0;
    if( yscrml<0 )
        yscrml = 0;
    if( yscrml>htrack-4 )
        yscrml = htrack-4;
    if( yscrml+hscrml>htrack )
        hscrml = htrack-yscrml;
    if( hscrml>htrack )
        hscrml = htrack;
    if( hscrml<=4 )
        hscrml = 4;

    _ML->m_ScrollY0 = _BlockY0+sw+yscrml;
    _ML->m_ScrollY1 = _BlockY0+sw+yscrml+hscrml;
}

// Keeps a scroll offset within its text: 0 when the text fits.
static inline void CTwBar_MultilineClampFirstTextLine(struct CTwMultilineVal *_ML)
{
    if( _ML->m_FirstTextLine>_ML->m_NbTextLines-_ML->m_NbLines )
        _ML->m_FirstTextLine = _ML->m_NbTextLines-_ML->m_NbLines;
    if( _ML->m_FirstTextLine<0 )
        _ML->m_FirstTextLine = 0;
}

// True if the multiline-text atom whose first row (m_SubLine==0) is HierTag row
// _Line both overflows its visible lines and has its ENTIRE reserved block - all
// m_NbLines rows, not just the first - currently present in _Bar->m_HierTags. This
// is the single source of truth for whether the widget's own scrollbar exists at
// all right now: a scrollbar for a block that the bar's own outer scroll window
// cuts through would look broken (there is no way to see "the rest" of a view you
// cannot even fully see), so it is hidden - and therefore also not interactive -
// until the whole block is back in view.
static bool CTwBar_MultilineNeedsScrollbar(const CTwBar *_Bar, int _Line)
{
    const CTwVar *Var = _Bar->m_HierTags.items[_Line].m_Var;
    const struct CTwMultilineVal *ML = &((const CTwVarAtom *)Var)->m_Val.m_Multiline;
    if( ML->m_NbTextLines<=ML->m_NbLines )
        return false; // fits - no scrollbar needed regardless of visibility
    int nh = (int)_Bar->m_HierTags.count;
    if( _Line+ML->m_NbLines>nh )
        return false; // block's later rows extend past the end of the visible window
    for( int s=1; s<ML->m_NbLines; ++s )
        if( _Bar->m_HierTags.items[_Line+s].m_Var!=Var || _Bar->m_HierTags.items[_Line+s].m_SubLine!=s )
            return false; // window ends (or something else begins) before the block does
    return true;
}

// The multiline-text atom whose block currently covers screen Y _Y and whose own
// scrollbar exists right now (see CTwBar_MultilineNeedsScrollbar), or NULL. X is
// left to the caller: the widget's own scrollbar column for clicks (see
// CTwBar_MultilineScrollbarAtomAt below), the whole value column for the wheel.
static CTwVarAtom *CTwBar_MultilineScrollableAtomAtY(CTwBar *_Bar, int _Y)
{
    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
    {
        CTwVarAtom *Atom = CTwBar_MultilineAtomAtLine(_Bar, h);
        if( Atom==NULL || !CTwBar_MultilineNeedsScrollbar(_Bar, h) )
            continue;
        int ty0, ty1;
        CTwBar_MultilineBlockY(_Bar, h, &ty0, &ty1);
        if( _Y>=ty0 && _Y<ty1 )
            return Atom;
    }
    return NULL;
}

// Same, restricted to the widget's own scrollbar column: the atom whose scrollbar
// currently occupies screen position (_X,_Y), or NULL.
static CTwVarAtom *CTwBar_MultilineScrollbarAtomAt(CTwBar *_Bar, int _X, int _Y)
{
    int mx0, mx1;
    CTwBar_MultilineScrollbarX(_Bar, &mx0, &mx1);
    if( _X<mx0 || _X>=mx1 )
        return NULL;
    return CTwBar_MultilineScrollableAtomAtY(_Bar, _Y);
}

// Block Y-range of a *known* multiline-text atom, found by scanning for its m_SubLine==0
// entry in the currently laid-out CHierTags - used by drag-motion updates, where the cursor
// may have moved outside the atom's own rect (unlike the position-based lookups above).
// Returns false if that row isn't in the visible HierTags window.
static bool CTwBar_MultilineBlockYForAtom(const CTwBar *_Bar, const CTwVarAtom *_Atom, int *_Y0, int *_Y1)
{
    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
        if( CTwBar_MultilineAtomAtLine(_Bar, h)==_Atom )
        {
            CTwBar_MultilineBlockY(_Bar, h, _Y0, _Y1);
            return true;
        }
    return false;
}

// Scrolls a multiline-text atom's wrapped text by _Delta lines, clamped to its text -
// used by the widget's scrollbar arrows and by the mouse wheel.
static void CTwBar_MultilineScrollStep(CTwBar *_Bar, CTwVarAtom *_Atom, int _Delta)
{
    struct CTwMultilineVal *ML = &_Atom->m_Val.m_Multiline;
    int PrevFirst = ML->m_FirstTextLine;
    ML->m_FirstTextLine += _Delta;
    CTwBar_MultilineClampFirstTextLine(ML);
    if( ML->m_FirstTextLine!=PrevFirst )
        CTwBar_NotUpToDate(_Bar);
}

// Clears the hover state of every multiline-text atom's own scrollbar, mirroring the
// bar-level m_Highlight*Scroll reset in CTwBar_MouseMotion.
static void CTwBar_MultilineClearHighlights(CTwBar *_Bar)
{
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
    {
        CTwVarAtom *Atom = CTwBar_MultilineAtomAtLine(_Bar, h);
        if( Atom!=NULL )
        {
            Atom->m_Val.m_Multiline.m_HighlightScroll = false;
            Atom->m_Val.m_Multiline.m_HighlightUpScroll = false;
            Atom->m_Val.m_Multiline.m_HighlightDnScroll = false;
        }
    }
}

// Shifts every multiline-text atom's cached scrollbar thumb bounds by _DeltaY, for the same
// reason as the bar's own m_ScrollY0/Y1 patch while dragging the bar around: they are
// absolute screen coords computed in CTwBar_Update, not re-derived on the fly.
static void CTwBar_MultilineOffsetScrollY(CTwBar *_Bar, int _DeltaY)
{
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
    {
        CTwVarAtom *Atom = CTwBar_MultilineAtomAtLine(_Bar, h); // only a block's first row matches, so each atom is shifted exactly once
        if( Atom!=NULL )
        {
            Atom->m_Val.m_Multiline.m_ScrollY0 += _DeltaY;
            Atom->m_Val.m_Multiline.m_ScrollY1 += _DeltaY;
        }
    }
}

// Wrapped-lines cache for one multiline-text atom, kept by its caller as a static scratch:
// the K rows of a block are laid out back to back, so the wrap is computed on the first of
// them that is walked and reused for the rest.
typedef struct
{
    const CTwVarAtom *  m_Atom;
    sds                 m_Text;      // last-wrapped source string (owned copy - see CTwBar_MultilineWrapText)
    int                 m_WrapWidth;
    CSdsArray           m_Lines;
    // Parallel to m_Lines: each line's [start,end) byte range in m_Text. Only the edit-in-place
    // overlay reads these, to map a flat caret/selection offset to a row and back.
    CIntArray           m_LineStarts;
    CIntArray           m_LineEnds;
} CTwMultilineWrapCache;

// _Text wrapped to _WrapWidth for _Atom, re-wrapping unless _Atom, _WrapWidth and _Text all
// still match what's cached - keyed on the atom rather than on m_SubLine==0, so a frame where
// the bar's own outer scroll cuts through the middle of a block still re-wraps instead of
// reusing another atom's lines. Comparing _Text too (not just _Atom) matters for a live
// CDSTRING value: without it, editing the value or resizing the bar's value column would
// change nothing the atom pointer reflects, and the cache would keep showing the old wrap
// forever. Refreshes the atom's cached line count and re-clamps its scroll offset on each wrap.
static const CSdsArray *CTwBar_MultilineWrapText(CTwMultilineWrapCache *_Cache, CTwVarAtom *_Atom, const char *_Text, int _WrapWidth, const CTexFont *_Font)
{
    if( _Cache->m_Text==NULL )
        _Cache->m_Text = sdsempty();
    bool CacheHit = _Atom==_Cache->m_Atom && _WrapWidth==_Cache->m_WrapWidth && strcmp(_Text, _Cache->m_Text)==0;
    if( !CacheHit )
    {
        for( size_t k=0; k<_Cache->m_Lines.count; ++k )
            sdsfree(_Cache->m_Lines.items[k]);
        _Cache->m_Lines.count = 0;
        SplitString(&_Cache->m_Lines, _Text, _WrapWidth, _Font, &_Cache->m_LineStarts, &_Cache->m_LineEnds);
        _Atom->m_Val.m_Multiline.m_NbTextLines = (int)_Cache->m_Lines.count;
        CTwBar_MultilineClampFirstTextLine(&_Atom->m_Val.m_Multiline);
        _Cache->m_Atom = _Atom;
        _Cache->m_WrapWidth = _WrapWidth;
        _Cache->m_Text = sdscpy(_Cache->m_Text, _Text);
    }
    return &_Cache->m_Lines;
}

// The wrapped line to display on HierTag row _Line of _Atom's block, or NULL when that row
// falls past the end of the text (the block keeps its fixed height and shows a blank row).
static sds CTwBar_MultilineLineAt(const CTwBar *_Bar, const CTwVarAtom *_Atom, const CSdsArray *_Lines, int _Line)
{
    int LineIdx = _Atom->m_Val.m_Multiline.m_FirstTextLine + _Bar->m_HierTags.items[_Line].m_SubLine;
    return (LineIdx>=0 && LineIdx<(int)_Lines->count) ? _Lines->items[LineIdx] : NULL;
}

// Row _LineIdx's [start,end) byte range in the ORIGINAL (unwrapped) string passed to
// CTwBar_MultilineWrapText - not CTwBar_MultilineLineAt's *wrapped* line, which has wrap-point
// whitespace dropped. Past the end of the wrapped content (a "lines=N" block taller than the
// live text needs), both ends collapse to _SourceLen so callers see an empty, harmless range.
static void CTwBar_MultilineSourceRangeAt(const CIntArray *_Starts, const CIntArray *_Ends, int _SourceLen, int _LineIdx, int *_Start, int *_End)
{
    if( _LineIdx>=0 && _LineIdx<(int)_Starts->count )
    {
        *_Start = _Starts->items[_LineIdx];
        *_End = _Ends->items[_LineIdx];
    }
    else
    {
        *_Start = _SourceLen;
        *_End = _SourceLen;
    }
}

// The wrapped row that source-string offset _Offset falls in: the last row whose own start is
// still <= _Offset. Deliberately not an "_Offset>=start && _Offset<end" range test, which
// mishandles the caret sitting exactly at a row boundary or at the very end of the text.
static int CTwBar_MultilineRowForOffset(const CIntArray *_Starts, int _Offset)
{
    int Row = 0;
    for( size_t k=1; k<_Starts->count; ++k )
    {
        if( _Starts->items[k]>_Offset )
            break;
        Row = (int)k;
    }
    return Row;
}

// Width of _Str[_RowStart.._Pos), i.e. _Pos's pixel X relative to its own row - not a screen X.
static int CTwBar_MultilineRowPixelX(const CTexFont *_Font, const char *_Str, int _RowStart, int _Pos)
{
    int X = 0;
    for( int k=_RowStart; k<_Pos; ++k )
        X += _Font->m_CharWidth[(unsigned char)_Str[k]];
    return X;
}

// The offset in [_RowStart,_RowEnd) whose row-relative pixel X is nearest _TargetX. No clamp for
// a _TargetX past the row's visible edge is needed: a row never exceeds its wrap width by
// construction (SplitString), so the loop stops at _RowEnd either way.
static int CTwBar_MultilineOffsetForRowX(const CTexFont *_Font, const char *_Str, int _RowStart, int _RowEnd, int _TargetX)
{
    int X = 0;
    int i;
    for( i=_RowStart; i<_RowEnd; ++i )
    {
        int CharWidth = _Font->m_CharWidth[(unsigned char)_Str[i]];
        if( _TargetX<X+CharWidth/2 )
            break;
        X += CharWidth;
    }
    return i;
}

// Outline of an isosceles triangle: a horizontal base from _Xl to _Xr at _YBase and an
// apex above or below its middle at _YApex. The base is a plain line like the button
// frames, the two sides are antialiased. _Fill, unless fully transparent (0), fills
// the inside first: a hovered scroll arrow, like the hovered scroll handle. Used for
// the scroll arrows and the minimize/maximize/list buttons; _Xr-_Xl should be even
// so the apex is on a pixel.
static void DrawTriangleOutline(ITwGraph *_Gr, int _Xl, int _Xr, int _YBase, int _YApex, color32 _Color, color32 _Fill)
{
    int xa = (_Xl+_Xr)/2;
    if( _Fill!=0 )
    {
        int vertices[6] = { _Xl, _YBase, _Xr, _YBase, xa, _YApex };
        color32 colors[3] = { _Fill, _Fill, _Fill };
        _Gr->DrawTriangles(_Gr, 1, vertices, colors, TW_GRAPH_CULL_NONE);
    }
    _Gr->DrawLine(_Gr, _Xl, _YBase, _Xr, _YBase, _Color, _Color, false);
    _Gr->DrawLine(_Gr, _Xl, _YBase, xa, _YApex, _Color, _Color, true);
    _Gr->DrawLine(_Gr, _Xr, _YBase, xa, _YApex, _Color, _Color, true);
}

// Draws every visible multiline-text block: its continuous value background, and its own
// scrollbar in the same style as the bar's own (CTwBar_DrawHierHandle), but positioned
// inside the value column at its own right edge rather than in the bar's outer gutter to
// the right of m_VarX2. Called from CTwBar_DrawHierHandle.
static void CTwBar_DrawMultilineWidgets(CTwBar *_Bar)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
    {
        CTwVarAtom *MLAtom = CTwBar_MultilineAtomAtLine(_Bar, h);
        if( MLAtom==NULL )
            continue;
        struct CTwMultilineVal *ML = &MLAtom->m_Val.m_Multiline;

        int x0, x1, y0, y1;
        CTwBar_MultilineScrollbarX(_Bar, &x0, &x1);
        CTwBar_MultilineBlockY(_Bar, h, &y0, &y1);
        int w = x1-x0;

        // One continuous background rect for the whole block instead of the per-row quads
        // ITwGraph::BuildText would build (CTwBar_ListValues pushes a transparent bg color
        // for every row of such an atom for exactly this reason): those only span each line's
        // CharHeight, leaving an m_LineSep-tall gap between rows - a deliberate separator
        // between distinct variables, but a stray line splitting one wrapped paragraph.
        // Value-column atoms only: help text has no background of its own and spans the full
        // row through the label column, so this rect would use the wrong X range for it and
        // wrongly darken it to look like an interactive variable's row.
        if( IsMultilineValueVar(&MLAtom->m_Base) )
            Gr->DrawRect(Gr, CTwBar_RowWidgetX0(_Bar, &MLAtom->m_Base, _Bar->m_HierTags.items[h].m_Level), y0, _Bar->m_PosX+_Bar->m_VarX2, y1-1, _Bar->m_ColValBg, _Bar->m_ColValBg, _Bar->m_ColValBg, _Bar->m_ColValBg);

        if( !CTwBar_MultilineNeedsScrollbar(_Bar, h) )
            continue; // fits, or only part of the block is currently visible

        // Unlike the bar's own scrollbar (which keeps a simplified flat thumb visible on an
        // unfocused bar), this one disappears completely, leaving just the paragraph above.
        if( !(_Bar->m_DrawHandles || _Bar->m_IsPopupList) )
            continue;

        int sy0 = ML->m_ScrollY0;
        int sy1 = ML->m_ScrollY1;
        color32 ColTint = (_Bar->m_ColBg&0xffffff)|0x11000000;
        color32 FillUpArrow = ML->m_HighlightUpScroll ? _Bar->m_ColHighBtn : 0;
        color32 FillDnArrow = ML->m_HighlightDnScroll ? _Bar->m_ColHighBtn : 0;
        color32 ColHandle = ML->m_HighlightScroll ? _Bar->m_ColHighBtn : _Bar->m_ColBtn;

        // Solid gutter background over the block's full height, arrows included: the bar's own
        // scrollbar gets that rectangular-strip look for free by never being covered by a row
        // background, but this one sits inside the value-column background drawn just above.
        Gr->DrawRect(Gr, x0, y0, x1, y1-1, _Bar->m_ColBg, _Bar->m_ColBg, _Bar->m_ColBg, _Bar->m_ColBg);
        Gr->DrawRect(Gr, x0+2, y0+w, x1-2, y1-1-w, ColTint, ColTint, ColTint, ColTint);

        // scroll handle shadow lines
        Gr->DrawLine(Gr, x1-1, sy0+1, x1-1, sy1+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
        Gr->DrawLine(Gr, x0+2, sy1+1, x1, sy1+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);

        // up & down arrow: outlines over the area the old stacked lines filled
        {
            int rise = 2*((x1-x0-2)/2-1);
            DrawTriangleOutline(Gr, x0+1, x1-1, y0+w-1, y0+w-1-rise, _Bar->m_ColLine, FillUpArrow);
            DrawTriangleOutline(Gr, x0+1, x1-1, y1-w+1, y1-w+1+rise, _Bar->m_ColLine, FillDnArrow);
        }

        // middle lines
        Gr->DrawLine(Gr, (x0+x1)/2-1, y0+w, (x0+x1)/2-1, sy0, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, (x0+x1)/2, y0+w, (x0+x1)/2, sy0, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, (x0+x1)/2+1, y0+w, (x0+x1)/2+1, sy0, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
        Gr->DrawLine(Gr, (x0+x1)/2-1, sy1, (x0+x1)/2-1, y1-w+1, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, (x0+x1)/2, sy1, (x0+x1)/2, y1-w+1, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, (x0+x1)/2+1, sy1, (x0+x1)/2+1, y1-w+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
        // scroll handle lines
        Gr->DrawRect(Gr, x0+2, sy0+1, x1-3, sy1-1, ColHandle, ColHandle, ColHandle, ColHandle);
        Gr->DrawLine(Gr, x1-2, sy0, x1-2, sy1, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, x0+1, sy0, x0+1, sy1, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, x0+1, sy1, x1-1, sy1, _Bar->m_ColLine, _Bar->m_ColLine, false);
        Gr->DrawLine(Gr, x0+1, sy0, x1-2, sy0, _Bar->m_ColLine, _Bar->m_ColLine, false);
    }
}

//  ---------------------------------------------------------------------------

void CTwBar_BrowseHierarchy(CTwBar *_Bar, int *_CurrLine, int _CurrLevel, const CTwVar *_Var, const char *_Tab, int _First, int _Last)
{
    assert(_Var!=NULL);
    if( !_Var->m_IsRoot )
    {
        // A multiline-text atom or a graph reserves N consecutive rows in the hierarchy instead
        // of the usual one, all pointing at the same var and distinguished by m_SubLine.
        int NbSubLines = CTwVar_BlockLines(_Var);
        for( int SubLine=0; SubLine<NbSubLines; ++SubLine )
        {
            if( (*_CurrLine)>=_First && (*_CurrLine)<=_Last )
            {
                CHierTag Tag;
                Tag.m_Level = _CurrLevel;
                Tag.m_Var = (CTwVar *)(_Var);
                Tag.m_Closing = false;
                Tag.m_SubLine = SubLine;
                tw_da_append(&_Bar->m_HierTags, Tag);
            }
            *_CurrLine += 1;
        }
    }
    else
    {
        *_CurrLine = 0;
        _CurrLevel = -1;
        _Bar->m_HierTags.count = 0; // shrink only, no capacity growth needed
    }

    if( CTwVar_IsGroup(_Var) )
    {
        const CTwVarGroup *Grp = (const CTwVarGroup *)_Var;
        const char *Page = CTwBar_PageFilter(_Bar);
        const char *Tab = CTwVar_EffectiveTab(_Var, _Tab);
        if( Grp->m_Open )
            for( size_t i=0; i<Grp->m_Vars.count; ++i )
                if( CTwVar_ShownOnPage(Grp->m_Vars.items[i], Tab, Page) )
                    CTwBar_BrowseHierarchy(_Bar, _CurrLine, _CurrLevel+1, Grp->m_Vars.items[i], Tab, _First, _Last);
        if( _Bar->m_HierTags.count>0 )
            _Bar->m_HierTags.items[_Bar->m_HierTags.count-1].m_Closing = true;
    }
}

//  ---------------------------------------------------------------------------

void CTwBar_ListLabels(CTwBar *_Bar, CSdsArray *_Labels, CColor32Array *_Colors, CColor32Array *_BgColors, bool *_HasBgColors, const CTexFont *_Font, int _AtomWidthMax, int _GroupWidthMax)
{
    const int NbEtc = 2;
    int Len, i, x, Etc, s;
    const unsigned char *Text;
    unsigned char ch;
    int label_width_limit_px;
    
    int space_glyph_width_px = _Font->m_CharWidth[(int)' '];
    int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;

    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
    {
        bool AlignRight = false; // only the plain-label case below (align_right/align_left) sets this
        bool CenterCaption = false; // a full-width button's caption, centred over its rect
        if( IsMultilineHelpVar(_Bar->m_HierTags.items[h].m_Var) )
        {
            // Help-bar text block (TW_TYPE_HELP_ATOM/HELP_GRP, one atom per help string -
            // see AppendHelpString in TwMgr.c): same lazy wrapping as a multiline CDSTRING's
            // value in CTwBar_ListValues, but sourced from m_Base.m_Name and rendered through
            // the label column. m_WrapWidth was fixed at generation time, so this re-wraps
            // identically to the line count AppendHelpString based m_NbLines on.
            static CTwMultilineWrapCache help_wrap_cache = {0};
            CTwVarAtom *HAtom = (CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var;
            const CSdsArray *Lines = CTwBar_MultilineWrapText(&help_wrap_cache, HAtom, HAtom->m_Base.m_Name, HAtom->m_Val.m_Multiline.m_WrapWidth, _Font);
            // Reconstructs AppendHelpString's original per-line decal (_Level literal leading
            // spaces) from m_LeftMargin=(_Level+1)*space_glyph_width_px, so every wrapped line is indented
            // as much as each of its former per-line atoms was, not just the block's first.
            static sds DecaledLine = NULL;
            if( DecaledLine==NULL )
                DecaledLine = sdsempty();
            sdsclear(DecaledLine);
            for( int sp=0; sp<HAtom->m_Base.m_LeftMargin/space_glyph_width_px-1; ++sp )
                DecaledLine = sdscatlen(DecaledLine, " ", 1);
            sds WrappedLine = CTwBar_MultilineLineAt(_Bar, HAtom, Lines, h);
            if( WrappedLine!=NULL )
                DecaledLine = sdscatsds(DecaledLine, WrappedLine);
            Text = (const unsigned char *)DecaledLine;
            Len = (int)sdslen(DecaledLine);
        }
        // Rows 1..K-1 of a multiline-text atom's block (m_SubLine>0) are continuation
        // rows of the same variable - only the first row (m_SubLine==0) shows its label.
        // A "full_width" atom is exempt: its own wrapped text, not a one-time label, is
        // what the label column carries, so every row of its block has content to show.
        else if( _Bar->m_HierTags.items[h].m_SubLine>0 && !_Bar->m_HierTags.items[h].m_Var->m_FullWidth )
        {
            Text = NULL;
            Len = 0;
        }
        else if( _Bar->m_HierTags.items[h].m_Var->m_FullWidth )
        {
            // "full_width": no separate label - an atom shows its own value text through the
            // label column instead (empty for custom types, which correctly leaves their row
            // blank). A button has no value, so its caption goes there, drawn over its rect
            // (CTwBar_Draw draws full-width buttons before the labels). A group has no
            // textual value of its own, so its row stays blank too; whatever it does draw
            // (a color swatch) is widened in CTwBar_Draw.
            CTwVar *FWVar = _Bar->m_HierTags.items[h].m_Var;
            Text = NULL;
            Len = 0;
            if( !CTwVar_IsGroup(FWVar) && ((const CTwVarAtom *)FWVar)->m_Type==TW_TYPE_BUTTON )
            {
                const CTwVarAtom *FWButton = (const CTwVarAtom *)FWVar;
                if( FWButton->m_Val.m_Button.m_Separator!=1 )
                {
                    const sds Caption = sdslen(FWVar->m_Label)>0 ? FWVar->m_Label : FWVar->m_Name;
                    Text = (const unsigned char *)Caption;
                    Len = (int)sdslen(Caption);
                    CenterCaption = FWButton->m_Val.m_Button.m_Callback!=NULL; // an info line has no rect to centre in
                }
            }
            else if( !CTwVar_IsGroup(FWVar) && !IsSelfDrawnBlockVar(FWVar) )
            {
                static sds full_width_value_string = NULL;
                if( full_width_value_string==NULL )
                    full_width_value_string = sdsempty();
                CTwVarAtom *FWAtom = (CTwVarAtom *)FWVar;
                CTwVarAtom_ValueToString(FWAtom, &full_width_value_string);
                if( IsMultilineTextVar(FWVar) )
                {
                    // Unlike the help bar's text, this value and the bar width can both change
                    // between frames, so there is no one-time wrap width to cache against.
                    static CTwMultilineWrapCache full_width_wrap_cache = {0};
                    int WrapWidth = CTwMultilineWrapWidth(_Font, _GroupWidthMax - _Bar->m_HierTags.items[h].m_Level*group_indent_px);
                    const CSdsArray *Lines = CTwBar_MultilineWrapText(&full_width_wrap_cache, FWAtom, full_width_value_string, WrapWidth, _Font);
                    sds WrappedLine = CTwBar_MultilineLineAt(_Bar, FWAtom, Lines, h);
                    if( WrappedLine!=NULL )
                    {
                        Text = (const unsigned char *)WrappedLine;
                        Len = (int)sdslen(WrappedLine);
                    }
                }
                else
                {
                    Text = (const unsigned char *)full_width_value_string;
                    Len = (int)sdslen(full_width_value_string);
                }
            }
        }
        else
        {
            Len = (int)sdslen(_Bar->m_HierTags.items[h].m_Var->m_Label);
            if( Len>0 )
                Text = (const unsigned char *)(_Bar->m_HierTags.items[h].m_Var->m_Label);
            else
            {
                Text = (const unsigned char *)(_Bar->m_HierTags.items[h].m_Var->m_Name);
                Len = (int)sdslen(_Bar->m_HierTags.items[h].m_Var->m_Name);
            }
            AlignRight = _Bar->m_HierTags.items[h].m_Var->m_AlignRight;
        }
        x = 0;
        Etc = 0;
        tw_da_append(_Labels, sdsempty());  // add a new text line
        if( !CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) && ((const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Type==TW_TYPE_BUTTON && ((const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_ReadOnly && ((const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Val.m_Button.m_Callback!=NULL )
            tw_da_append(_Colors, _Bar->m_ColValTextRO); // special case for read-only buttons
        else
            tw_da_append(_Colors, _Bar->m_HierTags.items[h].m_Var->m_ColorPtr!=NULL ? *(_Bar->m_HierTags.items[h].m_Var->m_ColorPtr) : COLOR32_WHITE);
        color32 bg = _Bar->m_HierTags.items[h].m_Var->m_BgColorPtr!=NULL ? *(_Bar->m_HierTags.items[h].m_Var->m_BgColorPtr) : 0;
        tw_da_append(_BgColors, bg);
        if( _HasBgColors!=NULL && bg!=0 )
            *_HasBgColors = true;
        bool IsCustom = CTwVar_IsCustom(_Bar->m_HierTags.items[h].m_Var);
        if( !IsCustom )
        {
            sds *CurrentLabel = &_Labels->items[_Labels->count-1];
            if( _Bar->m_HierTags.items[h].m_Var->m_FullWidth )
                // Full row width, minus the indent spaces prepended below.
                label_width_limit_px = _GroupWidthMax - _Bar->m_HierTags.items[h].m_Level*group_indent_px;
            else if( CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) && ((const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var)->m_SummaryCallback==NULL )
                label_width_limit_px = _GroupWidthMax;
            else if( !CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) && ((const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Type==TW_TYPE_BUTTON )
            {
                if( ((const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Val.m_Button.m_Callback==NULL )
                    label_width_limit_px = _GroupWidthMax; // separator/info line: label may use the full row width
                else
                    // Interactive button: label is clipped to the normal atom label
                    // column, like every other variable type, since the button itself
                    // now fills the value column instead of squeezing next to the label.
                    label_width_limit_px = _AtomWidthMax;
            }
            //else if( _Bar->m_HighlightedLine==h && _Bar->m_DrawRotoBtn )
            //  label_width_limit_px = _AtomWidthMax - IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            else
                label_width_limit_px = _AtomWidthMax;
            if( space_glyph_width_px>0 )
                for( s=0; s<_Bar->m_HierTags.items[h].m_Level*group_indent_px; s+=space_glyph_width_px )
                {
                    char sp = ' ';
                    *CurrentLabel = sdscatlen(*CurrentLabel, &sp, 1);
                    x += space_glyph_width_px;
                }
            // A "full_width" atom with "lines=N" arrives already wrapped to fit, so clipping it
            // again against the ellipsis margin would truncate a correct line; bypass that the
            // same way help text does. Single-line full_width values have no such pre-wrap and
            // still clip normally, just against the wider label_width_limit_px set above.
            bool ClipBypass = _Bar->m_HierTags.items[h].m_Var->m_DontClip
                            || (_Bar->m_HierTags.items[h].m_Var->m_FullWidth && IsMultilineTextVar(_Bar->m_HierTags.items[h].m_Var));
            // Enum popup entries follow their list's "valuealign". The popup is sized
            // to its widest entry, and its labels are drawn group_indent_px+4 right of
            // the column the clip width is measured from (see the popup creation in
            // CTwBar_MouseButton), so that is the span the entries are aligned in. An
            // entry that does not fit falls through to the ordinary clip on the right.
            // A full-width button's caption is centred the same way, over the button rect,
            // which spans the whole label_width_limit_px from the indented row start.
            ETwTextAlign RowAlign = TW_ALIGN_LEFT;
            int align_span_px = label_width_limit_px - group_indent_px - 4 - x;
            int align_text_px = 0;
            if( _Bar->m_IsPopupList && _Bar->m_VarEnumLinkedToPopupList!=NULL )
                RowAlign = CTwVar_ValueAlign(&_Bar->m_VarEnumLinkedToPopupList->m_Base);
            else if( CenterCaption )
            {
                RowAlign = TW_ALIGN_CENTER;
                align_span_px = label_width_limit_px;
            }
            if( RowAlign!=TW_ALIGN_LEFT )
                for( i=0; i<Len; ++i )
                    align_text_px += _Font->m_CharWidth[(int)Text[i]];
            if( RowAlign!=TW_ALIGN_LEFT && align_text_px<=align_span_px )
            {
                TwAppendAlignPadding(CurrentLabel, align_span_px, align_text_px, RowAlign, _Font);
                *CurrentLabel = sdscatlen(*CurrentLabel, (const char *)Text, Len);
            }
            else if( AlignRight )
            {
                // "align_right": every row is drawn through one fixed-position DrawText call,
                // so per-row alignment can only be expressed through the string content - the
                // label is left-padded with spaces (the indentation idiom above) until its
                // right edge lands on the label column's right boundary. That boundary is the
                // same label_width_limit_px the left-aligned path clips against, minus the 3-space gap
                // CTwBar_ComputeLabelsWidth adds past the longest label when auto-fitting the
                // column: left-aligned labels never reach label_width_limit_px themselves, so reserving
                // that gap here too is what keeps a right-aligned label from butting up
                // against (or overlapping) the value column that starts right at label_width_limit_px.
                int DotWidth = _Font->m_CharWidth[(int)'.'];
                int available_text_width_px = label_width_limit_px-3*space_glyph_width_px-x;
                if( available_text_width_px<0 )
                    available_text_width_px = 0;
                int measured_label_width_px = 0;
                for( i=0; i<Len; ++i )
                    measured_label_width_px += _Font->m_CharWidth[(int)Text[i]];
                // Mirror image of the forward scan below: keep the trailing characters that
                // still fit alongside the ellipsis dots, and emit the dots first so an
                // oversized label reads "..end of label" instead of "start of label..".
                int FirstKept = 0;
                bool Truncated = ( measured_label_width_px>available_text_width_px && !ClipBypass );
                if( Truncated )
                {
                    int truncated_label_width_px = 0;
                    FirstKept = Len;
                    for( i=Len-1; i>=0; --i )
                    {
                        int cw = _Font->m_CharWidth[(int)Text[i]];
                        if( truncated_label_width_px+cw+NbEtc*DotWidth>available_text_width_px )
                            break;
                        truncated_label_width_px += cw;
                        FirstKept = i;
                    }
                    measured_label_width_px = NbEtc*DotWidth+truncated_label_width_px;
                }
                TwAppendPaddingPx(CurrentLabel, available_text_width_px-measured_label_width_px, _Font);
                if( Truncated )
                    for( int d=0; d<NbEtc; ++d )
                        *CurrentLabel = sdscatlen(*CurrentLabel, ".", 1);
                *CurrentLabel = sdscatlen(*CurrentLabel, (const char *)Text+FirstKept, Len-FirstKept);
            }
            else if( x+(NbEtc+2)*_Font->m_CharWidth[(int)'.']<label_width_limit_px || ClipBypass)
                for( i=0; i<Len; ++i )
                {
                    ch = (Etc==0) ? Text[i] : '.';
                    *CurrentLabel = sdscatlen(*CurrentLabel, &ch, 1);
                    x += _Font->m_CharWidth[(int)ch];
                    if( Etc>0 )
                    {
                        ++Etc;
                        if( Etc>NbEtc )
                            break;
                    }
                    else if( i<Len-2 && x+(NbEtc+2)*_Font->m_CharWidth[(int)'.']>=label_width_limit_px && !ClipBypass)
                        Etc = 1;
                }
        }
    }
}

//  ---------------------------------------------------------------------------

void CTwBar_ListValues(CTwBar *_Bar, CSdsArray *_Values, CColor32Array *_Colors, CColor32Array *_BgColors, const CTexFont *_Font, int _WidthMax)
{
    unsigned int fpuState = TwFPU_Save(); // force fpu precision

    const int NbEtc = 2;
    const CTwVarAtom *Atom = NULL;
    sds ValStr = sdsempty();
    int Len, i, x, Etc;
    const unsigned char *Text;
    unsigned char ch;
    bool ReadOnly;
    bool IsMax;
    bool IsMin;
    bool IsROText;
    bool HasBgColor;
    bool AcceptEdit;
    size_t SummaryMaxLength = max(_WidthMax/_Font->m_CharWidth[(int)'I'], 4);
    static CCharArray summary_scratch = {0};
    tw_da_resize(&summary_scratch, SummaryMaxLength+32);

    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
        if( !CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) || _Bar->m_IsHelpBar
            || (CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) && ((const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var)->m_SummaryCallback!=NULL) )
        {
            ReadOnly = true;
            IsMax = false;
            IsMin = false;
            IsROText = false;
            HasBgColor = true;
            AcceptEdit = false;
            if( !CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) )
            {
                Atom = (const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var;
                if( Atom->m_Base.m_FullWidth )
                    sdsclear(ValStr);   // not read: it is cleared below anyway
                else
                    CTwVarAtom_ValueToString(Atom, &ValStr);

                // Multiline-text widget (string atom with "lines=N" set): replace the full
                // value string with just this row's wrapped line. All K rows of one atom's
                // block appear as consecutive HierTag entries (see CTwBar_BrowseHierarchy),
                // so the wrap itself is computed once per block and cached. Skipped for a
                // "full_width" atom: CTwBar_ListLabels wraps it instead, at the wider
                // label-column width, and wrapping it twice would fight over the same cached
                // m_NbTextLines/m_FirstTextLine fields on the atom.
                if( IsMultilineValueVar(_Bar->m_HierTags.items[h].m_Var) && !Atom->m_Base.m_FullWidth )
                {
                    static CTwMultilineWrapCache value_wrap_cache = {0}; // persistent scratch, like summary_scratch above
                    CTwVarAtom *MLAtom = (CTwVarAtom *)Atom; // cached fields only, no value change
                    const CSdsArray *Lines = CTwBar_MultilineWrapText(&value_wrap_cache, MLAtom, ValStr, CTwMultilineWrapWidth(_Font, _WidthMax), _Font);
                    sds WrappedLine = CTwBar_MultilineLineAt(_Bar, MLAtom, Lines, h);
                    if( WrappedLine!=NULL )
                        ValStr = sdscpy(ValStr, WrappedLine);
                    else
                        sdsclear(ValStr);
                }
                if( !_Bar->m_IsHelpBar || (Atom->m_Type==TW_TYPE_SHORTCUT && (Atom->m_Val.m_Shortcut.m_Incr[0]>0 || Atom->m_Val.m_Shortcut.m_Decr[0]>0)) )
                    ReadOnly = Atom->m_ReadOnly;
                if( !Atom->m_NoSlider )
                {
                    double v, vmin, vmax;
                    v = CTwVarAtom_ValueToDouble(Atom);
                    CTwVarAtom_MinMaxStepToDouble(Atom, &vmin, &vmax, NULL);
                    IsMax = (v>=vmax);
                    IsMin = (v<=vmin);
                }
                if( Atom->m_Type==TW_TYPE_BOOLCPP || Atom->m_Type==TW_TYPE_BOOL8 || Atom->m_Type==TW_TYPE_BOOL16 || Atom->m_Type==TW_TYPE_BOOL32 )
                {
                    if (strcmp(ValStr, "1")==0)
                        ValStr = sdscpy(ValStr, TW_STR_CHECKED);
                    else if (strcmp(ValStr, "0")==0)
                        ValStr = sdscpy(ValStr, TW_STR_UNCHECKED);
                }
                if( Atom->m_Type==TW_TYPE_CDSTRING && Atom->m_SetCallback==NULL && g_TwMgr->m_CopyCDStringToClient==NULL )
                    IsROText = true;
                if( Atom->m_Type==TW_TYPE_HELP_ATOM || Atom->m_Type==TW_TYPE_HELP_GRP || Atom->m_Type==TW_TYPE_BUTTON || IsCustomType(Atom->m_Type) ) // (Atom->m_Type>=TW_TYPE_CUSTOM_BASE && Atom->m_Type<TW_TYPE_CUSTOM_BASE+(int)g_TwMgr->m_Customs.size()) )
                    HasBgColor = false;
                AcceptEdit = CTwBar_EditInPlaceAcceptVar(_Bar, Atom) || (Atom->m_Type==TW_TYPE_SHORTCUT);
            }
            else if(CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) && ((const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var)->m_SummaryCallback!=NULL)
            {
                const CTwVarGroup *Grp = (const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var;
                // force internal value update
                for( size_t v=0; v<Grp->m_Vars.count; v++ )
                    if( Grp->m_Vars.items[v]!=NULL && !CTwVar_IsGroup(Grp->m_Vars.items[v]) && Grp->m_Vars.items[v]->m_Visible )
                        CTwVarAtom_ValueToDouble((CTwVarAtom *)Grp->m_Vars.items[v]);

                summary_scratch.items[0] = '\0';
                if( Grp->m_SummaryCallback==CStruct_DefaultSummary )
                    Grp->m_SummaryCallback(&summary_scratch.items[0], SummaryMaxLength, Grp, Grp->m_SummaryClientData);
                else
                    Grp->m_SummaryCallback(&summary_scratch.items[0], SummaryMaxLength, Grp->m_StructValuePtr, Grp->m_SummaryClientData);
                ValStr = sdscpy(ValStr, (const char *)(&summary_scratch.items[0]));
            }
            else
            {
                sdsclear(ValStr);    // is a group in the help bar
                HasBgColor = false;
            }
            if( _Bar->m_HierTags.items[h].m_Var->m_FullWidth )
                sdsclear(ValStr); // shown via the label column instead - see CTwBar_ListLabels
            Len = (int)sdslen(ValStr);
            Text = (const unsigned char *)(ValStr);
            x = 0;
            Etc = 0;
            tw_da_append(_Values, sdsempty());  // add a new text line
            if( ReadOnly || (IsMin && IsMax) || IsROText )
                tw_da_append(_Colors, _Bar->m_ColValTextRO);
            else if( IsMin )
                tw_da_append(_Colors, _Bar->m_ColValMin);
            else if( IsMax )
                tw_da_append(_Colors, _Bar->m_ColValMax);
            else if( !AcceptEdit )
                tw_da_append(_Colors, _Bar->m_ColValTextNE);
            else
                tw_da_append(_Colors, _Bar->m_ColValText);
            if( !HasBgColor )
                tw_da_append(_BgColors, (color32)0x00000000);
            else if( IsMultilineValueVar(_Bar->m_HierTags.items[h].m_Var) )
                tw_da_append(_BgColors, (color32)0x00000000); // drawn as one continuous rect in CTwBar_Draw instead - avoids an m_LineSep-tall gap splitting the wrapped paragraph
            else if( _Bar->m_HierTags.items[h].m_Var->m_FullWidth )
                tw_da_append(_BgColors, (color32)0x00000000); // no background at the narrow value-column position the now-blank value text no longer occupies
            else if( CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) )
            {
                const CTwVarGroup *Grp = (const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var;
                // if typecolor set bgcolor
                if( Grp->m_SummaryCallback==CColorExt_SummaryCB )
                    tw_da_append(_BgColors, (color32)0xff000000);
                else
                    tw_da_append(_BgColors, _Bar->m_ColStructBg);
            }
            else
                tw_da_append(_BgColors, _Bar->m_ColValBg);

            sds *CurrentValue = &_Values->items[_Values->count-1];
            int wmax = _WidthMax;
            if( _Bar->m_HighlightedLine==h && _Bar->m_DrawRotoBtn )
                wmax -= 3*IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            else if( _Bar->m_HighlightedLine==h && _Bar->m_DrawIncrDecrBtn )
                wmax -= 2*IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            else if( _Bar->m_HighlightedLine==h && _Bar->m_DrawListBtn )
                wmax -= 1*IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            else if( _Bar->m_HighlightedLine==h && _Bar->m_DrawBoolBtn )
                wmax -= 1*IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            for( i=0; i<Len; ++i )
            {
                ch = (Etc==0) ? Text[i] : '.';
                *CurrentValue = sdscatlen(*CurrentValue, &ch, 1);
                x += _Font->m_CharWidth[(int)ch];
                if( Etc>0 )
                {
                    ++Etc;
                    if( Etc>NbEtc )
                        break;
                }
                else if( i<Len-2 && x+(NbEtc+2)*(_Font->m_CharWidth[(int)'.'])>=wmax )
                    Etc = 1;
            }
            // "valuealign": a value that fits is shifted inside the value column;
            // one clipped with ".." already spans it. Values drawn other than as
            // one line of text (buttons, custom types, multiline text, help) keep
            // their place.
            ETwTextAlign Align = CTwVar_ValueAlign(_Bar->m_HierTags.items[h].m_Var);
            if( Etc==0 && Align!=TW_ALIGN_LEFT && HasBgColor && !IsMultilineValueVar(_Bar->m_HierTags.items[h].m_Var) )
            {
                sds Aligned = sdsempty();
                TwAppendAlignPadding(&Aligned, wmax, x, Align, _Font);
                Aligned = sdscatsds(Aligned, *CurrentValue);
                sdsfree(*CurrentValue);
                *CurrentValue = Aligned;
            }
        }
        else
        {
            tw_da_append(_Values, sdsempty());  // add a new empty line
            tw_da_append(_Colors, (color32)COLOR32_BLACK);
            tw_da_append(_BgColors, (color32)0x00000000);
        }
    sdsfree(ValStr);
    TwFPU_Restore(fpuState);
}

//  ---------------------------------------------------------------------------

int CTwBar_ComputeLabelsWidth(CTwBar *_Bar, const CTexFont *_Font)
{
    int Len, i, x, s;
    const unsigned char *Text;
    int LabelsWidth = 0;    
    int space_glyph_width_px = _Font->m_CharWidth[(int)' '];
    int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;

    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
    {
        Len = (int)sdslen(_Bar->m_HierTags.items[h].m_Var->m_Label);
        if( Len>0 )
            Text = (const unsigned char *)(_Bar->m_HierTags.items[h].m_Var->m_Label);
        else
        {
            Text = (const unsigned char *)(_Bar->m_HierTags.items[h].m_Var->m_Name);
            Len = (int)sdslen(_Bar->m_HierTags.items[h].m_Var->m_Name);
        }
        x = 0;
        bool IsCustom = CTwVar_IsCustom(_Bar->m_HierTags.items[h].m_Var);
        if( !IsCustom )
        {
            if( space_glyph_width_px>0 )
                for( s=0; s<_Bar->m_HierTags.items[h].m_Level*group_indent_px; s+=space_glyph_width_px )
                    x += space_glyph_width_px;
            for( i=0; i<Len; ++i )
                x += _Font->m_CharWidth[(int)Text[i]];
            x += 3*space_glyph_width_px; // add little margin
        }
        if (x > LabelsWidth)
            LabelsWidth = x;
    }

    return LabelsWidth;
}

int CTwBar_ComputeValuesWidth(CTwBar *_Bar, const CTexFont *_Font)
{
    unsigned int fpuState = TwFPU_Save(); // force fpu precision

    const CTwVarAtom *Atom = NULL;
    sds ValStr = sdsempty();
    int Len, i, x;
    int space_glyph_width_px = _Font->m_CharWidth[(int)' '];
    const unsigned char *Text;
    int ValuesWidth = 0;

    int nh = (int)_Bar->m_HierTags.count;
    for( int h=0; h<nh; ++h )
        if( !CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) )
        {
            Atom = (const CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var;
            // A "full_width" atom's value renders through the label column, never here, so it
            // must not inflate this auto-fit width. A bar holding only full_width atoms lands
            // at ValuesWidth==0 by design: all horizontal space goes to the label column,
            // maximizing their own wrap width.
            if( Atom->m_Base.m_FullWidth )
                continue;
            CTwVarAtom_ValueToString(Atom, &ValStr);

            Len = (int)sdslen(ValStr);
            Text = (const unsigned char *)(ValStr);
            x = 0;
            for( i=0; i<Len; ++i )
                x += _Font->m_CharWidth[(int)Text[i]];
            x += 2*space_glyph_width_px; // add little margin
            if (x > ValuesWidth)
                ValuesWidth = x;
        }

    sdsfree(ValStr);
    TwFPU_Restore(fpuState);
    return ValuesWidth;
}

//  ---------------------------------------------------------------------------

// The title's S button (edge snapping on/off) exists only while snapping is
// enabled globally, and only on bars the user can drag.
static bool CTwBar_ShowsSnapButton(const CTwBar *_Bar)
{
    return g_TwMgr->m_SnapDistance>0 && _Bar->m_Movable && !_Bar->m_IsPopupList;
}

// Width, in title-height cells, of the title's left button column: the resize
// corner and F, plus S when shown. The centred title text reserves the same
// width on each side.
static int CTwBar_TitleLeftCells(const CTwBar *_Bar)
{
    return CTwBar_ShowsSnapButton(_Bar) ? 3 : 2;
}

// Left edges, bar-relative, of the S and minimize buttons (F's is a font height
// plus 2). Their boxes are 2 pixels wider than a font-height cell allows: S sits
// a title height after F, and minimize keeps its right edge. S's mouse cell, a
// font height wide, starts 2 pixels before its box; minimize's starts at its box
// and ends at the top-right resize corner.
static int CTwBar_SnapButtonX(const CTwBar *_Bar)
{
    return 2*_Bar->m_Font->m_CharHeight+4;
}

static int CTwBar_MinimizeButtonX(const CTwBar *_Bar)
{
    return _Bar->m_Width-2*_Bar->m_Font->m_CharHeight-2;
}

// Where, bar-relative, the draggable part of the title starts: after F's cell,
// or S's when shown. It ends where the minimize button starts.
static int CTwBar_TitleDragX0(const CTwBar *_Bar)
{
    int h = _Bar->m_Font->m_CharHeight;
    return CTwBar_ShowsSnapButton(_Bar) ? CTwBar_SnapButtonX(_Bar)-2+h : 2*h;
}

static bool CTwBar_InSnapButton(const CTwBar *_Bar, int _X, int _Y)
{
    int h = _Bar->m_Font->m_CharHeight;
    int x0 = _Bar->m_PosX+CTwBar_SnapButtonX(_Bar)-2;
    return CTwBar_ShowsSnapButton(_Bar) && _X>=x0 && _X<x0+h && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+h;
}

// Whether window column _X is in the minimize button's mouse cell, or in the
// draggable part of the title. The callers test the rows.
static bool CTwBar_InMinimizeColumns(const CTwBar *_Bar, int _X)
{
    return _X>=_Bar->m_PosX+CTwBar_MinimizeButtonX(_Bar) && _X<_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight;
}

static bool CTwBar_InTitleDragColumns(const CTwBar *_Bar, int _X)
{
    return _X>=_Bar->m_PosX+CTwBar_TitleDragX0(_Bar) && _X<_Bar->m_PosX+CTwBar_MinimizeButtonX(_Bar);
}

// The narrowest a bar may be, its tab rail included. CTwBar_Update keeps a
// resizable bar to it, and CTwBar_ResizeEnd's snapping does not go below it.
static int CTwBar_MinWidth(const CTwBar *_Bar)
{
    return 8*_Bar->m_Font->m_CharHeight+CTwBar_TabRailWidth(_Bar);
}

// One snapping candidate for CTwBar_SnapDelta: moving the edges by _Delta. Kept if it
// is within _Dist, strictly nearer than the best so far (so the first found wins a
// tie), and - for a contained bar - does not put a moving edge outside the window.
static void SnapConsider(int _Delta, int _Dist, bool _Contained, int _Lo, int _Hi, bool _MoveLo, bool _MoveHi, int _Extent, int *_Best, bool *_Found)
{
    if( abs(_Delta)>_Dist || (*_Found && abs(_Delta)>=abs(*_Best)) )
        return;
    if( _Contained && ((_MoveLo && _Lo+_Delta<0) || (_MoveHi && _Hi+_Delta>_Extent)) )
        return;
    *_Best = _Delta;
    *_Found = true;
}

// Snaps one axis of a bar being dragged (_Lo and _Hi both true: the bar moves) or
// resized (only the edge being pulled). _Free is the bar's unsnapped rectangle
// {x0, y0, x1, y1} (x1, y1 exclusive), _Axis 0 for X, 1 for Y. Returns how far to
// move the moving edge(s), 0 when nothing is within _Dist. Candidates, nearest wins,
// the first found on a tie:
// - the window: the low edge to 0, the high edge to the window's extent;
// - another visible, expanded bar O, flush against it (our low edge to O's high
//   edge, our high edge to O's low edge), when the two overlap on the other axis,
//   give or take _Dist;
// - O's same edge (low to low, high to high), when on the other axis the two touch,
//   give or take _Dist. A bar placed next to another thus lines up with its corner
//   only when it is already that close to it.
static int CTwBar_SnapDelta(const CTwBar *_Bar, const int _Free[4], int _Axis, bool _Lo, bool _Hi, int _Dist)
{
    if( _Dist<=0 )
        return 0;
    const int a = _Axis, b = 1-_Axis;
    const int lo = _Free[a], hi = _Free[a+2];
    const int otherLo = _Free[b], otherHi = _Free[b+2];
    const int extent = (a==0) ? g_TwMgr->m_WndWidth : g_TwMgr->m_WndHeight;
    const bool contained = _Bar->m_Contained;
    int best = 0;
    bool found = false;

    if( _Lo )
        SnapConsider(0-lo, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);
    if( _Hi )
        SnapConsider(extent-hi, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);

    for( size_t i=0; i<g_TwMgr->m_Bars.count; ++i )
    {
        const CTwBar *o = (const CTwBar *)g_TwMgr->m_Bars.items[i];
        if( o==NULL || o==_Bar || !o->m_Visible || CTwBar_IsMinimized(o) || o->m_IsPopupList )
            continue;
        const int r[4] = { o->m_PosX, o->m_PosY, o->m_PosX+o->m_Width, o->m_PosY+o->m_Height };
        bool overlap = otherLo<=r[b+2]+_Dist && otherHi>=r[b]-_Dist;
        bool touch = abs(otherLo-r[b+2])<=_Dist || abs(otherHi-r[b])<=_Dist;
        if( overlap )
        {
            if( _Lo )
                SnapConsider(r[a+2]-lo, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);
            if( _Hi )
                SnapConsider(r[a]-hi, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);
        }
        if( touch )
        {
            if( _Lo )
                SnapConsider(r[a]-lo, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);
            if( _Hi )
                SnapConsider(r[a+2]-hi, _Dist, contained, lo, hi, _Lo, _Hi, extent, &best, &found);
        }
    }
    return best;
}

// Snap distance in effect for _Bar: 0 when it or the manager has snapping off.
static int CTwBar_SnapDistance(const CTwBar *_Bar)
{
    return _Bar->m_Snap ? g_TwMgr->m_SnapDistance : 0;
}

// Corner resizing keeps the unsnapped rectangle in m_ResizeFree, as dragging keeps
// m_DragFreeX/Y, so a snapped edge comes off once the pointer has travelled past the
// snap distance. Start: on button press. Begin: before a resize branch applies the
// mouse motion (it then works on the unsnapped geometry). End: after it, snapping the
// edges being pulled. With snapping off, Begin and End change nothing.
static void CTwBar_ResizeStart(CTwBar *_Bar)
{
    _Bar->m_ResizeFree[0] = _Bar->m_PosX;
    _Bar->m_ResizeFree[1] = _Bar->m_PosY;
    _Bar->m_ResizeFree[2] = _Bar->m_PosX+_Bar->m_Width;
    _Bar->m_ResizeFree[3] = _Bar->m_PosY+_Bar->m_Height;
}

static void CTwBar_ResizeBegin(CTwBar *_Bar)
{
    if( CTwBar_SnapDistance(_Bar)<=0 )
        return;
    _Bar->m_PosX = _Bar->m_ResizeFree[0];
    _Bar->m_PosY = _Bar->m_ResizeFree[1];
    _Bar->m_Width = _Bar->m_ResizeFree[2]-_Bar->m_ResizeFree[0];
    _Bar->m_Height = _Bar->m_ResizeFree[3]-_Bar->m_ResizeFree[1];
}

// _Left/_Top: the left and top edges are pulled (else the right and bottom ones).
static void CTwBar_ResizeEnd(CTwBar *_Bar, bool _Left, bool _Top)
{
    CTwBar_ResizeStart(_Bar);   // the branch's result is the new unsnapped rectangle
    int dist = CTwBar_SnapDistance(_Bar);
    if( dist<=0 )
        return;
    const int *f = _Bar->m_ResizeFree;
    // The smallest size CTwBar_Update allows; a snap that would go below it is skipped.
    const int minSize[2] = { CTwBar_MinWidth(_Bar), 5*_Bar->m_Font->m_CharHeight };
    const bool lowEdge[2] = { _Left, _Top };
    int r[4] = { f[0], f[1], f[2], f[3] };
    for( int a=0; a<2; ++a )
    {
        int d = CTwBar_SnapDelta(_Bar, f, a, lowEdge[a], !lowEdge[a], dist);
        int e = lowEdge[a] ? a : a+2;
        if( d!=0 && (r[a+2]-r[a]) + (lowEdge[a] ? -d : d) >= minSize[a] )
            r[e] += d;
    }
    _Bar->m_PosX = r[0];
    _Bar->m_PosY = r[1];
    _Bar->m_Width = r[2]-r[0];
    _Bar->m_Height = r[3]-r[1];
    if( _Bar->m_ValuesWidthRatio>0 )
        _Bar->m_ValuesWidth = (int)(_Bar->m_ValuesWidthRatio * _Bar->m_Width + 0.5);
}

static int ClampText(sds *_Text, const CTexFont *_Font, int _WidthMax)
{
    int Len = (int)sdslen(*_Text);
    unsigned char ch;
    int Width = 0;
    int i;
    for( i=0; i<Len; ++i )
    {
        ch = (*_Text)[i];
        if( i<Len-1 && Width+_Font->m_CharWidth[(int)'.']>=_WidthMax )
            break;
        Width += _Font->m_CharWidth[ch];
    }
    if( i<Len ) // clamp
    {
        size_t curLen = sdslen(*_Text);
        size_t newLen = (size_t)(i+2);
        if( newLen>curLen )
            *_Text = sdsMakeRoomFor(*_Text, newLen-curLen);
        (*_Text)[i+0] = '.';
        (*_Text)[i+1] = '.';
        (*_Text)[newLen] = '\0';
        sdssetlen(*_Text, newLen);
        Width += 2*_Font->m_CharWidth[(int)'.'];
    }
    return Width;
}

//  ---------------------------------------------------------------------------

CCustomRecord *CTwBar_CustomMap_Find(CTwBar *_Bar, CStructProxy *_Key)
{
    for( size_t i=0; i<_Bar->m_CustomRecords.count; ++i )
        if( _Bar->m_CustomRecords.items[i].m_Key==_Key )
            return &_Bar->m_CustomRecords.items[i].m_Value;
    return NULL;
}

//  ---------------------------------------------------------------------------

// Defined with the RotoSlider drawing code, also used for the [o] button.
static void DrawDisc(int _X, int _Y, int _Diameter, color32 _Color);

// Draws one glyph centred in the rectangle (_X0,_Y0)-(_X1,_Y1), inclusive.
// Vertically it is the capital height, not the whole text cell, that is
// centred, so the glyph does not sit high in the box.
static void CTwBar_DrawGlyphInRect(CTwBar *_Bar, enum ETwGlyph _Glyph, int _X0, int _Y0, int _X1, int _Y1, color32 _Color)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    const CTexFont *font = _Bar->m_Font;
    unsigned char ch = (unsigned char)g_GlyphStrings[_Glyph][0];
    int x = _X0 + (_X1-_X0+1 - font->m_CharWidth[ch])/2;
    int y = _Y0 + (_Y1-_Y0+1)/2 - (font->m_Baseline - font->m_CapHeight/2);
    Gr->DrawText(Gr, _Bar->m_GlyphTextObj[_Glyph], x, y, _Color, 0);
}

// One button letter centred on the square button box whose top-left corner is
// (_Xm,_Ym) and whose side is _Wm, as the button frames are drawn.
static void CTwBar_DrawButtonGlyph(CTwBar *_Bar, enum ETwGlyph _Glyph, int _Xm, int _Ym, int _Wm, color32 _Color)
{
    CTwBar_DrawGlyphInRect(_Bar, _Glyph, _Xm, _Ym, _Xm+_Wm+1, _Ym+_Wm, _Color);
}

// Rows of the tab rail the tabs and arrows go in, bar-relative: under the title,
// down to 2 rows above the lines of the bottom-left resize corner.
static void CTwBar_TabRailRows(const CTwBar *_Bar, int *_Y0, int *_Y1)
{
    *_Y0 = _Bar->m_Style.geometry.title_height_px + _Bar->m_Style.geometry.tab_gap_px;
    *_Y1 = _Bar->m_Height - _Bar->m_Font->m_CharHeight + 1;
}

// Rebuilds the tabs of a tabbed bar: which there are, the page shown, their names
// turned to read bottom to top, and where they go on the rail. Called by
// CTwBar_Update before the rows are listed, between BeginDraw and EndDraw.
static void CTwBar_UpdateTabs(CTwBar *_Bar)
{
    for( size_t t=0; t<_Bar->m_TabNames.count; ++t )
        sdsfree(_Bar->m_TabNames.items[t]);
    _Bar->m_TabNames.count = 0;
    _Bar->m_TabLengths.count = 0;
    _Bar->m_ShownTab = -1;
    memset(&_Bar->m_TabRail, 0, sizeof(_Bar->m_TabRail));
    if( !CTwBar_IsTabbed(_Bar) )
        return;

    CTwVarGroup_CollectTabs(&_Bar->m_VarRoot, NULL, &_Bar->m_TabNames);
    _Bar->m_ShownTab = ShownTabIndex(&_Bar->m_TabNames, _Bar->m_ActiveTab);
    int n = (int)_Bar->m_TabNames.count;

    ITwGraph *Gr = g_TwMgr->m_Graph;
    const TwStyleGeometry *G = &_Bar->m_Style.geometry;
    int side = G->tab_rail_width_px, gap = G->tab_gap_px, pad = G->tab_pad_px;
    int y0, y1;
    CTwBar_TabRailRows(_Bar, &y0, &y1);
    // A name too long for the rail with both arrows shown is cut short.
    int maxText = max(y1-y0 - 2*(side+gap) - 2*pad, _Bar->m_Font->m_CharHeight);
    while( _Bar->m_TabTextObjs.count<(size_t)n )
        tw_da_append(&_Bar->m_TabTextObjs, Gr->NewTextObj(Gr));
    tw_da_resize(&_Bar->m_TabY0, (size_t)n);
    for( int t=0; t<n; ++t )
    {
        sds Name = sdsdup(_Bar->m_TabNames.items[t]);
        int Width = ClampText(&Name, _Bar->m_Font, maxText);
        const char *NameC = Name;
        Gr->BuildText(Gr, _Bar->m_TabTextObjs.items[t], &NameC, NULL, NULL, 1, _Bar->m_Font, 0, 0);
        Gr->RotateText(Gr, _Bar->m_TabTextObjs.items[t]);
        sdsfree(Name);
        tw_da_append(&_Bar->m_TabLengths, Width+2*pad);
        _Bar->m_TabY0.items[t] = 0;
    }

    const int *len = _Bar->m_TabLengths.items;
    if( _Bar->m_TabFollow )
        _Bar->m_FirstTab = TwTabRail_ScrollToShow(y0, y1, side, gap, len, n, _Bar->m_FirstTab, _Bar->m_ShownTab);
    _Bar->m_TabFollow = false;
    _Bar->m_FirstTab = TwTabRail_ClampFirst(y0, y1, side, gap, len, n, _Bar->m_FirstTab);
    TwTabRail_Layout(y0, y1, side, gap, len, n, _Bar->m_FirstTab, _Bar->m_TabY0.items, &_Bar->m_TabRail);
}

void CTwBar_Update(CTwBar *_Bar)
{
    assert(_Bar->m_UpToDate==false);
    assert(_Bar->m_Font);
    ITwGraph *Gr = g_TwMgr->m_Graph;

    if( g_TwMgr->m_WndWidth<=0 || g_TwMgr->m_WndHeight<=0 )
        return; // graphic window is not ready

    bool DoEndDraw = false;
    if( !Gr->IsDrawing(Gr) )
    {
        Gr->BeginDraw(Gr, g_TwMgr->m_WndWidth, g_TwMgr->m_WndHeight);
        DoEndDraw = true;
    }

    bool ValuesWidthFit = false;
    if( _Bar->m_ValuesWidth==VALUES_WIDTH_FIT )
    {
        ValuesWidthFit = true;
        _Bar->m_ValuesWidth = 0;
    }
    int vpx, vpy, vpw, vph;
    vpx = 0;
    vpy = 0;
    vpw = g_TwMgr->m_WndWidth;
    vph = g_TwMgr->m_WndHeight;
    if( !_Bar->m_IsMinimized && vpw>0 && vph>0 )
    {
        bool Modif = false;
        if( _Bar->m_Resizable )
        {
            if( _Bar->m_Width>vpw && _Bar->m_Contained )
            {
                _Bar->m_Width = vpw;
                Modif = true;
            }
            if( _Bar->m_Width<CTwBar_MinWidth(_Bar) )
            {
                _Bar->m_Width = CTwBar_MinWidth(_Bar);
                Modif = true;
            }
            if( _Bar->m_Height>vph && _Bar->m_Contained )
            {
                _Bar->m_Height = vph;
                Modif = true;
            }
            if( _Bar->m_Height<5*_Bar->m_Font->m_CharHeight )
            {
                _Bar->m_Height = 5*_Bar->m_Font->m_CharHeight;
                Modif = true;
            }
        }
        if( _Bar->m_Movable && _Bar->m_Contained )
        {
            if( _Bar->m_PosX+_Bar->m_Width>vpx+vpw )
                _Bar->m_PosX = vpx+vpw-_Bar->m_Width;
            if( _Bar->m_PosX<vpx )
                _Bar->m_PosX = vpx;
            if( _Bar->m_PosY+_Bar->m_Height>vpy+vph )
                _Bar->m_PosY = vpy+vph-_Bar->m_Height;
            if( _Bar->m_PosY<vpy )
                _Bar->m_PosY = vpy;
        }
        if( _Bar->m_ValuesWidth<2*_Bar->m_Font->m_CharHeight )
        {
            _Bar->m_ValuesWidth = 2*_Bar->m_Font->m_CharHeight;
            Modif = true;
        }
        if( _Bar->m_ValuesWidth>_Bar->m_Width-4*_Bar->m_Font->m_CharHeight-CTwBar_TabRailWidth(_Bar) )
        {
            _Bar->m_ValuesWidth = _Bar->m_Width-4*_Bar->m_Font->m_CharHeight-CTwBar_TabRailWidth(_Bar);
            Modif = true;
        }
        if (ValuesWidthFit)
            Modif = true;
        if( Modif && _Bar->m_IsHelpBar )
        {
            g_TwMgr->m_HelpBarNotUpToDate = true;
            g_TwMgr->m_KeyPressedBuildText = true;
            g_TwMgr->m_InfoBuildText = true;
        }
    }

    CTwBar_UpdateColors(_Bar);

    // update geometry relatively to (_Bar->m_PosX, _Bar->m_PosY)
    if( !_Bar->m_IsPopupList )
    {
        //_Bar->m_VarX0 = 2*_Bar->m_Font->m_CharHeight+_Bar->m_Sep;
        _Bar->m_VarX0 = CTwBar_TabRailWidth(_Bar) + _Bar->m_Style.geometry.content_left_inset_px + (_Bar->m_Sep-1);
        //_Bar->m_VarX2 = _Bar->m_Width - 4;
        _Bar->m_VarX2 = _Bar->m_Width - _Bar->m_Style.geometry.content_right_inset_px - (_Bar->m_Sep-1);
        _Bar->m_VarX1 = _Bar->m_VarX2 - _Bar->m_ValuesWidth;
    }
    else
    {
        //_Bar->m_VarX0 = _Bar->m_Font->m_CharHeight+6+_Bar->m_Sep;
        _Bar->m_VarX0 = 2;
        //_Bar->m_VarX2 = _Bar->m_Width - 4;
        _Bar->m_VarX2 = _Bar->m_Width - _Bar->m_Font->m_CharHeight - _Bar->m_Sep-2;
        _Bar->m_VarX1 = _Bar->m_VarX2;
    }
    if( _Bar->m_VarX1<_Bar->m_VarX0+32 )
        _Bar->m_VarX1 = _Bar->m_VarX0+32;
    if( _Bar->m_VarX1>_Bar->m_VarX2 )
        _Bar->m_VarX1 = _Bar->m_VarX2;
    if( !_Bar->m_IsPopupList )
    {
        _Bar->m_VarY0 = _Bar->m_Style.geometry.content_top_inset_px + (_Bar->m_Sep-1);
        _Bar->m_VarY1 = _Bar->m_Height-_Bar->m_Style.geometry.content_bottom_inset_px - (_Bar->m_Sep-1);
        _Bar->m_VarY2 = _Bar->m_Height-1;
    }
    else
    {
        _Bar->m_VarY0 = 4;
        _Bar->m_VarY1 = _Bar->m_Height-2-_Bar->m_Sep;
        _Bar->m_VarY2 = _Bar->m_Height-1;
    }

    CTwBar_UpdateTabs(_Bar);

    int visible_row_count = (_Bar->m_VarY1-_Bar->m_VarY0+1)/(_Bar->m_Font->m_CharHeight+_Bar->m_LineSep);
    if( visible_row_count<= 0 )
        visible_row_count = 1;
    _Bar->m_Layout.row_height_px = _Bar->m_Font->m_CharHeight + _Bar->m_LineSep;
    if( !_Bar->m_IsMinimized )
    {
        int LineNum = 0;
        CTwBar_BrowseHierarchy(_Bar, &LineNum, 0, &_Bar->m_VarRoot.m_Base, NULL, _Bar->m_FirstLine, _Bar->m_FirstLine+visible_row_count); // add a dummy tag at the end to avoid wrong 'tag-closing' problems
        if( (int)_Bar->m_HierTags.count>visible_row_count )
            tw_da_resize(&_Bar->m_HierTags, (size_t)visible_row_count); // remove the last dummy tag
        _Bar->m_NbHierLines = LineNum;
        _Bar->m_NbDisplayedLines = (int)_Bar->m_HierTags.count;

        if( ValuesWidthFit )
        {
            _Bar->m_ValuesWidth = CTwBar_ComputeValuesWidth(_Bar, _Bar->m_Font);
            if( _Bar->m_ValuesWidth<2*_Bar->m_Font->m_CharHeight )
                _Bar->m_ValuesWidth = 2*_Bar->m_Font->m_CharHeight; // enough to draw buttons
            if( _Bar->m_ValuesWidth>_Bar->m_VarX2 - _Bar->m_VarX0 )
                _Bar->m_ValuesWidth = max(_Bar->m_VarX2 - _Bar->m_VarX0 - _Bar->m_Font->m_CharHeight, 0);
            _Bar->m_VarX1 = _Bar->m_VarX2 - _Bar->m_ValuesWidth;
            if( _Bar->m_VarX1<_Bar->m_VarX0+32 )
                _Bar->m_VarX1 = _Bar->m_VarX0+32;
            if( _Bar->m_VarX1>_Bar->m_VarX2 )
                _Bar->m_VarX1 = _Bar->m_VarX2;
            _Bar->m_ValuesWidth = _Bar->m_VarX2 - _Bar->m_VarX1;
        }
    }

    // scroll bar
    int y0 = _Bar->m_PosY+_Bar->m_VarY0;
    int y1 = _Bar->m_PosY+_Bar->m_VarY1;
    int x0 = _Bar->m_PosX+2;
    int x1 = _Bar->m_PosX+_Bar->m_Font->m_CharHeight-2;
    if( ((x0+x1)&1)==1 )
        x1 += 1;
    int w  = x1-x0+1;
    int h  = y1-y0-2*w;
    int hscr = (_Bar->m_NbHierLines>0) ? ((h*_Bar->m_NbDisplayedLines)/_Bar->m_NbHierLines) : h;
    if( hscr<=4 )
        hscr = 4;
    if( hscr>h )
        hscr = h;
    int yscr = (_Bar->m_NbHierLines>0) ? ((h*_Bar->m_FirstLine)/_Bar->m_NbHierLines) : 0;
    if( yscr<=0 )
        yscr = 0;
    if( yscr>h-4 )
        yscr = h-4;
    if( yscr+hscr>h )
        hscr = h-yscr;
    if( hscr>h )
        hscr = h;
    if( hscr<=4 )
        hscr = 4;
    _Bar->m_ScrollYW = w;
    _Bar->m_ScrollYH = h;
    _Bar->m_ScrollY0 = y0+w+yscr;
    _Bar->m_ScrollY1 = y0+w+yscr+hscr;

    // Widget-local scrollbar thumbs for multiline-text atoms: same thumb-size/position
    // formula as the bar's own scrollbar just above, scoped to each atom's own reserved
    // row-span instead of the whole bar. Computed for every block that starts in the
    // visible HierTags window; whether the resulting scrollbar is actually drawn and
    // interactive is decided separately, by CTwBar_MultilineNeedsScrollbar.
    {
        int nhml = (int)_Bar->m_HierTags.count;
        for( int hml=0; hml<nhml; ++hml )
        {
            CTwVarAtom *MLAtom = CTwBar_MultilineAtomAtLine(_Bar, hml);
            if( MLAtom==NULL )
                continue;

            int by0, by1;
            CTwBar_MultilineBlockY(_Bar, hml, &by0, &by1);
            CTwBar_MultilineUpdateScrollThumb(_Bar, &MLAtom->m_Val.m_Multiline, by0, by1);
        }
    }

    // Build title
    sds Title = sdsempty();
    if( sdslen(_Bar->m_Label)>0 )
        Title = sdscpy(Title, _Bar->m_Label);
    else
        Title = sdscpy(Title, _Bar->m_Name);
    // The title is centred, so the left button column is reserved on both
    // sides, plus one cell for the right-hand buttons beyond that.
    int titleReserve = 2*CTwBar_TitleLeftCells(_Bar)+1;
    _Bar->m_TitleWidth = ClampText(&Title, _Bar->m_Font, (!_Bar->m_IsMinimized)?(_Bar->m_Width-titleReserve*_Bar->m_Font->m_CharHeight):(16*_Bar->m_Font->m_CharHeight));
    const char *TitleC = Title;
    Gr->BuildText(Gr, _Bar->m_TitleTextObj, &TitleC, NULL, NULL, 1, _Bar->m_Font, 0, 0);
    sdsfree(Title);

    for( int g=0; g<TW_NUM_GLYPHS; ++g )
        Gr->BuildText(Gr, _Bar->m_GlyphTextObj[g], &g_GlyphStrings[g], NULL, NULL, 1, _Bar->m_Font, 0, 0);

    if( !_Bar->m_IsMinimized )
    {
        // Build labels
        CSdsArray    Labels = {0};
        CColor32Array Colors = {0};
        CColor32Array BgColors = {0};
        bool HasBgColors = false;
        CTwBar_ListLabels(_Bar, &Labels, &Colors, &BgColors, &HasBgColors, _Bar->m_Font, _Bar->m_VarX1-_Bar->m_VarX0, _Bar->m_VarX2-_Bar->m_VarX0);
        assert( Labels.count==Colors.count && Labels.count==BgColors.count );
        if( Labels.count>0 )
            Gr->BuildText(Gr, _Bar->m_LabelsTextObj, (const char * const *)Labels.items, Colors.items, BgColors.items, (int)Labels.count, _Bar->m_Font, _Bar->m_LineSep, HasBgColors ? _Bar->m_VarX1-_Bar->m_VarX0-_Bar->m_Font->m_CharHeight+2 : 0);
        else
            Gr->BuildText(Gr, _Bar->m_LabelsTextObj, NULL, NULL, NULL, 0, _Bar->m_Font, _Bar->m_LineSep, 0);

        // Should draw click button?
        _Bar->m_DrawClickBtn    = ( _Bar->m_VarX2-_Bar->m_VarX1>4*IncrBtnWidth(_Bar->m_Font->m_CharHeight)
                              && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count
                              && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL 
                              && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)
                              && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly
                              && (    ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BUTTON ));
                            //     || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOLCPP
                            //     || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL8
                            //     || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL16
                            //     || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL32 ));

        // Should draw [-/+] button?
        _Bar->m_DrawIncrDecrBtn = ( _Bar->m_VarX2-_Bar->m_VarX1>5*IncrBtnWidth(_Bar->m_Font->m_CharHeight)
                              && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count
                              && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL 
                              && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)
                              && ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type!=TW_TYPE_BUTTON
                              && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly
                              && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_NoSlider 
                              && !(_Bar->m_EditInPlace.m_Active && _Bar->m_EditInPlace.m_Var==(CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) );

        // Should draw [v] button (list)?
        _Bar->m_DrawListBtn     = ( _Bar->m_VarX2-_Bar->m_VarX1>2*IncrBtnWidth(_Bar->m_Font->m_CharHeight)
                              && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count
                              && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL 
                              && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)
                              && IsEnumType(((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type)
                              && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly );

        // Should draw [<>] button (bool)?
        _Bar->m_DrawBoolBtn     = ( _Bar->m_VarX2-_Bar->m_VarX1>4*IncrBtnWidth(_Bar->m_Font->m_CharHeight)
                              && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count
                              && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL 
                              && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)
                              && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly
                              && (    ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOLCPP
                                   || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL8
                                   || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL16
                                   || ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BOOL32 ));

        // Should draw [o] button?
        _Bar->m_DrawRotoBtn     = _Bar->m_DrawIncrDecrBtn;

        // Build values (reuse Labels' storage - CSdsArray& Values = Labels;
        // was a C++ reference alias, dropped in favor of using Labels
        // directly, since they name the exact same object)
        for( size_t li=0; li<Labels.count; ++li ) // free the label strings before overwriting them with value strings
            sdsfree(Labels.items[li]);
        Labels.count = 0;
        Colors.count = 0;
        BgColors.count = 0;
        CTwBar_ListValues(_Bar, &Labels, &Colors, &BgColors, _Bar->m_Font, _Bar->m_VarX2-_Bar->m_VarX1);
        assert( BgColors.count==Labels.count && Colors.count==Labels.count );
        if( Labels.count>0 )
            Gr->BuildText(Gr, _Bar->m_ValuesTextObj, (const char * const *)Labels.items, Colors.items, BgColors.items, (int)Labels.count, _Bar->m_Font, _Bar->m_LineSep, _Bar->m_VarX2-_Bar->m_VarX1);
        else
            Gr->BuildText(Gr, _Bar->m_ValuesTextObj, NULL, NULL, NULL, 0, _Bar->m_Font, _Bar->m_LineSep, _Bar->m_VarX2-_Bar->m_VarX1);
        for( size_t vi=0; vi<Labels.count; ++vi )
            sdsfree(Labels.items[vi]);
        tw_da_free(&Labels);
        tw_da_free(&Colors);
        tw_da_free(&BgColors);

        // Build key shortcut text
        sds Shortcut = sdsempty();
        _Bar->m_ShortcutLine = -1;
        if( _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
        {
            const CTwVarAtom *Atom = ((const CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
            if( Atom->m_KeyIncr[0]>0 || Atom->m_KeyDecr[0]>0 )
            {
                if( Atom->m_KeyIncr[0]>0 && Atom->m_KeyDecr[0]>0 )
                    Shortcut = sdscpy(Shortcut, "Keys: ");
                else
                    Shortcut = sdscpy(Shortcut, "Key: ");
                if( Atom->m_KeyIncr[0]>0 )
                    TwGetKeyString(&Shortcut, Atom->m_KeyIncr[0], Atom->m_KeyIncr[1]);
                else
                    Shortcut = sdscat(Shortcut, "(none)");
                if( Atom->m_KeyDecr[0]>0 )
                {
                    Shortcut = sdscat(Shortcut, "  ");
                    TwGetKeyString(&Shortcut, Atom->m_KeyDecr[0], Atom->m_KeyDecr[1]);
                }
                _Bar->m_ShortcutLine = _Bar->m_HighlightedLine;
            }
        }
        ClampText(&Shortcut, _Bar->m_Font, _Bar->m_Width-3*_Bar->m_Font->m_CharHeight-CTwBar_TabRailWidth(_Bar));
        const char *ShortcutC = Shortcut;
        Gr->BuildText(Gr, _Bar->m_ShortcutTextObj, &ShortcutC, NULL, NULL, 1, _Bar->m_Font, 0, 0);
        sdsfree(Shortcut);

        // build headers text
        if (_Bar->m_HighlightLabelsHeader || _Bar->m_HighlightValuesHeader) {
            sds HeadersText = sdsnew("Fit column content");
            ClampText(&HeadersText, _Bar->m_Font, _Bar->m_Width-3*_Bar->m_Font->m_CharHeight-CTwBar_TabRailWidth(_Bar));
            const char *HeadersTextC = HeadersText;
            Gr->BuildText(Gr, _Bar->m_HeadersTextObj, &HeadersTextC, NULL, NULL, 1, _Bar->m_Font, 0, 0);
            sdsfree(HeadersText);
        }
    }

    if( DoEndDraw )
        Gr->EndDraw(Gr);

    _Bar->m_UpToDate = true;
    _Bar->m_LastUpdateTime = (float)(TwGetTimeSeconds());
}

//  ---------------------------------------------------------------------------

// A button box whose frame runs from (_X0,_Y0) to (_X1,_Y1): the fill inside the
// frame, and the frame with its shadow. Title buttons and the tabs of a tab rail
// are drawn with them.
static void DrawBoxFill(ITwGraph *_Gr, int _X0, int _Y0, int _X1, int _Y1, color32 _Color)
{
    _Gr->DrawRect(_Gr, _X0+1, _Y0+1, _X1-1, _Y1, _Color, _Color, _Color, _Color);
}

static void DrawBoxOutline(ITwGraph *_Gr, int _X0, int _Y0, int _X1, int _Y1, color32 _Line, color32 _Shadow)
{
    _Gr->DrawLine(_Gr, _X0, _Y0, _X1, _Y0, _Line, _Line, false);
    _Gr->DrawLine(_Gr, _X1, _Y0, _X1, _Y1, _Line, _Line, false);
    _Gr->DrawLine(_Gr, _X1, _Y1, _X0, _Y1, _Line, _Line, false);
    _Gr->DrawLine(_Gr, _X0, _Y1, _X0, _Y0, _Line, _Line, false);
    _Gr->DrawLine(_Gr, _X1+1, _Y0+1, _X1+1, _Y1+1, _Shadow, _Shadow, false);
    _Gr->DrawLine(_Gr, _X1+1, _Y1+1, _X0, _Y1+1, _Shadow, _Shadow, false);
}

// Square button of side _Wm with its top-left corner at (_Xm,_Ym): the fill and
// the frame, separate because minimized-bar icons draw them in different passes
// (DRAW_BG / DRAW_CONTENT).
static void DrawButtonFill(ITwGraph *_Gr, int _Xm, int _Ym, int _Wm, color32 _Color)
{
    DrawBoxFill(_Gr, _Xm, _Ym, _Xm+_Wm, _Ym+_Wm, _Color);
}

static void DrawButtonOutline(ITwGraph *_Gr, int _Xm, int _Ym, int _Wm, color32 _Line, color32 _Shadow)
{
    DrawBoxOutline(_Gr, _Xm, _Ym, _Xm+_Wm, _Ym+_Wm, _Line, _Shadow);
}

// Solid triangle centred in the box whose frame runs from (_X0,_Y0) to (_X1,_Y1),
// pointing down or up. It is drawn a row at a time, exact to the pixel: each row
// one pixel shorter at both ends than the one before, from a base a ninth of the
// box in from its sides to a tip one or two pixels wide.
static void DrawBoxTriangle(ITwGraph *_Gr, int _X0, int _Y0, int _X1, int _Y1, bool _PointsDown, color32 _Color)
{
    int inW = _X1-_X0-1, inH = _Y1-_Y0-1;  // inside the frame
    int margin = max((inW+4)/9, 1);
    int xl = _X0+1+margin, xr = _X1-1-margin;
    int rows = (xr-xl+2)/2;
    // An odd row left over goes above a downward triangle and below an upward
    // one: the eye puts a triangle's middle nearer its base.
    int top = _Y0+1 + (_PointsDown ? (inH-rows+1)/2 : (inH-rows)/2);
    for( int k=0; k<rows; ++k )
    {
        int y = _PointsDown ? top+k : top+rows-1-k;
        _Gr->DrawLine(_Gr, xl+k, y, xr-k+1, y, _Color, _Color, false);
    }
}

// Maximize/list arrow of the square _Wm button whose top-left corner is (_Xm,_Ym),
// pointing down (list) or up (maximize): with _Solid the triangle of
// DrawBoxTriangle, otherwise an outline like the scroll bar's arrows.
static void DrawButtonTriangle(ITwGraph *_Gr, int _Xm, int _Ym, int _Wm, bool _PointsDown, bool _Solid, color32 _Color)
{
    if( _Solid )
    {
        DrawBoxTriangle(_Gr, _Xm, _Ym, _Xm+_Wm, _Ym+_Wm, _PointsDown, _Color);
        return;
    }
    int halfBase = (_Wm*3)/10 - 1;          // base about 60% of the button, less one line
    if( halfBase<2 )
        halfBase = 2;
    int height = 2*halfBase;                // the old stack of lines, two pixels per line
    int cx = _Xm + _Wm/2;
    int top = _Ym + (_Wm-height)/2;
    int bottom = top+height-2;
    if( _PointsDown )
        DrawTriangleOutline(_Gr, cx-halfBase, cx+halfBase, top, bottom, _Color, 0);
    else
        DrawTriangleOutline(_Gr, cx-halfBase, cx+halfBase, bottom, top, _Color, 0);
}

// Frame of the title's buttons (F, S, minimize) and of the tab rail's arrows, for
// a font _CharHeight pixels high: from (x,y) to (x+TitleBoxWidth, y+TitleBoxHeight).
// In the title it leaves 2 rows above it, and 1 between its shadow and the title's
// bottom line. It spans an odd number of columns, so that its triangle comes to a
// one-pixel tip: a pixel wider than high for the even font heights, square for the
// odd ones.
static int TitleBoxWidth(int _CharHeight)
{
    return max((_CharHeight-4)&~1, 6);
}

static int TitleBoxHeight(int _CharHeight)
{
    return max(_CharHeight-5, 5);
}

// A button of the bar whose frame runs from (_X0,_Y0) to (_X1,_Y1): the fill,
// highlighted under the mouse, and the frame.
static void CTwBar_DrawButtonBox(CTwBar *_Bar, int _X0, int _Y0, int _X1, int _Y1, bool _Highlight)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    DrawBoxFill(Gr, _X0, _Y0, _X1, _Y1, _Highlight ? _Bar->m_ColHighBtn : ((_Bar->m_ColBtn&0xffffff)|0x4f000000));
    DrawBoxOutline(Gr, _X0, _Y0, _X1, _Y1, _Bar->m_ColLine, _Bar->m_ColLineShadow);
}

// A title button or rail arrow with its top-left corner at (_X,_Y). Its letter
// or its triangle is drawn after it.
static void CTwBar_DrawTitleBox(CTwBar *_Bar, int _X, int _Y, bool _Highlight)
{
    int h = _Bar->m_Font->m_CharHeight;
    CTwBar_DrawButtonBox(_Bar, _X, _Y, _X+TitleBoxWidth(h), _Y+TitleBoxHeight(h), _Highlight);
}

// The capitals sit a half row above the box's middle, where they were when the
// box was a row shorter.
static void CTwBar_DrawTitleBoxGlyph(CTwBar *_Bar, enum ETwGlyph _Glyph, int _X, int _Y, color32 _Color)
{
    int h = _Bar->m_Font->m_CharHeight;
    CTwBar_DrawGlyphInRect(_Bar, _Glyph, _X, _Y, _X+TitleBoxWidth(h)+1, _Y+TitleBoxHeight(h)-1, _Color);
}

static void CTwBar_DrawTitleBoxTriangle(CTwBar *_Bar, int _X, int _Y, bool _PointsDown)
{
    int h = _Bar->m_Font->m_CharHeight;
    DrawBoxTriangle(g_TwMgr->m_Graph, _X, _Y, _X+TitleBoxWidth(h), _Y+TitleBoxHeight(h), _PointsDown, _Bar->m_ColTitleText);
}

// One arrow of the tab rail, in the square of bar-relative rows _Y0.._Y0+side-1:
// a box like the title's minimize button, in line with the tabs. It sits at the
// square's end towards the rail's end: the up arrow at its top, the down arrow
// with its shadow on its last row.
static void CTwBar_DrawTabRailArrow(CTwBar *_Bar, int _Y0, bool _Down, bool _Highlight)
{
    int side = _Bar->m_Style.geometry.tab_rail_width_px;
    int x = _Bar->m_PosX+3;
    int y = _Bar->m_PosY + (_Down ? _Y0+side-2-TitleBoxHeight(_Bar->m_Font->m_CharHeight) : _Y0);
    CTwBar_DrawTitleBox(_Bar, x, y, _Highlight);
    CTwBar_DrawTitleBoxTriangle(_Bar, x, y, _Down);
}

// Limits drawing to window rows _Y0.._Y1-1, within the part of the bar TwDraw
// may be clipping its content to (the part no other bar covers). False, with
// nothing changed, when no row is left. CTwBar_EndRowClip undoes it.
static bool CTwBar_BeginRowClip(int _Y0, int _Y1)
{
    const int *s = g_TwMgr->m_ContentScissor;   // as given to ITwGraph::SetScissor
    int x = 1, w = g_TwMgr->m_WndWidth+1;       // SetScissor's arguments for the whole width
    if( s[2]>0 )
    {
        x = s[0];
        w = s[2];
        _Y0 = max(_Y0, s[1]);
        _Y1 = min(_Y1, s[1]+s[3]);
    }
    if( _Y1<=_Y0 )
        return false;
    g_TwMgr->m_Graph->SetScissor(g_TwMgr->m_Graph, x, _Y0, w, _Y1-_Y0);
    return true;
}

static void CTwBar_EndRowClip(void)
{
    const int *s = g_TwMgr->m_ContentScissor;
    g_TwMgr->m_Graph->SetScissor(g_TwMgr->m_Graph, s[0], s[1], s[2], s[3]);    // width 0: off
}

// The tab rail of a tabbed bar, at its left edge under the title. Its background
// is the title's gradient turned on its side (_ColBg1, _ColBg2: the bar's
// background colors it blends into). Beside the shown tab only its left edge is
// drawn, so that the tab merges with its page. The other tabs are drawn as
// buttons, in line with the title's. Each name reads bottom to top; the arrows
// show only while tabs are hidden on their side, and the tab cut off by the
// down arrow shows as far as it reaches.
static void CTwBar_DrawTabRail(CTwBar *_Bar, int _DrawPart, color32 _ColBg1, color32 _ColBg2)
{
    if( !CTwBar_IsTabbed(_Bar) )
        return;
    ITwGraph *Gr = g_TwMgr->m_Graph;
    const TwTabRailLayout *L = &_Bar->m_TabRail;
    const CTexFont *Font = _Bar->m_Font;
    int side = _Bar->m_Style.geometry.tab_rail_width_px;
    int x0 = _Bar->m_PosX, x1 = _Bar->m_PosX+side-1;
    int top = _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px, bottom = _Bar->m_PosY+_Bar->m_Height-1;
    int edge = x0+2;                                    // the rail's left edge, beside the shown tab too
    int nb = L->m_Count + (L->m_Partial ? 1 : 0);       // tabs on the rail, the cut-off one included
    int cut = L->m_Partial ? _Bar->m_PosY+L->m_DownY0 : bottom+1;  // where the cut-off tab ends
    int t = _Bar->m_ShownTab;
    int hl = _Bar->m_DrawHandles ? _Bar->m_HighlightTab : TW_TABRAIL_NONE;
    // The rail is drawn around the shown tab, and along its left edge beside it.
    int pieces[3][3] = { { top, bottom, x1 }, { 0, -1, x1 }, { 0, -1, edge } };
    if( t>=L->m_First && t<L->m_First+nb )
    {
        int ty0 = _Bar->m_PosY+_Bar->m_TabY0.items[t];
        int ty1 = min(ty0+_Bar->m_TabLengths.items[t], cut);
        pieces[0][1] = ty0-1;
        pieces[1][0] = ty1;
        pieces[1][1] = bottom;
        pieces[2][0] = ty0;
        pieces[2][1] = ty1-1;
    }

    if( _DrawPart&DRAW_BG )
        for( int p=0; p<3; ++p )
        {
            int ya = pieces[p][0], yb = pieces[p][1], xb = pieces[p][2];
            if( yb<ya )
                continue;
            // The bar's background along the rail's right edge goes from _ColBg2 at
            // the top to _ColBg1 at the bottom.
            float span = (float)max(bottom-top, 1), across = (float)(xb-x0)/(float)max(x1-x0, 1);
            color32 ra = ColorBlend(_ColBg2, _ColBg1, (float)(ya-top)/span);
            color32 rb = ColorBlend(_ColBg2, _ColBg1, (float)(yb-top)/span);
            ra = ColorBlend(_Bar->m_ColTitleBg, ra, across);
            rb = ColorBlend(_Bar->m_ColTitleBg, rb, across);
            Gr->DrawRect(Gr, x0, ya, xb, yb, _Bar->m_ColTitleBg, ra, _Bar->m_ColTitleBg, rb);
        }
    if( !(_DrawPart&DRAW_CONTENT) )
        return;

    const color32 COL0 = 0x50ffffff;    // the title's light top edge, turned
    const color32 COL1 = 0x501f1f1f;
    Gr->DrawRect(Gr, x0, top, x0+1, bottom, COL0, COL1, COL0, COL1);
    for( int i=L->m_First; i<L->m_First+nb; ++i )
    {
        int ty0 = _Bar->m_PosY+_Bar->m_TabY0.items[i];
        int len = _Bar->m_TabLengths.items[i];
        bool clipped = ty0+len>cut;
        if( clipped && !CTwBar_BeginRowClip(ty0, cut) )
            continue;
        color32 colText = _Bar->m_ColTitleText;
        if( i!=t )
        {
            CTwBar_DrawButtonBox(_Bar, edge+1, ty0, x1-2, ty0+len-2, i==hl);
            colText = (colText&0xffffff)|0xb0000000;
        }
        // Turned a quarter, the text's capitals are centred across the rail as
        // CTwBar_DrawGlyphInRect centres them vertically, and its length along the tab.
        int x = x0 + side/2 - (Font->m_Baseline - Font->m_CapHeight/2);
        int y = ty0 + len - _Bar->m_Style.geometry.tab_pad_px;
        Gr->DrawText(Gr, _Bar->m_TabTextObjs.items[i], x, y, colText, 0);
        if( clipped )
            CTwBar_EndRowClip();
    }
    if( L->m_Up )
        CTwBar_DrawTabRailArrow(_Bar, L->m_UpY0, false, hl==TW_TABRAIL_UP);
    if( L->m_Down )
        CTwBar_DrawTabRailArrow(_Bar, L->m_DownY0, true, hl==TW_TABRAIL_DOWN);
}

void CTwBar_DrawHierHandle(CTwBar *_Bar)
{
    assert(_Bar->m_Font);
    ITwGraph *Gr = g_TwMgr->m_Graph;

    //int x0 = _Bar->m_PosX+_Bar->m_Font->m_CharHeight+1;
    int x0 = CTwBar_ContentX0(_Bar)+3;
    //int x2 = _Bar->m_PosX+_Bar->m_VarX0-5;
    //int x2 = _Bar->m_PosX+3*_Bar->m_Font->m_CharWidth[(int)' ']-2;
    int x2 = CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight-3;
    if( x2-x0<4 )
        x2 = x0+4;
    if( (x2-x0)&1 )
        --x2;
    int x1 = (x0+x2)/2;
    int w = x2-x0+1;
    int y0 = _Bar->m_PosY+_Bar->m_VarY0 +1;
    int y1;
    int dh0 = (_Bar->m_Font->m_CharHeight+_Bar->m_Sep-1-w)/2;
    if( dh0<0 )
        dh0 = 0;
    int h=0;

    if( !_Bar->m_IsPopupList )
    {
        CTwVarGroup *Grp;
        int nh = (int)_Bar->m_HierTags.count;
        for( h=0; h<nh; ++h )
        {
            y1 = y0 + _Bar->m_Font->m_CharHeight+_Bar->m_Sep-1;
            if( CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) )
                Grp = ((CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var);
            else
                Grp = NULL;

            int dx = _Bar->m_HierTags.items[h].m_Level * (x2-x0);

            if( Grp )
            {
                if( _Bar->m_ColGrpBg!=0 && Grp->m_StructValuePtr==NULL )
                {
                    color32 cb = (Grp->m_StructType==TW_TYPE_HELP_STRUCT) ? _Bar->m_ColStructBg : _Bar->m_ColGrpBg;
                    //Gr->DrawRect(Gr, x0+dx-1, y0, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight-1, cb, cb, cb, cb);
                    Gr->DrawRect(Gr, x2+dx+3, y0, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight-1+_Bar->m_LineSep-1, cb, cb, cb, cb);
                }

                // Fold handle: a rounded box with a chevron, a glyph TwFonts.c
                // draws into the atlas, centred on the handle column. Faded
                // text colour at rest, full text colour when the row is hovered.
                {
                    int foldCh = Grp->m_Open ? TW_CHAR_FOLD_OPEN : TW_CHAR_FOLD_CLOSED;
                    int fx = dx + x1 + 1 - _Bar->m_Font->m_CharWidth[foldCh]/2;
                    int fy = y0 + dh0 + w/2 - _Bar->m_Font->m_CharHeight/2;
                    color32 col = (h==_Bar->m_HighlightedLine) ? _Bar->m_ColTitleText : ((_Bar->m_ColTitleText&0xffffff)|0xb0000000);
                    Gr->DrawText(Gr, _Bar->m_GlyphTextObj[Grp->m_Open ? TW_GLYPH_FOLD_OPEN : TW_GLYPH_FOLD_CLOSED], fx, fy, col, 0);
                }
            }
            else if( ((CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Type==TW_TYPE_HELP_GRP && _Bar->m_ColHelpBg!=0 )
                Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX0+_Bar->m_HierTags.items[h].m_Var->m_LeftMargin, y0+_Bar->m_HierTags.items[h].m_Var->m_TopMargin, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight-1, _Bar->m_ColHelpBg, _Bar->m_ColHelpBg, _Bar->m_ColHelpBg, _Bar->m_ColHelpBg);

            y0 = y1+_Bar->m_LineSep;
        }
    }

    if( _Bar->m_NbDisplayedLines<_Bar->m_NbHierLines )
    {
        // Draw scroll bar
        y0 = _Bar->m_PosY+_Bar->m_VarY0;
        y1 = _Bar->m_PosY+_Bar->m_VarY1;
        //x0 = _Bar->m_PosX+2;
        //x1 = _Bar->m_PosX+_Bar->m_Font->m_CharHeight-2;
        x0 = _Bar->m_PosX + _Bar->m_VarX2+4;
        x1 = x0 + _Bar->m_Font->m_CharHeight-4;
        if( ((x0+x1)&1)==1 )
            x1 += 1;
        w  = _Bar->m_ScrollYW;
        h  = _Bar->m_ScrollYH;

        Gr->DrawRect(Gr, x0+2, y0+w, x1-2, y1-1-w, (_Bar->m_ColBg&0xffffff)|0x11000000, (_Bar->m_ColBg&0xffffff)|0x11000000, (_Bar->m_ColBg&0xffffff)|0x11000000, (_Bar->m_ColBg&0xffffff)|0x11000000);
        if( _Bar->m_DrawHandles || _Bar->m_IsPopupList )
        {
            // scroll handle shadow lines
            Gr->DrawLine(Gr, x1-1, _Bar->m_ScrollY0+1, x1-1, _Bar->m_ScrollY1+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, x0+2, _Bar->m_ScrollY1+1, x1, _Bar->m_ScrollY1+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            
            // up & down arrow: outlines over the area the old stacked lines filled
            {
                int rise = 2*((x1-x0-2)/2-1);
                color32 fillUp = _Bar->m_HighlightUpScroll ? _Bar->m_ColHighBtn : 0;
                color32 fillDn = _Bar->m_HighlightDnScroll ? _Bar->m_ColHighBtn : 0;
                DrawTriangleOutline(Gr, x0+1, x1-1, y0+w-1, y0+w-1-rise, _Bar->m_ColLine, fillUp);
                DrawTriangleOutline(Gr, x0+1, x1-1, y1-w+1, y1-w+1+rise, _Bar->m_ColLine, fillDn);
            }

            // middle lines
            Gr->DrawLine(Gr, (x0+x1)/2-1, y0+w, (x0+x1)/2-1, _Bar->m_ScrollY0, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, (x0+x1)/2, y0+w, (x0+x1)/2, _Bar->m_ScrollY0, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, (x0+x1)/2+1, y0+w, (x0+x1)/2+1, _Bar->m_ScrollY0, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, (x0+x1)/2-1, _Bar->m_ScrollY1, (x0+x1)/2-1, y1-w+1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, (x0+x1)/2, _Bar->m_ScrollY1, (x0+x1)/2, y1-w+1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, (x0+x1)/2+1, _Bar->m_ScrollY1, (x0+x1)/2+1, y1-w+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            // scroll handle lines
            Gr->DrawRect(Gr, x0+2, _Bar->m_ScrollY0+1, x1-3, _Bar->m_ScrollY1-1, _Bar->m_HighlightScroll?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightScroll?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightScroll?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightScroll?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
            Gr->DrawLine(Gr, x1-2, _Bar->m_ScrollY0, x1-2, _Bar->m_ScrollY1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, x0+1, _Bar->m_ScrollY0, x0+1, _Bar->m_ScrollY1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, x0+1, _Bar->m_ScrollY1, x1-1, _Bar->m_ScrollY1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, x0+1, _Bar->m_ScrollY0, x1-2, _Bar->m_ScrollY0, _Bar->m_ColLine, _Bar->m_ColLine, false);
        }
        else
            Gr->DrawRect(Gr, x0+3, _Bar->m_ScrollY0+1, x1-3, _Bar->m_ScrollY1-1, _Bar->m_ColBtn, _Bar->m_ColBtn, _Bar->m_ColBtn, _Bar->m_ColBtn);
    }

    CTwBar_DrawMultilineWidgets(_Bar);

    if( _Bar->m_DrawHandles && !_Bar->m_IsPopupList )
    {
        if( _Bar->m_Resizable ) // Draw resize handles
        {
            //   lower-left
            Gr->DrawLine(Gr, _Bar->m_PosX+3, _Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight+3, _Bar->m_PosX+3, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+4, _Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight+4, _Bar->m_PosX+4, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+3, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_PosX+_Bar->m_Font->m_CharHeight-4, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+4, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_PosX+_Bar->m_Font->m_CharHeight-3, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            //   lower-right
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight+3, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight+4, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight+3, _Bar->m_PosY+_Bar->m_Height-4, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight+4, _Bar->m_PosY+_Bar->m_Height-3, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            //   upper-left
            Gr->DrawLine(Gr, _Bar->m_PosX+3, _Bar->m_PosY+_Bar->m_Font->m_CharHeight-4, _Bar->m_PosX+3, _Bar->m_PosY+3, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+4, _Bar->m_PosY+_Bar->m_Font->m_CharHeight-3, _Bar->m_PosX+4, _Bar->m_PosY+4, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+3, _Bar->m_PosY+3, _Bar->m_PosX+_Bar->m_Font->m_CharHeight-4, _Bar->m_PosY+3, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+4, _Bar->m_PosY+4, _Bar->m_PosX+_Bar->m_Font->m_CharHeight-3, _Bar->m_PosY+4, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            //   upper-right
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+3, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight+3, _Bar->m_PosY+3, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+4, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight+4, _Bar->m_PosY+4, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+_Bar->m_Font->m_CharHeight-4, _Bar->m_PosX+_Bar->m_Width-4, _Bar->m_PosY+3, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+_Bar->m_Font->m_CharHeight-3, _Bar->m_PosX+_Bar->m_Width-3, _Bar->m_PosY+4, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
        }

        int ym = _Bar->m_PosY+3;
        if( _Bar->m_Iconifiable ) // Draw minimize button
        {
            int xm = _Bar->m_PosX+CTwBar_MinimizeButtonX(_Bar);
            CTwBar_DrawTitleBox(_Bar, xm, ym, _Bar->m_HighlightMinimize);
            CTwBar_DrawTitleBoxTriangle(_Bar, xm, ym, true);
        }

        if( g_TwMgr->m_FontResizable ) // Draw font button
        {
            int xm = _Bar->m_PosX+_Bar->m_Font->m_CharHeight+2;
            CTwBar_DrawTitleBox(_Bar, xm, ym, _Bar->m_HighlightFont);
            CTwBar_DrawTitleBoxGlyph(_Bar, TW_GLYPH_FONT, xm, ym, _Bar->m_ColTitleText);
        }

        if( CTwBar_ShowsSnapButton(_Bar) ) // Draw snap button
        {
            // Bright S: snapping on for this bar; faded S: off.
            color32 colS = _Bar->m_Snap ? _Bar->m_ColTitleText : ((_Bar->m_ColTitleText&0xffffff)|0x60000000);
            int xm = _Bar->m_PosX+CTwBar_SnapButtonX(_Bar);
            CTwBar_DrawTitleBox(_Bar, xm, ym, _Bar->m_HighlightSnap);
            CTwBar_DrawTitleBoxGlyph(_Bar, TW_GLYPH_SNAP, xm, ym, colS);
        }
    }
}

//  ---------------------------------------------------------------------------

//  Self-drawn block widgets (XY plot, color picker): where their rows are.

// Where the block of HierTag row _Line sits on screen, if _Line is the first
// visible row of a self-drawn widget's block (IsSelfDrawnBlockVar). The block
// may reach past the variable area while the bar is scrolled, so the rows on
// screen are kept too (m_VisY0..m_VisY1).
typedef struct CTwBlockPlace
{
    CTwVarAtom *    m_Atom;
    TwPlotRect      m_Block;
    int             m_VisY0, m_VisY1;
} CTwBlockPlace;

static bool CTwBar_BlockPlaceAt(const CTwBar *_Bar, int _Line, CTwBlockPlace *_P)
{
    const CHierTag *Tag = &_Bar->m_HierTags.items[_Line];
    if( !IsSelfDrawnBlockVar(Tag->m_Var) || (_Line>0 && _Bar->m_HierTags.items[_Line-1].m_Var==Tag->m_Var) )
        return false;
    int rowh = _Bar->m_Layout.row_height_px;
    _P->m_Atom = (CTwVarAtom *)Tag->m_Var;
    _P->m_Block.x0 = CTwBar_RowWidgetX0(_Bar, Tag->m_Var, Tag->m_Level);
    _P->m_Block.x1 = _Bar->m_PosX + _Bar->m_VarX2;
    _P->m_Block.y0 = CTwBar_LayoutRowY(_Bar, _Line) - Tag->m_SubLine*rowh;
    _P->m_Block.y1 = _P->m_Block.y0 + CTwVar_BlockLines(Tag->m_Var)*rowh - _Bar->m_LineSep - 1;
    _P->m_VisY0 = max(_P->m_Block.y0, CTwBar_LayoutContentY0(_Bar));
    _P->m_VisY1 = min(_P->m_Block.y1, _Bar->m_PosY+_Bar->m_VarY1);
    return true;
}

// The block whose rows contain (_X,_Y), if any: all of them, the gap under the
// last one and the margins either side included, so that no part of a block
// falls through to the bar's per-row hover (which would highlight one row and
// show a read-only variable's "no" cursor).
static bool CTwBar_BlockAt(const CTwBar *_Bar, int _X, int _Y, CTwBlockPlace *_P)
{
    if( _X<=CTwBar_ContentX0(_Bar)+2 || _X>=_Bar->m_PosX+_Bar->m_VarX2 )
        return false;
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
        if( CTwBar_BlockPlaceAt(_Bar, h, _P) && _Y>=_P->m_VisY0 && _Y<=min(_P->m_Block.y1+_Bar->m_LineSep, _Bar->m_PosY+_Bar->m_VarY1) )
            return true;
    return false;
}

// Where _Atom's block is now, if any of it is on screen.
static bool CTwBar_BlockPlaceOf(const CTwBar *_Bar, const CTwVarAtom *_Atom, CTwBlockPlace *_P)
{
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
        if( CTwBar_BlockPlaceAt(_Bar, h, _P) && _P->m_Atom==_Atom )
            return true;
    return false;
}

//  ---------------------------------------------------------------------------

//  XY plot widget (TW_TYPE_PLOTXY): placement in the bar, drawing and mouse. The
//  plot itself (ranges, grid, the line through the points) is TwPlot.c's.

// Where a plot's parts sit on screen. The block's first row is a header (label
// and cursor readout) and its last row holds the x axis buttons; between them is
// the framed graph, with a column on its left for the y axis buttons. The parts
// on screen are kept too: the rows (m_VisY0..m_VisY1, as CTwBlockPlace) and the
// graph inside its frame (m_Clip).
typedef struct CTwPlotPlace
{
    CTwVarAtom *    m_Atom;
    TwPlotRect      m_Block;
    TwPlotRect      m_Frame;
    TwPlotRect      m_Area;
    TwPlotRect      m_Clip;
    int             m_VisY0, m_VisY1;
} CTwPlotPlace;

// The plot's parts, if block _B is a plot's.
static bool CTwBar_PlotPlace(const CTwBar *_Bar, const CTwBlockPlace *_B, CTwPlotPlace *_P)
{
    if( !IsPlotVar(&_B->m_Atom->m_Base) )
        return false;
    int rowh = _Bar->m_Layout.row_height_px;
    _P->m_Atom = _B->m_Atom;
    _P->m_Block = _B->m_Block;
    _P->m_VisY0 = _B->m_VisY0;
    _P->m_VisY1 = _B->m_VisY1;
    _P->m_Frame = _P->m_Block;
    _P->m_Frame.x0 += TitleBtnSide(_Bar->m_Font->m_CharHeight) + 5;   // the y lock buttons, their shadow and a gap
    _P->m_Frame.y0 += rowh;
    _P->m_Frame.y1 -= rowh;
    _P->m_Area.x0 = _P->m_Frame.x0+1;
    _P->m_Area.y0 = _P->m_Frame.y0+1;
    _P->m_Area.x1 = _P->m_Frame.x1-1;
    _P->m_Area.y1 = _P->m_Frame.y1-1;
    _P->m_Clip = _P->m_Area;
    _P->m_Clip.y0 = max(_P->m_Clip.y0, _P->m_VisY0);
    _P->m_Clip.y1 = min(_P->m_Clip.y1, _P->m_VisY1);
    return true;
}

static inline bool CTwPlotPlace_InGraph(const CTwPlotPlace *_P, int _X, int _Y)
{
    return _X>=_P->m_Clip.x0 && _X<=_P->m_Clip.x1 && _Y>=_P->m_Clip.y0 && _Y<=_P->m_Clip.y1;
}

// The client's data, read anew on every use so the graph follows it live.
static TwPlotXY CTwBar_PlotData(const CTwVarAtom *_Atom)
{
    TwPlotXY Data;
    memset(&Data, 0, sizeof(Data));
    if( _Atom->m_Ptr!=NULL )
        Data = *(const TwPlotXY *)_Atom->m_Ptr;
    else if( _Atom->m_GetCallback!=NULL )
        _Atom->m_GetCallback(&Data, _Atom->m_ClientData);
    return Data;
}

// Axes in autoscale fit the part of the line through the points that the other
// axis lets through. For y that is the x range shown (so x is updated first).
// For x it is whatever of y does not itself follow the data: all of the y range
// shown when y is off autoscale, else only y's locked bounds and "yrange"
// limits - letting a free y bound count would make the two axes chase each
// other. "xrange"/"yrange" limit the result; data entirely outside the limits
// shows the limits.
// A locked bound stays where it is; should the data then lie past it, the free
// bound keeps the autoscale span on the right side of it.
static void CTwPlot_UpdateAutoView(struct CTwPlotVal *_Plot, const TwPlotXY *_Data)
{
    for( int a=0; a<2; ++a )
        if( _Plot->m_Auto[a] )
        {
            double r[2];
            if( a==TW_PLOT_Y )
                TwPlot_AutoRangeIn(_Data, TW_PLOT_Y, _Plot->m_View[TW_PLOT_X], r);
            else
            {
                double YWin[2] = { _Plot->m_View[TW_PLOT_Y][0], _Plot->m_View[TW_PLOT_Y][1] };
                if( _Plot->m_Auto[TW_PLOT_Y] )
                    for( int e=0; e<2; ++e )
                        if( !_Plot->m_Lock[TW_PLOT_Y][e] )
                            YWin[e] = _Plot->m_Limit[TW_PLOT_Y][e];
                TwPlot_AutoRangeIn(_Data, TW_PLOT_X, YWin, r);
            }
            // Within the limits (a no-op against the default -inf..inf).
            double lo = max(r[0], _Plot->m_Limit[a][0]), hi = min(r[1], _Plot->m_Limit[a][1]);
            r[0] = (lo<hi) ? lo : _Plot->m_Limit[a][0];
            r[1] = (lo<hi) ? hi : _Plot->m_Limit[a][1];
            double span = r[1]-r[0];
            for( int e=0; e<2; ++e )
                if( !_Plot->m_Lock[a][e] )
                    _Plot->m_View[a][e] = r[e];
            if( !(_Plot->m_View[a][0]<_Plot->m_View[a][1]) )
            {
                if( _Plot->m_Lock[a][0] && !_Plot->m_Lock[a][1] )
                    _Plot->m_View[a][1] = _Plot->m_View[a][0]+span;
                else if( _Plot->m_Lock[a][1] && !_Plot->m_Lock[a][0] )
                    _Plot->m_View[a][0] = _Plot->m_View[a][1]-span;
            }
        }
}

// Each axis has three buttons, all like the bar title's: the locks of its
// minimum and maximum (L locked, U unlocked) at the ends of the axis, and its
// autoscale button A half way between them. The x ones sit in the row under the
// frame, level with its left and right edges; the y ones in the column left of
// the frame, level with its bottom and top edges.
enum { TW_PLOT_BTN_MIN = 0, TW_PLOT_BTN_MAX = 1, TW_PLOT_BTN_AUTO = 2, TW_PLOT_NB_BTNS = 6 };

// Top-left corner and side of button _Btn (axis*3+TW_PLOT_BTN_...); a button
// with its shadow spans _Wm+2 pixels. It is drawn, and clickable, only while all
// of it is on screen: false otherwise.
static bool CTwBar_PlotButtonShown(const CTwBar *_Bar, const CTwPlotPlace *_P, int _Btn, int *_Xm, int *_Ym, int *_Wm)
{
    int w = TitleBtnSide(_Bar->m_Font->m_CharHeight);
    const TwPlotRect *f = &_P->m_Frame;
    int Which = _Btn%3;
    *_Wm = w;
    if( _Btn/3==TW_PLOT_X )
    {
        *_Xm = (Which==TW_PLOT_BTN_MIN) ? f->x0 : (Which==TW_PLOT_BTN_MAX) ? f->x1-w-1 : (f->x0+f->x1-w-1)/2;
        *_Ym = f->y1+3;
    }
    else
    {
        *_Xm = f->x0-3-w-1;
        *_Ym = (Which==TW_PLOT_BTN_MIN) ? f->y1-w-1 : (Which==TW_PLOT_BTN_MAX) ? f->y0 : (f->y0+f->y1-w-1)/2;
    }
    return *_Ym>=_P->m_VisY0 && *_Ym+w+1<=_P->m_VisY1;
}

// The button under (_X,_Y), or -1.
static int CTwBar_PlotButtonAt(const CTwBar *_Bar, const CTwPlotPlace *_P, int _X, int _Y)
{
    for( int k=0; k<TW_PLOT_NB_BTNS; ++k )
    {
        int xm, ym, wm;
        if( CTwBar_PlotButtonShown(_Bar, _P, k, &xm, &ym, &wm) && _X>=xm && _X<=xm+wm+1 && _Y>=ym && _Y<=ym+wm+1 )
            return k;
    }
    return -1;
}

static void CTwBar_DrawPlots(CTwBar *_Bar)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    int ch = _Bar->m_Font->m_CharHeight;
    color32 ColText = _Bar->m_ColValText & 0xffffff;
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
    {
        CTwBlockPlace B;
        CTwPlotPlace P;
        if( !CTwBar_BlockPlaceAt(_Bar, h, &B) || !CTwBar_PlotPlace(_Bar, &B, &P) )
            continue;
        struct CTwPlotVal *Plot = &P.m_Atom->m_Val.m_Plot;
        TwPlotXY Data = CTwBar_PlotData(P.m_Atom);
        CTwPlot_UpdateAutoView(Plot, &Data);
        color32 ColCurve = (Plot->m_Color!=0) ? Plot->m_Color : _Bar->m_ColValText;

        // Background and frame of the plot, over its visible part only.
        const TwPlotRect *f = &P.m_Frame;
        int vy0 = max(f->y0, P.m_VisY0), vy1 = min(f->y1, P.m_VisY1);
        if( vy0<=vy1 )
        {
            Gr->DrawRect(Gr, f->x0, vy0, f->x1, vy1, _Bar->m_ColValBg, _Bar->m_ColValBg, _Bar->m_ColValBg, _Bar->m_ColValBg);
            color32 ColFrame = ColText | 0x40000000;
            Gr->DrawLine(Gr, f->x0, vy0, f->x0, vy1+1, ColFrame, ColFrame, false);
            Gr->DrawLine(Gr, f->x1, vy0, f->x1, vy1+1, ColFrame, ColFrame, false);
            if( f->y0>=vy0 )
                Gr->DrawLine(Gr, f->x0, f->y0, f->x1, f->y0, ColFrame, ColFrame, false);
            if( f->y1<=vy1 )
                Gr->DrawLine(Gr, f->x0, f->y1, f->x1, f->y1, ColFrame, ColFrame, false);

            TwPlotDrawArgs A;
            A.m_Graph = Gr;
            A.m_Font = _Bar->m_Font;
            A.m_TextObj = _Bar->m_PlotTextObj;
            A.m_Data = &Data;
            memcpy(A.m_View, Plot->m_View, sizeof(A.m_View));
            A.m_Area = P.m_Area;
            A.m_Clip = P.m_Clip;
            A.m_ColGrid = ColText | 0x26000000;
            A.m_ColAxis = ColText | 0x70000000;
            A.m_ColNumbers = ColText | 0x90000000;
            A.m_ColCurve = ColCurve;
            TwPlot_Draw(&A);
        }

        // Header row: the variable's label on the left, the cursor readout on the right.
        TwPlotRect Header = { P.m_Block.x0, P.m_VisY0, P.m_Block.x1, P.m_VisY1 };
        const char *Label = (sdslen(P.m_Atom->m_Base.m_Label)>0) ? P.m_Atom->m_Base.m_Label : P.m_Atom->m_Base.m_Name;
        int LabelX = P.m_Block.x0+3;
        int LabelRight = LabelX + TwPlot_TextWidth(_Bar->m_Font, Label);
        TwPlot_DrawText(Gr, _Bar->m_Font, _Bar->m_PlotTextObj, &Header, Label, LabelX, P.m_Block.y0, _Bar->m_ColLabelText);
        int ReadoutRight = P.m_Block.x1 - 3;
        bool Hovered = _Bar->m_PlotHoverVar==P.m_Atom && _Bar->m_DrawHandles;

        // Axis buttons. An A letter is bright while its axis is panned or zoomed
        // away from autoscale, faded while the axis follows the data.
        for( int k=0; k<TW_PLOT_NB_BTNS; ++k )
        {
            int xm, ym, wm;
            if( !CTwBar_PlotButtonShown(_Bar, &P, k, &xm, &ym, &wm) )
                continue;
            int Axis = k/3, Which = k%3;
            int Glyph = (Which==TW_PLOT_BTN_AUTO) ? TW_GLYPH_AUTOSCALE : Plot->m_Lock[Axis][Which] ? TW_GLYPH_LOCKED : TW_GLYPH_UNLOCKED;
            color32 ColGlyph = _Bar->m_ColTitleText;
            if( Which==TW_PLOT_BTN_AUTO && Plot->m_Auto[Axis] )
                ColGlyph = (ColGlyph&0xffffff)|0x60000000;
            bool Highlight = Hovered && _Bar->m_PlotHighlightBtn==k;
            CTwBar_DrawButtonBox(_Bar, xm, ym, xm+wm, ym+wm, Highlight);
            CTwBar_DrawButtonGlyph(_Bar, Glyph, xm, ym, wm, ColGlyph);
        }

        // Cursor: a dot on the visible point nearest the mouse, and its x and y.
        if( Hovered && CTwPlotPlace_InGraph(&P, _Bar->m_PlotHoverX, _Bar->m_PlotHoverY) )
        {
            double px = 0, py = 0;
            int i = TwPlot_NearestPoint(&Data, Plot->m_View, &P.m_Area, &P.m_Clip, _Bar->m_PlotHoverX, _Bar->m_PlotHoverY, &px, &py);
            if( i>=0 )
            {
                double sx = Data.X[i];
                double sy = Data.Y[i];
                int d = _Bar->m_Style.geometry.roto_handle_diameter_px/2*2;
                DrawDisc((int)floor(px+0.5), (int)floor(py+0.5), d, ColCurve);
                // Beside the label if it fits, in the short form if only that fits.
                char Readout[64];
                snprintf(Readout, sizeof(Readout), "x = %.4g   y = %.4g", sx, sy);
                if( ReadoutRight-TwPlot_TextWidth(_Bar->m_Font, Readout) < LabelRight+ch )
                    snprintf(Readout, sizeof(Readout), "%.4g, %.4g", sx, sy);
                int w = TwPlot_TextWidth(_Bar->m_Font, Readout);
                if( ReadoutRight-w >= LabelRight+ch/2 )
                    TwPlot_DrawText(Gr, _Bar->m_Font, _Bar->m_PlotTextObj, &Header, Readout, ReadoutRight-w, P.m_Block.y0, _Bar->m_ColValText);
            }
        }
    }
}

//  ---------------------------------------------------------------------------
//  Color picker widget (TW_TYPE_COLORPICKER): placement in the bar and drawing.
//  The picker's logic and look are in TwColorPicker.c.
//  ---------------------------------------------------------------------------

// Where a picker's block of rows lies on screen, its parts, and the visible part.
typedef struct CTwPickerPlace
{
    CTwVarAtom *    m_Atom;
    TwPlotRect      m_Block;
    TwPickerLayout  m_Layout;
    TwPlotRect      m_Clip;
} CTwPickerPlace;

// The picker's parts, if block _B is a picker's.
static bool CTwBar_PickerPlace(const CTwBar *_Bar, const CTwBlockPlace *_B, CTwPickerPlace *_P)
{
    if( !IsColorPickerVar(&_B->m_Atom->m_Base) )
        return false;
    _P->m_Atom = _B->m_Atom;
    _P->m_Block = _B->m_Block;
    TwColorPicker_Layout(&_P->m_Block, _Bar->m_Layout.row_height_px, _Bar->m_LineSep, _P->m_Atom->m_Val.m_Picker.m_HasAlpha, &_P->m_Layout);
    _P->m_Clip = _P->m_Block;
    _P->m_Clip.y0 = _B->m_VisY0;
    _P->m_Clip.y1 = _B->m_VisY1;
    return true;
}

// The client's color, and the picker's state brought in line with it.
static void CTwVarAtom_PickerReadSync(CTwVarAtom *_Atom, float _Rgba[4])
{
    struct CTwPickerVal *Picker = &_Atom->m_Val.m_Picker;
    CTwVarAtom_PickerRead(_Atom, _Rgba);
    TwColorPicker_Sync(&Picker->m_State, _Rgba, Picker->m_HasAlpha);
}

static void CTwBar_DrawPickers(CTwBar *_Bar)
{
    for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
    {
        CTwBlockPlace B;
        CTwPickerPlace P;
        if( !CTwBar_BlockPlaceAt(_Bar, h, &B) || !CTwBar_PickerPlace(_Bar, &B, &P) )
            continue;
        struct CTwPickerVal *Picker = &P.m_Atom->m_Val.m_Picker;
        float Rgba[4];
        CTwVarAtom_PickerReadSync(P.m_Atom, Rgba);
        TwPickerDrawArgs A;
        A.m_Graph = g_TwMgr->m_Graph;
        A.m_Font = _Bar->m_Font;
        A.m_TextObj = _Bar->m_PlotTextObj;
        A.m_Layout = P.m_Layout;
        A.m_Clip = P.m_Clip;
        A.m_State = &Picker->m_State;
        A.m_HasAlpha = Picker->m_HasAlpha;
        A.m_Label = (sdslen(P.m_Atom->m_Base.m_Label)>0) ? P.m_Atom->m_Base.m_Label : P.m_Atom->m_Base.m_Name;
        A.m_HexValueX = _Bar->m_PosX + _Bar->m_VarX1;
        A.m_ColLabel = _Bar->m_ColLabelText;
        A.m_ColValue = _Bar->m_ColValText;
        A.m_ColValueBg = _Bar->m_ColValBg;
        TwColorPicker_Draw(&A);
    }
}

// Writes _Rgba over _Current, the client's value just read, unless that
// changes nothing: the alpha only with "coloralpha" (else the 4th float keeps
// whatever the client has there).
static void CTwVarAtom_PickerWrite(CTwVarAtom *_Atom, const float _Current[4], const float _Rgba[4])
{
    float Value[4];
    size_t Size = (_Atom->m_Val.m_Picker.m_HasAlpha ? 4 : 3)*sizeof(float);
    if( memcmp(_Current, _Rgba, Size)==0 )
        return;
    memcpy(Value, _Current, sizeof(Value));
    memcpy(Value, _Rgba, Size);
    if( _Atom->m_Ptr!=NULL )
        memcpy(_Atom->m_Ptr, Value, sizeof(Value));
    else if( _Atom->m_SetCallback!=NULL )
        _Atom->m_SetCallback(Value, _Atom->m_ClientData);
}

// The picker whose rows contain (_X,_Y), as CTwBar_BlockAt.
static bool CTwBar_PickerAt(const CTwBar *_Bar, int _X, int _Y, CTwPickerPlace *_P)
{
    CTwBlockPlace B;
    return CTwBar_BlockAt(_Bar, _X, _Y, &B) && CTwBar_PickerPlace(_Bar, &B, _P);
}

// Where _Atom's picker is now, if any of it is on screen.
static bool CTwBar_PickerPlaceOf(const CTwBar *_Bar, const CTwVarAtom *_Atom, CTwPickerPlace *_P)
{
    CTwBlockPlace B;
    return CTwBar_BlockPlaceOf(_Bar, _Atom, &B) && CTwBar_PickerPlace(_Bar, &B, _P);
}

// The part of picker _P under (_X,_Y): the hex row is the code's edit field
// only from the bar's value column on, left of it is its "Hex" label.
static int CTwBar_PickerPartAt(const CTwBar *_Bar, const CTwPickerPlace *_P, int _X, int _Y)
{
    int Part = TwColorPicker_PartAt(&_P->m_Layout, _X, _Y);
    if( Part==TW_PICKER_HEX && _X<_Bar->m_PosX+_Bar->m_VarX1 )
        return TW_PICKER_NONE;
    return Part;
}

// The parts a knob is dragged on.
static inline bool IsPickerDragPart(int _Part)
{
    return _Part==TW_PICKER_HUE || _Part==TW_PICKER_SV || _Part==TW_PICKER_ALPHA;
}

// Mouse over a picker while nothing is dragged: no row highlight, and the
// cursor tells whether it can be worked. False if the mouse is not over one.
static bool CTwBar_PickerHover(CTwBar *_Bar, int _X, int _Y)
{
    CTwPickerPlace P;
    if( !CTwBar_PickerAt(_Bar, _X, _Y, &P) )
        return false;
    int Part = CTwBar_PickerPartAt(_Bar, &P, _X, _Y);
    if( Part==TW_PICKER_HEX )
        ANT_SET_CURSOR(IBeam);      // read-only too: the code can be selected and copied
    else if( IsPickerDragPart(Part) && P.m_Atom->m_ReadOnly )
        ANT_SET_CURSOR(No);
    else
        ANT_SET_CURSOR(Arrow);
    return true;
}

// The hex code field of a picker: an edit in place, as a string value's, from
// the bar's value column to its right edge. Typing or pasting a code there and
// pressing Enter sets the color (see CTwBar_EditInPlaceEnd).
static void CTwBar_PickerEditHex(CTwBar *_Bar, const CTwPickerPlace *_P, int _X, int _Y)
{
    if( _Bar->m_EditInPlace.m_Active && _Bar->m_EditInPlace.m_Var==_P->m_Atom )
    {
        CTwBar_EditInPlaceMouseMove(_Bar, _X, _Y, false);   // place the caret
        return;
    }
    CTwBar_EditInPlaceStart(_Bar, _P->m_Atom, _Bar->m_VarX1, _P->m_Layout.m_Hex.y0-_Bar->m_PosY, _Bar->m_VarX2-_Bar->m_VarX1-1);
    if( CTwBar_EditInPlaceIsReadOnly(_Bar) )
        CTwBar_EditInPlaceMouseMove(_Bar, _X, _Y, false);
}

// Sets the color the knob of part _Part picks at (_X,_Y) and writes it.
static void CTwBar_PickerPick(const CTwPickerPlace *_P, int _Part, int _X, int _Y)
{
    float Current[4], Rgba[4];
    CTwVarAtom_PickerReadSync(_P->m_Atom, Current);
    if( TwColorPicker_PickAt(&_P->m_Atom->m_Val.m_Picker.m_State, &_P->m_Layout, _Part, _X, _Y, Rgba) )
        CTwVarAtom_PickerWrite(_P->m_Atom, Current, Rgba);
}

// Left button on a picker: on the hue strip, the saturation x value rectangle
// or the alpha strip it sets the color there and starts dragging that knob,
// which then follows the mouse wherever it goes, clamped to the part. Any
// click on a picker is its own, read-only or not. Releasing ends the drag.
static bool CTwBar_PickerMouseButton(CTwBar *_Bar, ETwMouseButtonID _Button, bool _Pressed, int _X, int _Y)
{
    if( !_Pressed && _Bar->m_PickerDragVar!=NULL )
    {
        _Bar->m_PickerDragVar = NULL;
        _Bar->m_MouseDrag = false;
        return true;
    }
    CTwPickerPlace P;
    if( !_Pressed || _Button!=TW_MOUSE_LEFT || _Bar->m_MouseDrag || !CTwBar_PickerAt(_Bar, _X, _Y, &P) )
        return false;
    int Part = CTwBar_PickerPartAt(_Bar, &P, _X, _Y);
    if( Part==TW_PICKER_HEX )
    {
        CTwBar_PickerEditHex(_Bar, &P, _X, _Y);
        return true;
    }
    if( _Bar->m_EditInPlace.m_Active )     // a click elsewhere ends an edit, as on any row
        CTwBar_EditInPlaceEnd(_Bar, true);
    if( P.m_Atom->m_ReadOnly || !IsPickerDragPart(Part) )
        return true;
    CTwBar_PickerPick(&P, Part, _X, _Y);
    _Bar->m_MouseDrag = true;
    _Bar->m_PickerDragVar = P.m_Atom;
    _Bar->m_PickerDragPart = Part;
    return true;
}

static void CTwBar_PickerDrag(CTwBar *_Bar, int _X, int _Y)
{
    CTwPickerPlace P;
    if( CTwBar_PickerPlaceOf(_Bar, _Bar->m_PickerDragVar, &P) )
        CTwBar_PickerPick(&P, _Bar->m_PickerDragPart, _X, _Y);
}

// The plot whose rows contain (_X,_Y), as CTwBar_BlockAt.
static bool CTwBar_PlotAt(const CTwBar *_Bar, int _X, int _Y, CTwPlotPlace *_P)
{
    CTwBlockPlace B;
    return CTwBar_BlockAt(_Bar, _X, _Y, &B) && CTwBar_PlotPlace(_Bar, &B, _P);
}

// Where _Atom's plot is now, if any of it is on screen.
static bool CTwBar_PlotPlaceOf(const CTwBar *_Bar, const CTwVarAtom *_Atom, CTwPlotPlace *_P)
{
    CTwBlockPlace B;
    return CTwBar_BlockPlaceOf(_Bar, _Atom, &B) && CTwBar_PlotPlace(_Bar, &B, _P);
}

// Mouse over a plot while nothing is dragged: the cursor readout and the
// buttons' highlight. False if the mouse is not over a plot.
static bool CTwBar_PlotHover(CTwBar *_Bar, int _X, int _Y)
{
    CTwPlotPlace P;
    _Bar->m_PlotHoverVar = NULL;
    _Bar->m_PlotHighlightBtn = -1;
    if( !CTwBar_PlotAt(_Bar, _X, _Y, &P) )
        return false;
    _Bar->m_PlotHoverVar = P.m_Atom;
    _Bar->m_PlotHoverX = _X;
    _Bar->m_PlotHoverY = _Y;
    _Bar->m_PlotHighlightBtn = CTwBar_PlotButtonAt(_Bar, &P, _X, _Y);
    ANT_SET_CURSOR(Arrow);
    return true;
}

// Left button on a plot: an A button returns its axis to autoscale, a lock
// button toggles without moving the view, the plot itself starts panning, the
// rest does nothing. Releasing ends the pan.
static bool CTwBar_PlotMouseButton(CTwBar *_Bar, ETwMouseButtonID _Button, bool _Pressed, int _X, int _Y)
{
    if( !_Pressed && _Bar->m_PlotDragVar!=NULL )
    {
        _Bar->m_PlotDragVar = NULL;
        _Bar->m_MouseDrag = false;
        ANT_SET_CURSOR(Arrow);
        return true;
    }
    CTwPlotPlace P;
    if( !_Pressed || _Button!=TW_MOUSE_LEFT || _Bar->m_MouseDrag || !CTwBar_PlotAt(_Bar, _X, _Y, &P) )
        return false;
    struct CTwPlotVal *Plot = &P.m_Atom->m_Val.m_Plot;
    int Btn = CTwBar_PlotButtonAt(_Bar, &P, _X, _Y);
    if( Btn>=0 )
    {
        int Axis = Btn/3, Which = Btn%3;
        if( Which==TW_PLOT_BTN_AUTO )
            Plot->m_Auto[Axis] = true;
        else
        {
            // A lock never moves the view. Unlocking lets autoscale move that
            // bound, and a y lock also bounds the x fit; an axis in autoscale
            // that would move because of the toggle leaves autoscale instead,
            // its A button bright to refit it.
            TwPlotXY Data = CTwBar_PlotData(P.m_Atom);
            struct CTwPlotVal Before = *Plot;
            Plot->m_Lock[Axis][Which] = !Plot->m_Lock[Axis][Which];
            struct CTwPlotVal After = *Plot;
            CTwPlot_UpdateAutoView(&Before, &Data);
            CTwPlot_UpdateAutoView(&After, &Data);
            for( int a=0; a<2; ++a )
                if( Plot->m_Auto[a] && (After.m_View[a][0]!=Before.m_View[a][0] || After.m_View[a][1]!=Before.m_View[a][1]) )
                {
                    Plot->m_View[a][0] = Before.m_View[a][0];
                    Plot->m_View[a][1] = Before.m_View[a][1];
                    Plot->m_Auto[a] = false;
                }
        }
        return true;
    }
    if( !CTwPlotPlace_InGraph(&P, _X, _Y) )
        return true;
    _Bar->m_MouseDrag = true;
    _Bar->m_PlotDragVar = P.m_Atom;
    _Bar->m_MouseOriginX = _X;
    _Bar->m_MouseOriginY = _Y;
    memcpy(_Bar->m_PlotDragView, Plot->m_View, sizeof(_Bar->m_PlotDragView));
    _Bar->m_PlotHoverVar = NULL;
    ANT_SET_CURSOR(Move);
    return true;
}

// Panning: the point grabbed stays under the mouse. An axis that moves leaves
// autoscale; an axis with a locked bound does not move.
static void CTwBar_PlotDrag(CTwBar *_Bar, int _X, int _Y)
{
    CTwPlotPlace P;
    if( !CTwBar_PlotPlaceOf(_Bar, _Bar->m_PlotDragVar, &P) )
        return;
    struct CTwPlotVal *Plot = &P.m_Atom->m_Val.m_Plot;
    int d[2] = { _X-_Bar->m_MouseOriginX, _Y-_Bar->m_MouseOriginY };
    double p0[2] = { P.m_Area.x0, P.m_Area.y1 }, p1[2] = { P.m_Area.x1, P.m_Area.y0 };
    for( int a=0; a<2; ++a )
    {
        if( (d[a]==0 && Plot->m_Auto[a]) || Plot->m_Lock[a][0] || Plot->m_Lock[a][1] )
            continue;
        const double *v0 = _Bar->m_PlotDragView[a];
        double shift = TwPlot_FromPixel(v0, p0[a], p1[a], p0[a]+d[a]) - v0[0];
        Plot->m_View[a][0] = v0[0]-shift;
        Plot->m_View[a][1] = v0[1]-shift;
        Plot->m_Auto[a] = false;
    }
}

// Wheel over a plot zooms around the mouse: over the x numbers along the bottom
// only x, over the y numbers along the left only y, elsewhere both. A locked
// bound stays put: the zoom is around it instead, and an axis locked at both
// ends does not zoom. Over the header and the buttons it does nothing, and does
// not scroll the bar either.
static bool CTwBar_PlotWheel(CTwBar *_Bar, int _Pos, int _PrevPos, int _X, int _Y)
{
    CTwPlotPlace P;
    if( !CTwBar_PlotAt(_Bar, _X, _Y, &P) )
        return false;
    if( _Pos==_PrevPos || !CTwPlotPlace_InGraph(&P, _X, _Y) )
        return true;
    struct CTwPlotVal *Plot = &P.m_Atom->m_Val.m_Plot;
    int ch = _Bar->m_Font->m_CharHeight;
    bool InXNumbers = _Y>=P.m_Area.y1-ch;
    bool InYNumbers = _X<=P.m_Area.x0+2+TwPlot_TextWidth(_Bar->m_Font, "-0.000");
    bool Zoom[2] = { !InYNumbers || InXNumbers, !InXNumbers || InYNumbers };
    double Factor = pow(0.8, _Pos-_PrevPos);   // wheel up zooms in
    double Pivot[2] = { TwPlot_FromPixel(Plot->m_View[0], P.m_Area.x0, P.m_Area.x1, _X),
                        TwPlot_FromPixel(Plot->m_View[1], P.m_Area.y1, P.m_Area.y0, _Y) };
    for( int a=0; a<2; ++a )
    {
        if( !Zoom[a] || (Plot->m_Lock[a][0] && Plot->m_Lock[a][1]) )
            continue;
        if( Plot->m_Lock[a][0] )
            Pivot[a] = Plot->m_View[a][0];
        else if( Plot->m_Lock[a][1] )
            Pivot[a] = Plot->m_View[a][1];
        TwPlot_Zoom(Plot->m_View[a], Factor, Pivot[a]);
        Plot->m_Auto[a] = false;
    }
    return true;
}

// Draws the button of HierTag row _H, whose row starts at _Yh: its rect (or, for an
// info line, nothing; for a separator, a rule). Shared by the full-width pass, which
// draws before the labels so the label lies on top of the rect, and the per-row pass.
static void CTwBar_DrawButton(CTwBar *_Bar, int _H, int _Vx0, int _Yh, int _Bw)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    int cbx0, cbx1;
    if( _Bar->m_ButtonAlign == BUTTON_ALIGN_LEFT )
    {
        cbx0 = _Vx0+2;
        cbx1 = _Vx0+_Bw;
    }
    else if( _Bar->m_ButtonAlign == BUTTON_ALIGN_CENTER )
    {
        // Halve the width, not the sum of the two absolute edges: only the
        // former truncates the same way the old m_PosX+(m_VarX1+m_VarX2)/2 did
        // once m_PosX goes negative (bar dragged off the left of the window).
        int cbmid = _Vx0+(_Bar->m_PosX+_Bar->m_VarX2-_Vx0)/2;
        cbx0 = cbmid-_Bw/2+1;
        cbx1 = cbmid+_Bw/2-1;
    }
    else
    {
        // BUTTON_ALIGN_RIGHT (default): span the whole value
        // column, matching the width/position of every other
        // widget type (color swatches, text-edit boxes, ...)
        // instead of a narrow button squeezed at the right edge.
        cbx0 = _Vx0+1;
        cbx1 = _Bar->m_PosX+_Bar->m_VarX2-2;
    }
    int cby0 = _Yh+3;
    int cby1 = _Yh+_Bar->m_Font->m_CharHeight-3;
    if( !((CTwVarAtom *)_Bar->m_HierTags.items[_H].m_Var)->m_ReadOnly )
    {
        double BtnAutoDelta = TwGetTimeSeconds() - _Bar->m_HighlightClickBtnAuto;
        if( (_Bar->m_HighlightClickBtn || (BtnAutoDelta>=0 && BtnAutoDelta<0.1)) && _H==_Bar->m_HighlightedLine )
        {
            cbx0--; cby0--; cbx1--; cby1--;
            Gr->DrawRect(Gr, cbx0+2, cby0+2, cbx1+2, cby1+2, _Bar->m_ColHighBtn, _Bar->m_ColHighBtn, _Bar->m_ColHighBtn, _Bar->m_ColHighBtn);
            Gr->DrawLine(Gr, cbx0+3, cby1+3, cbx1+4, cby1+3, 0xAF000000, 0xAF000000, false);
            Gr->DrawLine(Gr, cbx1+3, cby0+3, cbx1+3, cby1+3, 0xAF000000, 0xAF000000, false);                       
            Gr->DrawLine(Gr, cbx0+2, cby0+2, cbx0+2, cby1+2, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx0+2, cby1+2, cbx1+2, cby1+2, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx1+2, cby1+2, cbx1+2, cby0+2, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx1+2, cby0+2, cbx0+2, cby0+2, _Bar->m_ColLine, _Bar->m_ColLine, false);
        }
        else
        {
            Gr->DrawRect(Gr, cbx0+2, cby1+1, cbx1+2, cby1+2, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000);
            Gr->DrawRect(Gr, cbx1+1, cby0+2, cbx1+2, cby1, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000, (_H==_Bar->m_HighlightedLine)?0xAF000000:0x7F000000);
            Gr->DrawRect(Gr, cbx0, cby0, cbx1, cby1, (_H==_Bar->m_HighlightedLine)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_H==_Bar->m_HighlightedLine)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_H==_Bar->m_HighlightedLine)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_H==_Bar->m_HighlightedLine)?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
            Gr->DrawLine(Gr, cbx0, cby0, cbx0, cby1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx0, cby1, cbx1, cby1, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx1, cby1, cbx1, cby0, _Bar->m_ColLine, _Bar->m_ColLine, false);
            Gr->DrawLine(Gr, cbx1, cby0, cbx0, cby0, _Bar->m_ColLine, _Bar->m_ColLine, false);
        }
    }
    else if( ((CTwVarAtom *)_Bar->m_HierTags.items[_H].m_Var)->m_Val.m_Button.m_Callback!=NULL )
    {
        Gr->DrawRect(Gr, cbx0+1, cby0+1, cbx1+1, cby1+1, _Bar->m_ColBtn, _Bar->m_ColBtn, _Bar->m_ColBtn, _Bar->m_ColBtn);
    }
    else if( ((CTwVarAtom *)_Bar->m_HierTags.items[_H].m_Var)->m_Val.m_Button.m_Separator==1 )
    {
        int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;
        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX0+_Bar->m_HierTags.items[_H].m_Level*group_indent_px, _Yh+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2, _Yh+_Bar->m_Font->m_CharHeight/2, _Bar->m_ColSeparator, _Bar->m_ColSeparator, false);
    }
}

void CTwBar_Draw(CTwBar *_Bar, int _DrawPart)
{
    PERF( PerfTimer Timer; double DT; )

    assert(_Bar->m_Font);
    ITwGraph *Gr = g_TwMgr->m_Graph;

    _Bar->m_CustomRecords.count = 0;

    if( (float)(TwGetTimeSeconds())>_Bar->m_LastUpdateTime+_Bar->m_UpdatePeriod )
        CTwBar_NotUpToDate(_Bar);

    if( _Bar->m_HighlightedLine!=_Bar->m_HighlightedLinePrev )
    {
        _Bar->m_HighlightedLinePrev = _Bar->m_HighlightedLine;
        CTwBar_NotUpToDate(_Bar);
    }

    if( _Bar->m_IsHelpBar && g_TwMgr->m_HelpBarNotUpToDate )
        CTwMgr_UpdateHelpBar(g_TwMgr);

    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);

    if( !_Bar->m_IsMinimized )
    {
        int y = _Bar->m_PosY+1;
        int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;

        color32 colBg = _Bar->m_ColBg, colBg1 = _Bar->m_ColBg1, colBg2 = _Bar->m_ColBg2;
        if( _Bar->m_DrawHandles || _Bar->m_IsPopupList )
        {
            unsigned int alphaMin = 0x70;
            if( _Bar->m_IsPopupList )
                alphaMin = 0xa0;
            if( (colBg>>24)<alphaMin )
                colBg = (colBg&0xffffff)|(alphaMin<<24);
            if( (colBg1>>24)<alphaMin )
                colBg1 = (colBg1&0xffffff)|(alphaMin<<24);
            if( (colBg2>>24)<alphaMin )
                colBg2 = (colBg2&0xffffff)|(alphaMin<<24);
        }

        // Draw title
        if( !_Bar->m_IsPopupList )
        {
            PERF( Timer.Reset(); )
            if( _DrawPart&DRAW_BG )
            {
                // Title background uses the resolved title height below.
                if( _Bar->m_HighlightTitle || _Bar->m_MouseDragTitle )
                    Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px-1, _Bar->m_ColTitleHighBg, _Bar->m_ColTitleHighBg, _Bar->m_ColTitleHighBg, _Bar->m_ColTitleHighBg);
                else if (_Bar->m_DrawHandles)
                    Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px-1, _Bar->m_ColTitleBg, _Bar->m_ColTitleBg, colBg2, colBg1);
                else
                    Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px-1, _Bar->m_ColTitleBg, _Bar->m_ColTitleBg, colBg2, colBg1);
            }
            if( _DrawPart&DRAW_CONTENT )
            {
                const color32 COL0 = 0x50ffffff;
                const color32 COL1 = 0x501f1f1f;
                Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width-1, y, COL0, COL0, COL1, COL1);
                if( _Bar->m_ColTitleShadow!=0 )
                    Gr->DrawText(Gr, _Bar->m_TitleTextObj, _Bar->m_PosX+(_Bar->m_Width-_Bar->m_TitleWidth)/2+1, _Bar->m_PosY+1, _Bar->m_ColTitleShadow, 0);
                Gr->DrawText(Gr, _Bar->m_TitleTextObj, _Bar->m_PosX+(_Bar->m_Width-_Bar->m_TitleWidth)/2, _Bar->m_PosY, _Bar->m_ColTitleText, 0);
            }
            y = _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px-1;
            if( _DrawPart&DRAW_CONTENT && _Bar->m_DrawHandles )
                Gr->DrawLine(Gr, _Bar->m_PosX, y, _Bar->m_PosX+_Bar->m_Width-1, y, 0x30ffffff, 0x30ffffff, false); // 0x80afafaf);
            y++;
            PERF( DT = Timer.GetTime(); printf("Title=%.4fms ", 1000.0*DT); )
        }

        // Draw background
        PERF( Timer.Reset(); )
        if( _DrawPart&DRAW_BG )
        {
            Gr->DrawRect(Gr, _Bar->m_PosX, y, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Height-1, colBg2, colBg1, colBg1, colBg);
            //Gr->DrawRect(Gr, _Bar->m_PosX, y, _Bar->m_PosX+_Bar->m_VarX0-5, _Bar->m_PosY+_Bar->m_Height-1, _Bar->m_ColHierBg, _Bar->m_ColHierBg, _Bar->m_ColHierBg, _Bar->m_ColHierBg);
            Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2+3, y, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Height-1, _Bar->m_ColHierBg, _Bar->m_ColHierBg, _Bar->m_ColHierBg, _Bar->m_ColHierBg);
            CTwBar_DrawTabRail(_Bar, DRAW_BG, colBg1, colBg2);
        }

        if( _DrawPart&DRAW_CONTENT )
        {
            // Draw highlighted line. A row of a multiline-text atom's block never highlights:
            // all K rows are one variable, not K distinct ones, so a per-row highlight band
            // would cut a stray stripe across what is drawn as one seamless paragraph.
            // Nor does a plot's, or any other block of rows: it is one widget over all its rows.
            bool HasHighlightedLine = _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count
                                      && CTwVar_BlockLines(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)==1;
            if( HasHighlightedLine && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var!=NULL
                && (CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)
                    || (!((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly && !_Bar->m_IsHelpBar
                        && !CTwVar_IsCustom(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) ) ) )
            {
                int y0 = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine);
                Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px+group_indent_px*_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level, y0+1, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight-1+_Bar->m_LineSep-1, _Bar->m_ColHighBg0, _Bar->m_ColHighBg0, _Bar->m_ColHighBg1, _Bar->m_ColHighBg1);
                int eps = (g_TwMgr->m_GraphAPI==TW_OPENGL || g_TwMgr->m_GraphAPI==TW_OPENGL_CORE) ? 1 : 0;
                if( !_Bar->m_EditInPlace.m_Active )
                    Gr->DrawLine(Gr, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px+group_indent_px*_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level, y0+_Bar->m_Font->m_CharHeight+_Bar->m_LineSep-1+eps, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight+_Bar->m_LineSep-1+eps, _Bar->m_ColUnderline, _Bar->m_ColUnderline, false);
            }
            else if( HasHighlightedLine && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
            {
                int y0 = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine);
                color32 col = ColorBlend(_Bar->m_ColHighBg0, _Bar->m_ColHighBg1, 0.5f);
                CTwVarAtom *Atom = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                if( !IsCustomType(Atom->m_Type)
                    && !(Atom->m_Type==TW_TYPE_BUTTON && Atom->m_Val.m_Button.m_Callback==NULL) )
                    Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px+group_indent_px*_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level, y0+1, _Bar->m_PosX+_Bar->m_VarX2, y0+_Bar->m_Font->m_CharHeight-1+_Bar->m_LineSep-1, col, col, col, col);
                else
                    Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px+group_indent_px*_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level, y0+1, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px+group_indent_px*_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level+4, y0+_Bar->m_Font->m_CharHeight-1+_Bar->m_LineSep-1, col, col, col, col);
            }
            color32 clight = 0x5FFFFFFF; // bar contour
            Gr->DrawLine(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX, _Bar->m_PosY+_Bar->m_Height, clight, clight, false);
            Gr->DrawLine(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY, clight, clight, false);
            Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY+_Bar->m_Height, clight, clight, false);
            Gr->DrawLine(Gr, _Bar->m_PosX, _Bar->m_PosY+_Bar->m_Height, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY+_Bar->m_Height, clight, clight, false);
            int dshad = 3;  // bar shadows
            color32 cshad = (((_Bar->m_Color>>24)/2)<<24) & 0xFF000000;
            Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY+_Bar->m_Height, _Bar->m_PosX+dshad, _Bar->m_PosY+_Bar->m_Height+dshad, 0, cshad, 0, 0);
            Gr->DrawRect(Gr, _Bar->m_PosX+dshad+1, _Bar->m_PosY+_Bar->m_Height, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Height+dshad, cshad, cshad, 0, 0);
            Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY+_Bar->m_Height, _Bar->m_PosX+_Bar->m_Width+dshad, _Bar->m_PosY+_Bar->m_Height+dshad, cshad, 0, 0, 0);
            Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width+dshad, _Bar->m_PosY+dshad, 0, 0, cshad, 0);
            Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_Width, _Bar->m_PosY+dshad+1, _Bar->m_PosX+_Bar->m_Width+dshad, _Bar->m_PosY+_Bar->m_Height-1, cshad, 0, cshad, 0);
            PERF( DT = Timer.GetTime(); printf("Bg=%.4fms ", 1000.0*DT); )

            CTwBar_DrawTabRail(_Bar, DRAW_CONTENT, colBg1, colBg2);

            // Draw hierarchy handle
            PERF( Timer.Reset(); )
            CTwBar_DrawHierHandle(_Bar);
            PERF( DT = Timer.GetTime(); printf("Handles=%.4fms ", 1000.0*DT); )

            // Full-width buttons: their rect covers the label column, so it is drawn
            // before the labels, and the caption listed there lies on top of it.
            if( !_Bar->m_IsPopupList )
            {
                int bw = IncrBtnWidth(_Bar->m_Font->m_CharHeight);
                for( int h=0; h<(int)_Bar->m_HierTags.count; ++h )
                {
                    const CTwVar *Var = _Bar->m_HierTags.items[h].m_Var;
                    if( Var->m_FullWidth && !CTwVar_IsGroup(Var) && ((const CTwVarAtom *)Var)->m_Type==TW_TYPE_BUTTON )
                        CTwBar_DrawButton(_Bar, h, CTwBar_RowWidgetX0(_Bar, Var, _Bar->m_HierTags.items[h].m_Level),
                                          _Bar->m_PosY+_Bar->m_VarY0+h*(_Bar->m_Font->m_CharHeight+_Bar->m_LineSep), bw);
                }
            }

            // Draw labels
            PERF( Timer.Reset(); )
            Gr->DrawText(Gr, _Bar->m_LabelsTextObj, CTwBar_ContentX0(_Bar)+group_indent_px+_Bar->m_Style.geometry.label_origin_after_indent_px, _Bar->m_PosY+_Bar->m_VarY0, 0 /*_Bar->m_ColLabelText*/, 0);
            PERF( DT = Timer.GetTime(); printf("Labels=%.4fms ", 1000.0*DT); )

            // Draw values
            if( !_Bar->m_IsPopupList )
            {
                PERF( Timer.Reset(); )
                Gr->DrawText(Gr, _Bar->m_ValuesTextObj, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY0, 0 /*_Bar->m_ColValText*/, 0 /*_Bar->m_ColValBg*/);
                PERF( DT = Timer.GetTime(); printf("Values=%.4fms ", 1000.0*DT); )
            }

            // Draw preview for color values and draw buttons and custom types
            int h, nh = (int)_Bar->m_HierTags.count;
            int yh = _Bar->m_PosY+_Bar->m_VarY0;
            int bw = IncrBtnWidth(_Bar->m_Font->m_CharHeight);
            for( h=0; h<nh; ++h )
            {
                // Every widget X below reads vx0 rather than m_VarX1 directly, so "full_width"
                // widens each widget kind uniformly - see CTwBar_RowWidgetX0.
                int vx0 = CTwBar_RowWidgetX0(_Bar, _Bar->m_HierTags.items[h].m_Var, _Bar->m_HierTags.items[h].m_Level);
                if( CTwVar_IsGroup(_Bar->m_HierTags.items[h].m_Var) )
                {
                    const CTwVarGroup * Grp = ((const CTwVarGroup *)_Bar->m_HierTags.items[h].m_Var);
                    if( Grp->m_SummaryCallback==CColorExt_SummaryCB && Grp->m_StructValuePtr!=NULL )
                    {
                        // draw color value
                        if( Grp->m_Vars.count>0 && Grp->m_Vars.items[0]!=NULL && !CTwVar_IsGroup(Grp->m_Vars.items[0]) )
                            CTwVarAtom_ValueToDouble((CTwVarAtom *)Grp->m_Vars.items[0]); // force ext update
                        int ydecal = (g_TwMgr->m_GraphAPI==TW_OPENGL || g_TwMgr->m_GraphAPI==TW_OPENGL_CORE) ? 1 : 0;
                        const int checker = 8;
                        for( int c=0; c<checker; ++c )
                            Gr->DrawRect(Gr, vx0+(c*(_Bar->m_PosX+_Bar->m_VarX2-vx0))/checker, yh+1+ydecal+((c%2)*(_Bar->m_Font->m_CharHeight-2))/2, vx0-1+((c+1)*(_Bar->m_PosX+_Bar->m_VarX2-vx0))/checker, yh+ydecal+(((c%2)+1)*(_Bar->m_Font->m_CharHeight-2))/2, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff);
                        Gr->DrawRect(Gr, vx0, yh+1+ydecal, _Bar->m_PosX+_Bar->m_VarX2-1, yh+ydecal+_Bar->m_Font->m_CharHeight-2, 0xbfffffff, 0xbfffffff, 0xbfffffff, 0xbfffffff);
                        const CColorExt *colExt = (const CColorExt *)(Grp->m_StructValuePtr);
                        color32 col = Color32FromARGBi((colExt->m_HasAlpha ? colExt->A : 255), colExt->R, colExt->G, colExt->B);
                        if( col!=0 )
                            Gr->DrawRect(Gr, vx0, yh+1+ydecal, _Bar->m_PosX+_Bar->m_VarX2-1, yh+ydecal+_Bar->m_Font->m_CharHeight-2, col, col, col, col);
                        /*
                        Gr->DrawLine(Gr, vx0-1, yh, _Bar->m_PosX+_Bar->m_VarX2+1, yh, 0xff000000, 0xff000000, false);
                        Gr->DrawLine(Gr, vx0-1, yh+_Bar->m_Font->m_CharHeight, _Bar->m_PosX+_Bar->m_VarX2+1, yh+_Bar->m_Font->m_CharHeight, 0xff000000, 0xff000000, false);
                        Gr->DrawLine(Gr, vx0-1, yh, vx0-1, yh+_Bar->m_Font->m_CharHeight, 0xff000000, 0xff000000, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2, yh, _Bar->m_PosX+_Bar->m_VarX2, yh+_Bar->m_Font->m_CharHeight, 0xff000000, 0xff000000, false);
                        */
                    }
                    //else if( Grp->m_SummaryCallback==CustomTypeSummaryCB && Grp->m_StructValuePtr!=NULL )
                    //{
                    //}
                }
                else if( ((CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Type==TW_TYPE_BUTTON && !_Bar->m_IsPopupList )
                {
                    if( !_Bar->m_HierTags.items[h].m_Var->m_FullWidth )  // full-width ones are drawn before the labels
                        CTwBar_DrawButton(_Bar, h, vx0, yh, bw);
                }
                else if( CTwVar_IsCustom(_Bar->m_HierTags.items[h].m_Var) )
                {   // record custom types
                    CMemberProxy *mProxy = ((CTwVarAtom *)_Bar->m_HierTags.items[h].m_Var)->m_Val.m_Custom.m_MemberProxy;
                    if( mProxy!=NULL && mProxy->m_StructProxy!=NULL )
                    {
                        CCustomRecord *rec = CTwBar_CustomMap_Find(_Bar, mProxy->m_StructProxy);
                        int xMin = _Bar->m_PosX + _Bar->m_VarX0 + _Bar->m_HierTags.items[h].m_Level*group_indent_px;
                        int xMax = _Bar->m_PosX + _Bar->m_VarX2 - 2;
                        int yMin = yh + 1;
                        int yMax = yh + _Bar->m_Font->m_CharHeight;
                        if( rec==NULL )
                        {
                            CCustomEntry entry;
                            entry.m_Key = mProxy->m_StructProxy;
                            entry.m_Value.m_IndexMin = entry.m_Value.m_IndexMax = mProxy->m_MemberIndex;
                            entry.m_Value.m_XMin = xMin;
                            entry.m_Value.m_XMax = xMax;
                            entry.m_Value.m_YMin = yMin;
                            entry.m_Value.m_YMax = yMax;
                            entry.m_Value.m_Y0 = 0; // will be filled by the draw loop below
                            entry.m_Value.m_Y1 = 0; // will be filled by the draw loop below
                            entry.m_Value.m_Var = mProxy->m_VarParent;
                            tw_da_append(&_Bar->m_CustomRecords, entry);
                        }
                        else
                        {
                            rec->m_IndexMin = min(rec->m_IndexMin, mProxy->m_MemberIndex);
                            rec->m_IndexMax = min(rec->m_IndexMax, mProxy->m_MemberIndex);
                            rec->m_XMin = min(rec->m_XMin, xMin);
                            rec->m_XMax = max(rec->m_XMax, xMax);
                            rec->m_YMin = min(rec->m_YMin, yMin);
                            rec->m_YMax = max(rec->m_YMax, yMax);
                            rec->m_Y0 = 0;
                            rec->m_Y1 = 0;
                            assert( rec->m_Var==mProxy->m_VarParent );
                        }
                    }
                }

                yh += _Bar->m_Font->m_CharHeight+_Bar->m_LineSep;
            }

            // Draw custom types
            for( size_t ci=0; ci<_Bar->m_CustomRecords.count; ++ci )
            {
                CStructProxy *sProxy = _Bar->m_CustomRecords.items[ci].m_Key;
                assert( sProxy!=NULL );
                CCustomRecord *r = &_Bar->m_CustomRecords.items[ci].m_Value;
                if( sProxy->m_CustomDrawCallback!=NULL )
                {
                    int y0 = r->m_YMin - max(r->m_IndexMin - sProxy->m_CustomIndexFirst, 0)*(_Bar->m_Font->m_CharHeight + _Bar->m_LineSep);
                    int y1 = y0 + max(sProxy->m_CustomIndexLast - sProxy->m_CustomIndexFirst + 1, 0)*(_Bar->m_Font->m_CharHeight + _Bar->m_LineSep) - 2;
                    if( y0<y1 )
                    {
                        r->m_Y0 = y0;
                        r->m_Y1 = y1;
                        Gr->ChangeViewport(Gr, r->m_XMin, r->m_YMin, r->m_XMax-r->m_XMin+1, r->m_YMax-r->m_YMin+1, 0, y0-r->m_YMin+1);
                        sProxy->m_CustomDrawCallback(r->m_XMax-r->m_XMin, y1-y0, sProxy->m_StructExtData, sProxy->m_StructClientData, _Bar, r->m_Var);
                        Gr->RestoreViewport(Gr);
                    }
                }
            }

            CTwBar_DrawPlots(_Bar);
            CTwBar_DrawPickers(_Bar);

            if( _Bar->m_DrawHandles && !_Bar->m_IsPopupList )
            {
                // Draw -/+/o/click/v buttons
                if( (_Bar->m_DrawIncrDecrBtn || _Bar->m_DrawClickBtn || _Bar->m_DrawListBtn || _Bar->m_DrawBoolBtn || _Bar->m_DrawRotoBtn) && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count )
                {
                    int y0 = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine);
                    if( _Bar->m_DrawIncrDecrBtn )
                    {
                        bool IsMin = false;
                        bool IsMax = false;
                        if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
                        {
                            const CTwVarAtom *Atom = ((const CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                            double v, vmin, vmax;
                            v = CTwVarAtom_ValueToDouble(Atom);
                            CTwVarAtom_MinMaxStepToDouble(Atom, &vmin, &vmax, NULL);
                            IsMax = (v>=vmax);
                            IsMin = (v<=vmin);
                        }

                        /*
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-2*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-bw-1, y0+_Bar->m_Font->m_CharHeight-2, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-1, y0+_Bar->m_Font->m_CharHeight-2, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        // [-]
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-2*bw+3+(bw>8?1:0), y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2-bw-2-(bw>8?1:0), y0+_Bar->m_Font->m_CharHeight/2, IsMin?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, IsMin?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, false);
                        // [+]
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw+3, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2-2, y0+_Bar->m_Font->m_CharHeight/2, IsMax?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, IsMax?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2, y0+_Bar->m_Font->m_CharHeight/2-bw/2+2, _Bar->m_PosX+_Bar->m_VarX2-bw/2, y0+_Bar->m_Font->m_CharHeight/2+bw/2-1, IsMax?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, IsMax?_Bar->m_ColValTextRO:_Bar->m_ColTitleText, false);
                        */
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-2*bw-1, y0+_Bar->m_Font->m_CharHeight-2, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightDecrBtn && !IsMin)?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-2*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-bw-1, y0+_Bar->m_Font->m_CharHeight-2, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn, (_Bar->m_HighlightIncrBtn && !IsMax)?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        // [-] and [+]: glyphs of the bar's font, in the two button rectangles above
                        CTwBar_DrawGlyphInRect(_Bar, TW_GLYPH_MINUS, _Bar->m_PosX+_Bar->m_VarX2-3*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-2*bw-1, y0+_Bar->m_Font->m_CharHeight-2, IsMin?_Bar->m_ColValTextRO:_Bar->m_ColTitleText);
                        CTwBar_DrawGlyphInRect(_Bar, TW_GLYPH_PLUS, _Bar->m_PosX+_Bar->m_VarX2-2*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-bw-1, y0+_Bar->m_Font->m_CharHeight-2, IsMax?_Bar->m_ColValTextRO:_Bar->m_ColTitleText);
                    }
                    else if( _Bar->m_DrawListBtn )
                    {
                        // [v]
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-1, y0+_Bar->m_Font->m_CharHeight-2, _Bar->m_HighlightListBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightListBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightListBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightListBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        {
                            // Same down-pointing arrow as the minimize button, in
                            // the largest square fitting the button.
                            int bx0 = _Bar->m_PosX+_Bar->m_VarX2-bw+1, by0 = y0+1;
                            int bwid = bw-2, bhgt = _Bar->m_Font->m_CharHeight-3;
                            int side = (bwid<bhgt) ? bwid : bhgt;
                            DrawButtonTriangle(Gr, bx0+(bwid-side)/2, by0+(bhgt-side)/2, side, true, false, _Bar->m_ColTitleText);
                        }
                    }
                    // Bool [<>] button: not drawn any more. The value cell itself now
                    // shows an empty or checked box, which already says what a click
                    // does; the hover highlight and click-to-toggle over the whole
                    // value cell are unchanged.
#if 0
                    else if( _Bar->m_DrawBoolBtn )
                    {
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-1, y0+_Bar->m_Font->m_CharHeight-2, _Bar->m_HighlightBoolBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightBoolBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightBoolBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightBoolBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        // [x]
                        //Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2-bw/6, y0+_Bar->m_Font->m_CharHeight/2-bw/6, _Bar->m_PosX+_Bar->m_VarX2-bw/2+bw/6, y0+_Bar->m_Font->m_CharHeight/2+bw/6, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        //Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2-bw/6, y0+_Bar->m_Font->m_CharHeight/2+bw/6, _Bar->m_PosX+_Bar->m_VarX2-bw/2+bw/6, y0+_Bar->m_Font->m_CharHeight/2-bw/6, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        // [<>]
                        int s = bw/4;
                        int eps = 1;
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2-1, y0+_Bar->m_Font->m_CharHeight/2-s, _Bar->m_PosX+_Bar->m_VarX2-bw/2-s-1, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2-s-1, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2-bw/2-eps, y0+_Bar->m_Font->m_CharHeight/2+s+1-eps, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        //Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2+1, y0+_Bar->m_Font->m_CharHeight/2+s, _Bar->m_PosX+_Bar->m_VarX2-bw/2+s+1, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        //Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2+s+1, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2-bw/2+1, y0+_Bar->m_Font->m_CharHeight/2-s, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2+2, y0+_Bar->m_Font->m_CharHeight/2-s, _Bar->m_PosX+_Bar->m_VarX2-bw/2+s+2, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw/2+s+2, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_PosX+_Bar->m_VarX2-bw/2+1+eps, y0+_Bar->m_Font->m_CharHeight/2+s+1-eps, _Bar->m_ColTitleText, _Bar->m_ColTitleText, true);
                    }
#endif

                    if( _Bar->m_DrawRotoBtn )
                    {
                        // [o] rotoslider button
                        /*
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX1-bw-1, y0+1, _Bar->m_PosX+_Bar->m_VarX1-3, y0+_Bar->m_Font->m_CharHeight-2, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-2, y0+_Bar->m_Font->m_CharHeight/2-1, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-1, y0+_Bar->m_Font->m_CharHeight/2-1, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-3, y0+_Bar->m_Font->m_CharHeight/2+0, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2+0, y0+_Bar->m_Font->m_CharHeight/2+0, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-3, y0+_Bar->m_Font->m_CharHeight/2+1, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2+0, y0+_Bar->m_Font->m_CharHeight/2+1, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-2, y0+_Bar->m_Font->m_CharHeight/2+2, _Bar->m_PosX+_Bar->m_VarX1-bw+bw/2-1, y0+_Bar->m_Font->m_CharHeight/2+2, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        */
                        /*
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-2*bw-1, y0+_Bar->m_Font->m_CharHeight-2, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+0, y0+_Bar->m_Font->m_CharHeight/2-1, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+1, y0+_Bar->m_Font->m_CharHeight/2-1, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2-1, y0+_Bar->m_Font->m_CharHeight/2+0, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+2, y0+_Bar->m_Font->m_CharHeight/2+0, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2-1, y0+_Bar->m_Font->m_CharHeight/2+1, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+2, y0+_Bar->m_Font->m_CharHeight/2+1, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+0, y0+_Bar->m_Font->m_CharHeight/2+2, _Bar->m_PosX+_Bar->m_VarX2-3*bw+bw/2+1, y0+_Bar->m_Font->m_CharHeight/2+2, _Bar->m_ColTitleText, _Bar->m_ColTitleText, false);
                        */
                        Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX2-bw+1, y0+1, _Bar->m_PosX+_Bar->m_VarX2-1, y0+_Bar->m_Font->m_CharHeight-2, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn, _Bar->m_HighlightRotoBtn?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
                        // The dot: a disc the size of the RotoSlider's centre dot.
                        DrawDisc(_Bar->m_PosX+_Bar->m_VarX2-bw/2, y0+_Bar->m_Font->m_CharHeight/2, _Bar->m_Style.geometry.roto_center_dot_diameter_px, _Bar->m_ColTitleText);
                    }
                }
                

                // Draw value width slider
                if( !_Bar->m_HighlightValWidth )
                {
                    color32 col = _Bar->m_DarkText ? COLOR32_WHITE : _Bar->m_ColTitleText;
                    Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX1-2, _Bar->m_PosY+_Bar->m_VarY0-8, _Bar->m_PosX+_Bar->m_VarX1-1, _Bar->m_PosY+_Bar->m_VarY0-4, col, col, col, col);
                    Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-1, _Bar->m_PosY+_Bar->m_VarY0-3, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY0-3, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
                    Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY0-3, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY0-8, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
                }
                else
                {
                    color32 col = _Bar->m_DarkText ? COLOR32_WHITE : _Bar->m_ColTitleText;
                    Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX1-2, _Bar->m_PosY+_Bar->m_VarY0-8, _Bar->m_PosX+_Bar->m_VarX1-1, _Bar->m_PosY+_Bar->m_VarY1, col, col, col, col);
                    Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1-1, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
                    Gr->DrawLine(Gr, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_VarX1, _Bar->m_PosY+_Bar->m_VarY0-8, _Bar->m_ColLineShadow, _Bar->m_ColLineShadow, false);
                }

                // Draw labels & values headers
                if (_Bar->m_HighlightLabelsHeader) 
                {
                    Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX0, _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px, _Bar->m_PosX+_Bar->m_VarX1-4, _Bar->m_PosY+_Bar->m_VarY0-1, _Bar->m_ColHighBg0, _Bar->m_ColHighBg0, _Bar->m_ColHighBg1, _Bar->m_ColHighBg1);
                }
                if (_Bar->m_HighlightValuesHeader) 
                {
                    Gr->DrawRect(Gr, _Bar->m_PosX+_Bar->m_VarX1+2, _Bar->m_PosY+_Bar->m_Style.geometry.title_height_px, _Bar->m_PosX+_Bar->m_VarX2, _Bar->m_PosY+_Bar->m_VarY0-1, _Bar->m_ColHighBg0, _Bar->m_ColHighBg0, _Bar->m_ColHighBg1, _Bar->m_ColHighBg1);
                }
            }

            // Draw key shortcut text
            if( _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine==_Bar->m_ShortcutLine && !_Bar->m_IsPopupList && !_Bar->m_EditInPlace.m_Active )
            {
                PERF( Timer.Reset(); )  
                Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1+_Bar->m_Font->m_CharHeight, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg);
                Gr->DrawText(Gr, _Bar->m_ShortcutTextObj, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_ColShortcutText, 0);
                PERF( DT = Timer.GetTime(); printf("Shortcut=%.4fms ", 1000.0*DT); )
            }
            else if( (_Bar->m_HighlightLabelsHeader || _Bar->m_HighlightValuesHeader) && !_Bar->m_IsPopupList && !_Bar->m_EditInPlace.m_Active )
            {
                Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1+_Bar->m_Font->m_CharHeight, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg);
                Gr->DrawText(Gr, _Bar->m_HeadersTextObj, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_ColShortcutText, 0);
            }
            else if( _Bar->m_IsHelpBar )
            {
                if( g_TwMgr->m_KeyPressedTextObj && sdslen(g_TwMgr->m_KeyPressedStr)>0 ) // Draw key pressed
                {
                    if( g_TwMgr->m_KeyPressedBuildText )
                    {
                        sds Str = sdsdup(g_TwMgr->m_KeyPressedStr);
                        ClampText(&Str, _Bar->m_Font, _Bar->m_Width-2*_Bar->m_Font->m_CharHeight);
                        const char *StrC = Str;
                        g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, g_TwMgr->m_KeyPressedTextObj, &StrC, NULL, NULL, 1, g_TwMgr->m_HelpBar->m_Font, 0, 0);
                        sdsfree(Str);
                        g_TwMgr->m_KeyPressedBuildText = false;
                        g_TwMgr->m_KeyPressedTime = (float)TwGetTimeSeconds();
                    }
                    if( (float)TwGetTimeSeconds()>g_TwMgr->m_KeyPressedTime+1.0f ) // draw key pressed at least 1 second
                        sdsclear(g_TwMgr->m_KeyPressedStr);
                    PERF( Timer.Reset(); )  
                    Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1+_Bar->m_Font->m_CharHeight, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg);
                    Gr->DrawText(Gr, g_TwMgr->m_KeyPressedTextObj, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_ColShortcutText, 0);
                    PERF( DT = Timer.GetTime(); printf("KeyPressed=%.4fms ", 1000.0*DT); )  
                }
                else
                {
                    if( g_TwMgr->m_InfoBuildText )
                    {
                        sds Info = sdsnew("atb ");
                        char Ver[64];
                        sprintf(Ver, " %d.%02d", TW_VERSION/100, TW_VERSION%100);
                        Info = sdscat(Info, Ver);
                        ClampText(&Info, _Bar->m_Font, _Bar->m_Width-2*_Bar->m_Font->m_CharHeight);
                        const char *InfoC = Info;
                        g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, g_TwMgr->m_InfoTextObj, &InfoC, NULL, NULL, 1, g_TwMgr->m_HelpBar->m_Font, 0, 0);
                        sdsfree(Info);
                        g_TwMgr->m_InfoBuildText = false;
                    }
                    PERF( Timer.Reset(); )  
                    Gr->DrawRect(Gr, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight-2, _Bar->m_PosY+_Bar->m_VarY1+1+_Bar->m_Font->m_CharHeight, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg, _Bar->m_ColShortcutBg);
                    Gr->DrawText(Gr, g_TwMgr->m_InfoTextObj, CTwBar_ContentX0(_Bar)+_Bar->m_Font->m_CharHeight, _Bar->m_PosY+_Bar->m_VarY1+1, _Bar->m_ColInfoText, 0);
                    PERF( DT = Timer.GetTime(); printf("Info=%.4fms ", 1000.0*DT); )
                }
            }

            if( !_Bar->m_IsPopupList )
            {
                // Draw RotoSlider
                CTwBar_DrawRotoSlider(_Bar);

                // Draw EditInPlace
                CTwBar_EditInPlaceDraw(_Bar);
            }

            if( g_TwMgr->m_PopupBar!=NULL && _Bar!=g_TwMgr->m_PopupBar )
            {
                // darken bar if a popup bar is displayed
                Gr->DrawRect(Gr, _Bar->m_PosX, _Bar->m_PosY, _Bar->m_PosX+_Bar->m_Width-1, _Bar->m_PosY+_Bar->m_Height-1, 0x1F000000, 0x1F000000, 0x1F000000, 0x1F000000);
            }
        }
    }
    else // minimized
    {
        int vpx, vpy, vpw, vph;
        vpx = 0;
        vpy = 0;
        vpw = g_TwMgr->m_WndWidth;
        vph = g_TwMgr->m_WndHeight;
        if( g_TwMgr->m_IconMarginX>0 )
        {
            vpx = min(g_TwMgr->m_IconMarginX, vpw/3);
            vpw -= 2 * vpx;
        }
        if( g_TwMgr->m_IconMarginY>0 )
        {
            vpy = min(g_TwMgr->m_IconMarginY, vph/3);
            vph -= 2 * vpy;
        }

        int MinXOffset = 0, MinYOffset = 0;
        if( g_TwMgr->m_IconPos==3 )         // top-right
        {
            if( g_TwMgr->m_IconAlign==1 )   // horizontal
            {
                int n = max(1, vpw/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosX = vpx + vpw-((_Bar->m_MinNumber%n)+1)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosY = vpy + (_Bar->m_MinNumber/n)*_Bar->m_Font->m_CharHeight;
                MinYOffset = _Bar->m_Font->m_CharHeight;
                MinXOffset = -_Bar->m_TitleWidth;
            }
            else // vertical
            {
                int n = max(1, vph/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosY = vpy + (_Bar->m_MinNumber%n)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosX = vpx + vpw-((_Bar->m_MinNumber/n)+1)*_Bar->m_Font->m_CharHeight;
                MinXOffset = -_Bar->m_TitleWidth-_Bar->m_Font->m_CharHeight;
            }
        }
        else if( g_TwMgr->m_IconPos==2 )    // top-left
        {
            if( g_TwMgr->m_IconAlign==1 )   // horizontal
            {
                int n = max(1, vpw/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosX = vpx + (_Bar->m_MinNumber%n)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosY = vpy + (_Bar->m_MinNumber/n)*_Bar->m_Font->m_CharHeight;
                MinYOffset = _Bar->m_Font->m_CharHeight;
            }
            else // vertical
            {
                int n = max(1, vph/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosY = vpy + (_Bar->m_MinNumber%n)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosX = vpx + (_Bar->m_MinNumber/n)*_Bar->m_Font->m_CharHeight;
                MinXOffset = _Bar->m_Font->m_CharHeight;
            }
        }
        else if( g_TwMgr->m_IconPos==1 )    // bottom-right
        {
            if( g_TwMgr->m_IconAlign==1 )   // horizontal
            {
                int n = max(1, vpw/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosX = vpx + vpw-((_Bar->m_MinNumber%n)+1)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosY = vpy + vph-((_Bar->m_MinNumber/n)+1)*_Bar->m_Font->m_CharHeight;
                MinYOffset = -_Bar->m_Font->m_CharHeight;
                MinXOffset = -_Bar->m_TitleWidth;
            }
            else // vertical
            {
                int n = max(1, vph/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosY = vpy + vph-((_Bar->m_MinNumber%n)+1)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosX = vpx + vpw-((_Bar->m_MinNumber/n)+1)*_Bar->m_Font->m_CharHeight;
                MinXOffset = -_Bar->m_TitleWidth-_Bar->m_Font->m_CharHeight;
            }
        }
        else // bottom-left
        {
            if( g_TwMgr->m_IconAlign==1 )   // horizontal
            {
                int n = max(1, vpw/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosX = vpx + (_Bar->m_MinNumber%n)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosY = vpy + vph-((_Bar->m_MinNumber/n)+1)*_Bar->m_Font->m_CharHeight;
                MinYOffset = -_Bar->m_Font->m_CharHeight;
            }
            else // vertical
            {
                int n = max(1, vph/_Bar->m_Font->m_CharHeight-1);
                _Bar->m_MinPosY = vpy + vph-((_Bar->m_MinNumber%n)+1)*_Bar->m_Font->m_CharHeight;
                _Bar->m_MinPosX = vpx + (_Bar->m_MinNumber/n)*_Bar->m_Font->m_CharHeight;
                MinXOffset = _Bar->m_Font->m_CharHeight;
            }
        }

        if( _Bar->m_HighlightMaximize )
        {
            // Draw title
            if( _DrawPart&DRAW_BG )
            {
                Gr->DrawRect(Gr, _Bar->m_MinPosX, _Bar->m_MinPosY, _Bar->m_MinPosX+_Bar->m_Font->m_CharHeight, _Bar->m_MinPosY+_Bar->m_Font->m_CharHeight, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg);
                Gr->DrawRect(Gr, _Bar->m_MinPosX+MinXOffset, _Bar->m_MinPosY+MinYOffset, _Bar->m_MinPosX+MinXOffset+_Bar->m_TitleWidth+_Bar->m_Font->m_CharHeight, _Bar->m_MinPosY+MinYOffset+_Bar->m_Font->m_CharHeight, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg, _Bar->m_ColTitleUnactiveBg);
            }
            if( _DrawPart&DRAW_CONTENT )
            {
                if( _Bar->m_ColTitleShadow!=0 )
                    Gr->DrawText(Gr, _Bar->m_TitleTextObj, _Bar->m_MinPosX+MinXOffset+_Bar->m_Font->m_CharHeight/2, _Bar->m_MinPosY+1+MinYOffset, _Bar->m_ColTitleShadow, 0);
                Gr->DrawText(Gr, _Bar->m_TitleTextObj, _Bar->m_MinPosX+MinXOffset+_Bar->m_Font->m_CharHeight/2, _Bar->m_MinPosY+MinYOffset, _Bar->m_ColTitleText, 0);
            }
        }

        if( !_Bar->m_IsHelpBar )
        {
            // Draw maximize button
            int xm = _Bar->m_MinPosX+2, wm=TitleBtnSide(_Bar->m_Font->m_CharHeight);
            if( _DrawPart&DRAW_BG )
                DrawButtonFill(Gr, xm, _Bar->m_MinPosY+3, wm, _Bar->m_HighlightMaximize?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
            if( _DrawPart&DRAW_CONTENT )
            {
                DrawButtonOutline(Gr, xm, _Bar->m_MinPosY+3, wm, _Bar->m_ColLine, _Bar->m_ColLineShadow);
                DrawButtonTriangle(Gr, xm, _Bar->m_MinPosY+3, wm, false, true, _Bar->m_ColTitleText);
            }
        }
        else
        {
            // Draw help button
            int xm = _Bar->m_MinPosX+2, wm=TitleBtnSide(_Bar->m_Font->m_CharHeight);
            if( _DrawPart&DRAW_BG )
                DrawButtonFill(Gr, xm, _Bar->m_MinPosY+3, wm, _Bar->m_HighlightMaximize?_Bar->m_ColHighBtn:_Bar->m_ColBtn);
            if( _DrawPart&DRAW_CONTENT )
            {
                DrawButtonOutline(Gr, xm, _Bar->m_MinPosY+3, wm, _Bar->m_ColLine, _Bar->m_ColLineShadow);
                CTwBar_DrawButtonGlyph(_Bar, TW_GLYPH_HELP, xm, _Bar->m_MinPosY+3, wm, _Bar->m_ColTitleText);
            }
        }
    }
}

//  ---------------------------------------------------------------------------

// Whether (_X,_Y) is on the tab rail, under the title; never on a bar without tabs.
static bool CTwBar_InTabRail(const CTwBar *_Bar, int _X, int _Y)
{
    return _X>=_Bar->m_PosX && _X<_Bar->m_PosX+CTwBar_TabRailWidth(_Bar)
        && _Y>=_Bar->m_PosY+_Bar->m_Style.geometry.title_height_px && _Y<_Bar->m_PosY+_Bar->m_Height;
}

// The tab or rail arrow under (_X,_Y), TW_TABRAIL_NONE elsewhere and on a bar
// without tabs.
static int CTwBar_TabRailAt(const CTwBar *_Bar, int _X, int _Y)
{
    if( _Bar->m_IsMinimized || !CTwBar_InTabRail(_Bar, _X, _Y) )
        return TW_TABRAIL_NONE;
    return TwTabRail_HitTest(&_Bar->m_TabRail, _Bar->m_TabY0.items, _Bar->m_TabLengths.items, _Y-_Bar->m_PosY);
}

// Scrolls the tab rail by _Delta tabs if there are tabs hidden that way; returns
// whether it did.
static bool CTwBar_ScrollTabRail(CTwBar *_Bar, int _Delta)
{
    if( (_Delta<0 && !_Bar->m_TabRail.m_Up) || (_Delta>0 && !_Bar->m_TabRail.m_Down) )
        return false;
    _Bar->m_FirstTab += _Delta;
    CTwBar_NotUpToDate(_Bar);
    return true;
}

// A left button press on the tab rail: _Hit is what CTwBar_TabRailAt found there.
// A held arrow keeps scrolling, as the manager repeats the press.
static void CTwBar_TabRailPress(CTwBar *_Bar, int _Hit)
{
    if( _Hit==TW_TABRAIL_UP )
        CTwBar_ScrollTabRail(_Bar, -1);
    else if( _Hit==TW_TABRAIL_DOWN )
        CTwBar_ScrollTabRail(_Bar, +1);
    else if( _Hit>=0 && _Hit<(int)_Bar->m_TabNames.count && _Hit!=_Bar->m_ShownTab && !g_TwMgr->m_IsRepeatingMousePressed )
        CTwBar_ShowTab(_Bar, _Bar->m_TabNames.items[_Hit]);
}

// The tab _Var is on, searched for under _Grp, which is on tab _Inherited. NULL
// if it has none or is not under _Grp.
static const char *CTwVarGroup_TabOf(const CTwVarGroup *_Grp, const char *_Inherited, const CTwVar *_Var)
{
    for( size_t i=0; i<_Grp->m_Vars.count; ++i )
    {
        const CTwVar *Var = _Grp->m_Vars.items[i];
        const char *Tab = CTwVar_EffectiveTab(Var, _Inherited);
        if( Var==_Var )
            return Tab;
        if( CTwVar_IsGroup(Var) )
        {
            const char *Inner = CTwVarGroup_TabOf((const CTwVarGroup *)Var, Tab, _Var);
            if( Inner!=NULL )
                return Inner;
        }
    }
    return NULL;
}

bool CTwBar_MouseMotion(CTwBar *_Bar, int _X, int _Y)
{
    assert(g_TwMgr->m_Graph && g_TwMgr->m_WndHeight>0 && g_TwMgr->m_WndWidth>0);
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);
    
    bool Handled = false;
    bool CustomArea = false;
    if( !_Bar->m_IsMinimized )
    {
        bool InBar = (_X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Height);
        for( size_t ib=0; ib<g_TwMgr->m_Bars.count; ++ib )
            if( g_TwMgr->m_Bars.items[ib]!=NULL )
            {
                g_TwMgr->m_Bars.items[ib]->m_DrawHandles = false;
                g_TwMgr->m_Bars.items[ib]->m_HighlightTitle = false;
            }
        _Bar->m_DrawHandles = InBar;
        const int ContainedMargin = 32;

        if( !_Bar->m_MouseDrag )
        {   
            Handled = InBar;
            _Bar->m_HighlightedLine = -1;
            _Bar->m_HighlightIncrBtn = false;
            _Bar->m_HighlightDecrBtn = false;
            _Bar->m_HighlightRotoBtn = false;
            if( abs(_Bar->m_MouseOriginX-_X)>6 || abs(_Bar->m_MouseOriginY-_Y)>6 )
                _Bar->m_HighlightClickBtn = false;
            _Bar->m_HighlightListBtn = false;
            _Bar->m_HighlightTitle = false;
            _Bar->m_HighlightScroll = false;
            _Bar->m_HighlightUpScroll = false;
            _Bar->m_HighlightDnScroll = false;
            _Bar->m_HighlightMinimize = false;
            _Bar->m_HighlightFont = false;
            _Bar->m_HighlightSnap = false;
            _Bar->m_HighlightValWidth = false;
            _Bar->m_HighlightLabelsHeader = false;
            _Bar->m_HighlightValuesHeader = false;
            _Bar->m_HighlightTab = TW_TABRAIL_NONE;
            CTwBar_MultilineClearHighlights(_Bar); // set again below if the mouse is over one
            //if( InBar && _X>_Bar->m_PosX+_Bar->m_Font->m_CharHeight+1 && _X<_Bar->m_PosX+_Bar->m_VarX2 && _Y>=_Bar->m_PosY+_Bar->m_VarY0 && _Y<_Bar->m_PosY+_Bar->m_VarY1 )
            CTwVarAtom *HoveredMLAtom = InBar ? CTwBar_MultilineScrollbarAtomAt(_Bar, _X, _Y) : NULL;
            int TabHit = InBar ? CTwBar_TabRailAt(_Bar, _X, _Y) : TW_TABRAIL_NONE;
            if( TabHit!=TW_TABRAIL_NONE )
            {
                _Bar->m_HighlightTab = TabHit;
                ANT_SET_CURSOR(Arrow);
            }
            else if( InBar && (CTwBar_PlotHover(_Bar, _X, _Y) || CTwBar_PickerHover(_Bar, _X, _Y)) )
            {
                // over a plot or a color picker: its own cursor and readout, no row highlight
            }
            else if( HoveredMLAtom!=NULL )
            {   // mouse over a multiline-text atom's own scrollbar - takes priority
                // over the generic "mouse over var line" branch just below, since
                // that scrollbar lives inside the same value-column X range.
                struct CTwMultilineVal *ML = &HoveredMLAtom->m_Val.m_Multiline;
                if( _Y>=ML->m_ScrollY0 && _Y<ML->m_ScrollY1 )
                {
                    ML->m_HighlightScroll = true;
                  #ifdef ANT_WINDOWS
                    ANT_SET_CURSOR(NS);
                  #else
                    ANT_SET_CURSOR(Arrow);
                  #endif
                }
                else if( _Y<ML->m_ScrollY0 )
                {
                    ML->m_HighlightUpScroll = true;
                    ANT_SET_CURSOR(Arrow);
                }
                else
                {
                    ML->m_HighlightDnScroll = true;
                    ANT_SET_CURSOR(Arrow);
                }
            }
            else if( InBar && _X>CTwBar_ContentX0(_Bar)+2 && _X<_Bar->m_PosX+_Bar->m_VarX2 && _Y>=_Bar->m_PosY+_Bar->m_VarY0 && _Y<_Bar->m_PosY+_Bar->m_VarY1 )
            {   // mouse over var line
                _Bar->m_HighlightedLine = CTwBar_LayoutRowAtY(_Bar, _Y);
                if( _Bar->m_HighlightedLine>=(int)_Bar->m_HierTags.count )
                    _Bar->m_HighlightedLine = -1;
                else if(_Bar->m_HighlightedLine>=0)
                    _Bar->m_HighlightedLineLastValid = _Bar->m_HighlightedLine;
                if( _Bar->m_HighlightedLine<0 || _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var==NULL || CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
                    ANT_SET_CURSOR(Arrow);
                else
                {
                    if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) && ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_NoSlider )
                    {
                        if( ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly && !_Bar->m_IsHelpBar 
                            && !(((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Type==TW_TYPE_BUTTON && ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_Val.m_Button.m_Callback==NULL) )
                            ANT_SET_CURSOR(No); //(Arrow);
                        else
                        {
                            ANT_SET_CURSOR(Arrow);
                            CustomArea = true;
                        }

                        if( _Bar->m_DrawListBtn )
                        {
                            _Bar->m_HighlightListBtn = true;
                            CustomArea = false;
                        }
                        if( _Bar->m_DrawBoolBtn )
                        {
                            _Bar->m_HighlightBoolBtn = true;
                            CustomArea = false;
                        }
                    }
                    else if( _Bar->m_DrawRotoBtn && ( _X>=_Bar->m_PosX+_Bar->m_VarX2-IncrBtnWidth(_Bar->m_Font->m_CharHeight) || _X<_Bar->m_PosX+_Bar->m_VarX1 ) )  // [o] button
                    //else if( _Bar->m_DrawRotoBtn && _X<_Bar->m_PosX+_Bar->m_VarX1 ) // [o] button
                    {
                        _Bar->m_HighlightRotoBtn = true;
                        ANT_SET_CURSOR(Cross);
                    }
                    else if( _Bar->m_DrawIncrDecrBtn && _X>=_Bar->m_PosX+_Bar->m_VarX2-2*IncrBtnWidth(_Bar->m_Font->m_CharHeight) ) // [+] button
                    {
                        _Bar->m_HighlightIncrBtn = true;
                        ANT_SET_CURSOR(Arrow);
                    }
                    else if( _Bar->m_DrawIncrDecrBtn && _X>=_Bar->m_PosX+_Bar->m_VarX2-3*IncrBtnWidth(_Bar->m_Font->m_CharHeight) ) // [-] button
                    {
                        _Bar->m_HighlightDecrBtn = true;
                        ANT_SET_CURSOR(Arrow);
                    }
                    else if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) && ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly )
                    {
                        if( !_Bar->m_IsHelpBar )
                            ANT_SET_CURSOR(No);
                        else
                            ANT_SET_CURSOR(Arrow);
                    }
                    else
                        //ANT_SET_CURSOR(Cross);
                        ANT_SET_CURSOR(IBeam);
                }
            }
            else if( InBar && _Bar->m_Movable && !_Bar->m_IsPopupList && CTwBar_InTitleDragColumns(_Bar, _X) && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
            {   // mouse over title
                _Bar->m_HighlightTitle = true;
                ANT_SET_CURSOR(Move);
            }
            else if ( InBar && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_VarX1-5 && _X<_Bar->m_PosX+_Bar->m_VarX1+5 && _Y>_Bar->m_PosY+_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_VarY0 )
            {   // mouse over ValuesWidth handle
                _Bar->m_HighlightValWidth = true;
                ANT_SET_CURSOR(WE);
            }
            else if ( InBar && !_Bar->m_IsPopupList && !_Bar->m_IsHelpBar && _X>=_Bar->m_PosX+_Bar->m_VarX0 && _X<_Bar->m_PosX+_Bar->m_VarX1-5 && _Y>_Bar->m_PosY+_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_VarY0 )
            {   // mouse over left column header
                _Bar->m_HighlightLabelsHeader = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if ( InBar && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_VarX1+5 && _X<_Bar->m_PosX+_Bar->m_VarX2 && _Y>_Bar->m_PosY+_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_VarY0 )
            {   // mouse over right column header
                _Bar->m_HighlightValuesHeader = true;
                ANT_SET_CURSOR(Arrow);
            }
            //else if( InBar && _Bar->m_NbDisplayedLines<_Bar->m_NbHierLines && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _Y>=_Bar->m_ScrollY0 && _Y<_Bar->m_ScrollY1 )
            else if( InBar && _Bar->m_NbDisplayedLines<_Bar->m_NbHierLines && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_ScrollY0 && _Y<_Bar->m_ScrollY1 )
            {
                _Bar->m_HighlightScroll = true;
              #ifdef ANT_WINDOWS
                ANT_SET_CURSOR(NS);
              #else
                ANT_SET_CURSOR(Arrow);
              #endif
            }
            else if( InBar && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_PosY+_Bar->m_VarY0 && _Y<_Bar->m_ScrollY0 )
            {
                _Bar->m_HighlightUpScroll = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if( InBar && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_ScrollY1 && _Y<_Bar->m_PosY+_Bar->m_VarY1 )
            {
                _Bar->m_HighlightDnScroll = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if( InBar && _Bar->m_Resizable && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
                ANT_SET_CURSOR(TopLeft);
            else if( InBar && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _Y>=_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
                ANT_SET_CURSOR(BottomLeft);
            else if( InBar && _Bar->m_Resizable && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
                ANT_SET_CURSOR(TopRight);
            else if( InBar && _Bar->m_Resizable && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
                ANT_SET_CURSOR(BottomRight);
            else if( InBar && g_TwMgr->m_FontResizable && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+2*_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
            {
                _Bar->m_HighlightFont = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if( InBar && CTwBar_InSnapButton(_Bar, _X, _Y) )
            {
                _Bar->m_HighlightSnap = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if( InBar && _Bar->m_Iconifiable && !_Bar->m_IsPopupList && CTwBar_InMinimizeColumns(_Bar, _X) && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
            {
                _Bar->m_HighlightMinimize = true;
                ANT_SET_CURSOR(Arrow);
            }
            else if( _Bar->m_IsHelpBar && InBar && _X>=_Bar->m_PosX+_Bar->m_VarX0 && _X<_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _Y>_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
                ANT_SET_CURSOR(Arrow); //(Hand);   // web link
            else // if( InBar )
                ANT_SET_CURSOR(Arrow);
        }
        else
        {
            if( _Bar->m_MouseDragVar && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
            {
                // move rotoslider
                if( !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_NoSlider ){
                    CTwBar_RotoSliderOnMouseMove(_Bar, _X, _Y);
                }
                if( ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly ){
                    ANT_SET_CURSOR(No);
                }
                else if( ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_NoSlider ){
                    ANT_SET_CURSOR(Arrow);
                    CustomArea = true;
                }
                _Bar->m_VarHasBeenIncr = true;
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragTitle )
            {
                int y = _Bar->m_PosY;
                // The mouse moves the unsnapped position; the visible one is
                // derived from it below, so a snapped bar comes off the edge
                // once the pointer has travelled past the snap distance.
                int fx = _Bar->m_DragFreeX + _X-_Bar->m_MouseOriginX;
                int fy = _Bar->m_DragFreeY + _Y-_Bar->m_MouseOriginY;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                int vpx, vpy, vpw, vph;
                vpx = 0;
                vpy = 0;
                vpw = g_TwMgr->m_WndWidth;
                vph = g_TwMgr->m_WndHeight;
                if( _Bar->m_Contained )
                {
                    if( fx+_Bar->m_Width>vpx+vpw )
                        fx = vpx+vpw-_Bar->m_Width;
                    if( fx<vpx )
                        fx = vpx;
                    if( fy+_Bar->m_Height>vpy+vph )
                        fy = vpy+vph-_Bar->m_Height;
                    if( fy<vpy )
                        fy = vpy;
                } 
                else 
                {
                    if( fx+ContainedMargin>vpx+vpw )
                        fx = vpx+vpw-ContainedMargin;
                    if( fx+_Bar->m_Width<vpx+ContainedMargin )
                        fx = vpx+ContainedMargin-_Bar->m_Width;
                    if( fy+ContainedMargin>vpy+vph )
                        fy = vpy+vph-ContainedMargin;
                    if( fy+_Bar->m_Height<vpy+ContainedMargin )
                        fy = vpy+ContainedMargin-_Bar->m_Height;
                }
                _Bar->m_DragFreeX = fx;
                _Bar->m_DragFreeY = fy;
                // A distance of 0 leaves the free position unchanged.
                {
                    int snapDist = CTwBar_SnapDistance(_Bar);
                    const int freeRect[4] = { fx, fy, fx+_Bar->m_Width, fy+_Bar->m_Height };
                    _Bar->m_PosX = fx + CTwBar_SnapDelta(_Bar, freeRect, 0, true, true, snapDist);
                    _Bar->m_PosY = fy + CTwBar_SnapDelta(_Bar, freeRect, 1, true, true, snapDist);
                }
                _Bar->m_ScrollY0 += _Bar->m_PosY-y;
                _Bar->m_ScrollY1 += _Bar->m_PosY-y;
                CTwBar_MultilineOffsetScrollY(_Bar, _Bar->m_PosY-y);
                ANT_SET_CURSOR(Move);
                Handled = true;
            }
            else if( _Bar->m_MouseDragValWidth )
            {
                _Bar->m_ValuesWidth += _Bar->m_MouseOriginX-_X;
                _Bar->m_MouseOriginX = _X;
                CTwBar_NotUpToDate(_Bar);
                if( _Bar->m_IsHelpBar )
                    g_TwMgr->m_HelpBarNotUpToDate = true;
                ANT_SET_CURSOR(WE);
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_PlotDragVar!=NULL )
            {
                CTwBar_PlotDrag(_Bar, _X, _Y);
                ANT_SET_CURSOR(Move);
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_PickerDragVar!=NULL )
            {
                CTwBar_PickerDrag(_Bar, _X, _Y);
                ANT_SET_CURSOR(Arrow);
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MultilineScrollDragVar!=NULL )
            {
                // Widget-local scrollbar drag update: same delta formula as the bar's own
                // scrollbar drag just below, scoped to this atom's track/line-count.
                CTwVarAtom *MLAtom = _Bar->m_MultilineScrollDragVar;
                struct CTwMultilineVal *ML = &MLAtom->m_Val.m_Multiline;
                int BlockY0, BlockY1;
                if( CTwBar_MultilineBlockYForAtom(_Bar, MLAtom, &BlockY0, &BlockY1) && ML->m_NbTextLines>0 )
                {
                    int htrack = CTwBar_MultilineTrackHeight(_Bar, BlockY0, BlockY1);
                    int dl = ((_Y-_Bar->m_MouseOriginY)*ML->m_NbTextLines)/htrack;
                    ML->m_FirstTextLine = ML->m_FirstTextLine0+dl;
                    CTwBar_MultilineClampFirstTextLine(ML);
                    CTwBar_NotUpToDate(_Bar);
                }
              #ifdef ANT_WINDOWS
                ANT_SET_CURSOR(NS);
              #else
                ANT_SET_CURSOR(Arrow);
              #endif
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragScroll )
            {
                if( _Bar->m_ScrollYH>0 )
                {
                    int dl = ((_Y-_Bar->m_MouseOriginY)*_Bar->m_NbHierLines)/_Bar->m_ScrollYH;
                    if( _Bar->m_FirstLine0+dl<0 )
                        _Bar->m_FirstLine = 0;
                    else if( _Bar->m_FirstLine0+dl+_Bar->m_NbDisplayedLines>_Bar->m_NbHierLines )
                        _Bar->m_FirstLine = _Bar->m_NbHierLines-_Bar->m_NbDisplayedLines;
                    else
                        _Bar->m_FirstLine = _Bar->m_FirstLine0+dl;
                    CTwBar_NotUpToDate(_Bar);
                }
              #ifdef ANT_WINDOWS
                ANT_SET_CURSOR(NS);
              #else
                ANT_SET_CURSOR(Arrow);
              #endif
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragResizeUL )
            {
                CTwBar_ResizeBegin(_Bar);
                int w = _Bar->m_Width;
                int h = _Bar->m_Height;
                _Bar->m_PosX += _X-_Bar->m_MouseOriginX;
                _Bar->m_PosY += _Y-_Bar->m_MouseOriginY;
                _Bar->m_Width -= _X-_Bar->m_MouseOriginX;
                _Bar->m_Height -= _Y-_Bar->m_MouseOriginY;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                int vpx = 0, vpy = 0, vpw = g_TwMgr->m_WndWidth, vph = g_TwMgr->m_WndHeight;
                if( !_Bar->m_Contained )
                {
                    if( _Bar->m_PosX+ContainedMargin>vpx+vpw )
                        _Bar->m_PosX = vpx+vpw-ContainedMargin;
                    if( _Bar->m_PosX+_Bar->m_Width<vpx+ContainedMargin )
                        _Bar->m_PosX = vpx+ContainedMargin-_Bar->m_Width;
                    if( _Bar->m_PosY+ContainedMargin>vpy+vph )
                        _Bar->m_PosY = vpy+vph-ContainedMargin;
                    if( _Bar->m_PosY+_Bar->m_Height<vpy+ContainedMargin )
                        _Bar->m_PosY = vpy+ContainedMargin-_Bar->m_Height;
                }
                else 
                {
                    if( _Bar->m_PosX<vpx ) 
                    {
                        _Bar->m_PosX = vpx;
                        _Bar->m_Width = w;
                    }
                    if( _Bar->m_PosY<vpy ) 
                    {
                        _Bar->m_PosY = vpy;
                        _Bar->m_Height = h;
                    }
                }
                if (_Bar->m_ValuesWidthRatio > 0) 
                    _Bar->m_ValuesWidth = (int)(_Bar->m_ValuesWidthRatio * _Bar->m_Width + 0.5);
                CTwBar_ResizeEnd(_Bar, true, true);
                ANT_SET_CURSOR(TopLeft);
                CTwBar_NotUpToDate(_Bar);
                if( _Bar->m_IsHelpBar )
                {
                    g_TwMgr->m_HelpBarNotUpToDate = true;
                    g_TwMgr->m_HelpBarUpdateNow = true;
                }
                g_TwMgr->m_KeyPressedBuildText = true;
                g_TwMgr->m_InfoBuildText = true;
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragResizeUR )
            {
                CTwBar_ResizeBegin(_Bar);
                int h = _Bar->m_Height;
                _Bar->m_PosY += _Y-_Bar->m_MouseOriginY;
                _Bar->m_Width += _X-_Bar->m_MouseOriginX;
                _Bar->m_Height -= _Y-_Bar->m_MouseOriginY;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                int vpx = 0, vpy = 0, vpw = g_TwMgr->m_WndWidth, vph = g_TwMgr->m_WndHeight;
                if( !_Bar->m_Contained )
                {
                    if( _Bar->m_PosX+ContainedMargin>vpx+vpw )
                        _Bar->m_PosX = vpx+vpw-ContainedMargin;
                    if( _Bar->m_PosX+_Bar->m_Width<vpx+ContainedMargin )
                        _Bar->m_PosX = vpx+ContainedMargin-_Bar->m_Width;
                    if( _Bar->m_PosY+ContainedMargin>vpy+vph )
                        _Bar->m_PosY = vpy+vph-ContainedMargin;
                    if( _Bar->m_PosY+_Bar->m_Height<vpy+ContainedMargin )
                        _Bar->m_PosY = vpy+ContainedMargin-_Bar->m_Height;
                }
                else
                {
                    if( _Bar->m_PosX+_Bar->m_Width>vpx+vpw )
                        _Bar->m_Width = vpx+vpw-_Bar->m_PosX;
                    if( _Bar->m_PosY<vpy ) 
                    {
                        _Bar->m_PosY = vpy;
                        _Bar->m_Height = h;
                    }
                }
                if (_Bar->m_ValuesWidthRatio > 0) 
                    _Bar->m_ValuesWidth = (int)(_Bar->m_ValuesWidthRatio * _Bar->m_Width + 0.5);
                CTwBar_ResizeEnd(_Bar, false, true);
                ANT_SET_CURSOR(TopRight);
                CTwBar_NotUpToDate(_Bar);
                if( _Bar->m_IsHelpBar )
                {
                    g_TwMgr->m_HelpBarNotUpToDate = true;
                    g_TwMgr->m_HelpBarUpdateNow = true;
                }
                g_TwMgr->m_KeyPressedBuildText = true;
                g_TwMgr->m_InfoBuildText = true;
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragResizeLL )
            {
                CTwBar_ResizeBegin(_Bar);
                int w = _Bar->m_Width;
                _Bar->m_PosX += _X-_Bar->m_MouseOriginX;
                _Bar->m_Width -= _X-_Bar->m_MouseOriginX;
                _Bar->m_Height += _Y-_Bar->m_MouseOriginY;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                int vpx = 0, vpy = 0, vpw = g_TwMgr->m_WndWidth, vph = g_TwMgr->m_WndHeight;
                if( !_Bar->m_Contained )
                {
                    if( _Bar->m_PosX+ContainedMargin>vpx+vpw )
                        _Bar->m_PosX = vpx+vpw-ContainedMargin;
                    if( _Bar->m_PosX+_Bar->m_Width<vpx+ContainedMargin )
                        _Bar->m_PosX = vpx+ContainedMargin-_Bar->m_Width;
                    if( _Bar->m_PosY+ContainedMargin>vpy+vph )
                        _Bar->m_PosY = vpy+vph-ContainedMargin;
                    if( _Bar->m_PosY+_Bar->m_Height<vpy+ContainedMargin )
                        _Bar->m_PosY = vpy+ContainedMargin-_Bar->m_Height;
                }
                else
                {
                    if( _Bar->m_PosY+_Bar->m_Height>vpy+vph )
                        _Bar->m_Height = vpy+vph-_Bar->m_PosY;
                    if( _Bar->m_PosX<vpx ) 
                    {
                        _Bar->m_PosX = vpx;
                        _Bar->m_Width = w;
                    }
                }
                if (_Bar->m_ValuesWidthRatio > 0) 
                    _Bar->m_ValuesWidth = (int)(_Bar->m_ValuesWidthRatio * _Bar->m_Width + 0.5);
                CTwBar_ResizeEnd(_Bar, true, false);
                ANT_SET_CURSOR(BottomLeft);
                CTwBar_NotUpToDate(_Bar);
                if( _Bar->m_IsHelpBar )
                {
                    g_TwMgr->m_HelpBarNotUpToDate = true;
                    g_TwMgr->m_HelpBarUpdateNow = true;
                }
                g_TwMgr->m_KeyPressedBuildText = true;
                g_TwMgr->m_InfoBuildText = true;
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_MouseDragResizeLR )
            {
                CTwBar_ResizeBegin(_Bar);
                _Bar->m_Width += _X-_Bar->m_MouseOriginX;
                _Bar->m_Height += _Y-_Bar->m_MouseOriginY;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                int vpx = 0, vpy = 0, vpw = g_TwMgr->m_WndWidth, vph = g_TwMgr->m_WndHeight;
                if( !_Bar->m_Contained )
                {
                    if( _Bar->m_PosX+ContainedMargin>vpx+vpw )
                        _Bar->m_PosX = vpx+vpw-ContainedMargin;
                    if( _Bar->m_PosX+_Bar->m_Width<vpx+ContainedMargin )
                        _Bar->m_PosX = vpx+ContainedMargin-_Bar->m_Width;
                    if( _Bar->m_PosY+ContainedMargin>vpy+vph )
                        _Bar->m_PosY = vpy+vph-ContainedMargin;
                    if( _Bar->m_PosY+_Bar->m_Height<vpy+ContainedMargin )
                        _Bar->m_PosY = vpy+ContainedMargin-_Bar->m_Height;
                } 
                else
                {
                    if( _Bar->m_PosX+_Bar->m_Width>vpx+vpw )
                        _Bar->m_Width = vpx+vpw-_Bar->m_PosX;
                    if( _Bar->m_PosY+_Bar->m_Height>vpy+vph )
                        _Bar->m_Height = vpy+vph-_Bar->m_PosY;
                }
                if (_Bar->m_ValuesWidthRatio > 0) 
                    _Bar->m_ValuesWidth = (int)(_Bar->m_ValuesWidthRatio * _Bar->m_Width + 0.5);
                CTwBar_ResizeEnd(_Bar, false, false);
                ANT_SET_CURSOR(BottomRight);
                CTwBar_NotUpToDate(_Bar);
                if( _Bar->m_IsHelpBar )
                {
                    g_TwMgr->m_HelpBarNotUpToDate = true;
                    g_TwMgr->m_HelpBarUpdateNow = true;
                }
                g_TwMgr->m_KeyPressedBuildText = true;
                g_TwMgr->m_InfoBuildText = true;
                Handled = true;
                _Bar->m_DrawHandles = true;
            }
            else if( _Bar->m_EditInPlace.m_Active )
            {
                CTwBar_EditInPlaceMouseMove(_Bar, _X, _Y, true);
                ANT_SET_CURSOR(IBeam);
                Handled = true;
            }
            //else if( InBar )
            //  ANT_SET_CURSOR(Arrow);
        }
    }
    else // minimized
    {
        if( _Bar->m_Iconifiable && _X>=_Bar->m_MinPosX+2 && _X<_Bar->m_MinPosX+_Bar->m_Font->m_CharHeight && _Y>_Bar->m_MinPosY && _Y<_Bar->m_MinPosY+_Bar->m_Font->m_CharHeight-2 )
        {
            _Bar->m_HighlightMaximize = true;
            if( !_Bar->m_IsHelpBar )
                ANT_SET_CURSOR(Arrow);
            else
              #ifdef ANT_WINDOWS
                ANT_SET_CURSOR(Help);
              #else
                ANT_SET_CURSOR(Arrow);
              #endif
            Handled = true;
        }
        else
            _Bar->m_HighlightMaximize = false;
    }

    // Handled by a custom widget?
    CStructProxy *currentCustomActiveStructProxy = NULL;
    if( g_TwMgr!=NULL && (!Handled || CustomArea) && !_Bar->m_IsMinimized && _Bar->m_CustomRecords.count>0 )
    {
        bool CustomHandled = false;
        for( int s=0; s<2; ++s )    // 2 iterations: first for custom widget having focus, second for others if no focused widget.
            for( size_t ci=0; ci<_Bar->m_CustomRecords.count; ++ci )
            {
                CStructProxy *sProxy = _Bar->m_CustomRecords.items[ci].m_Key;
                const CCustomRecord *r = &_Bar->m_CustomRecords.items[ci].m_Value;
                if( (s==1 || sProxy->m_CustomCaptureFocus) && !CustomHandled && sProxy!=NULL && sProxy->m_CustomMouseMotionCallback!=NULL && r->m_XMin<r->m_XMax && r->m_Y0<r->m_Y1 && r->m_YMin<=r->m_YMax && r->m_YMin>=r->m_Y0 && r->m_YMax<=r->m_Y1 )
                {
                    if( sProxy->m_CustomCaptureFocus || (_X>=r->m_XMin && _X<r->m_XMax && _Y>=r->m_YMin && _Y<r->m_YMax) )
                    {
                        CustomHandled = sProxy->m_CustomMouseMotionCallback(_X-r->m_XMin, _Y-r->m_Y0, r->m_XMax-r->m_XMin, r->m_Y1-r->m_Y0, sProxy->m_StructExtData, sProxy->m_StructClientData, _Bar, r->m_Var);
                        currentCustomActiveStructProxy = sProxy;
                        s = 2; // force s-loop exit
                    }
                }
                else if( sProxy!=NULL )
                {
                    sProxy->m_CustomCaptureFocus = false;   // force free focus, just in case.
                    ANT_SET_CURSOR(Arrow);
                }
            }
        if( CustomHandled )
            Handled = true;
    }
    // If needed, send a 'MouseLeave' message to previously active custom struct
    if( g_TwMgr!=NULL && _Bar->m_CustomActiveStructProxy!=NULL && _Bar->m_CustomActiveStructProxy!=currentCustomActiveStructProxy )
    {
        bool found = false;
        for( CStructProxyNode *node=g_TwMgr->m_StructProxies; node!=NULL && !found; node=node->Next )
            found = (&node->Proxy==_Bar->m_CustomActiveStructProxy);
        if( found && _Bar->m_CustomActiveStructProxy->m_CustomMouseLeaveCallback!=NULL )
            _Bar->m_CustomActiveStructProxy->m_CustomMouseLeaveCallback(_Bar->m_CustomActiveStructProxy->m_StructExtData, _Bar->m_CustomActiveStructProxy->m_StructClientData, _Bar);
    }
    _Bar->m_CustomActiveStructProxy = currentCustomActiveStructProxy;

    return Handled;
}

//  ---------------------------------------------------------------------------

static void ANT_CALL PopupCallback(void *_ClientData)
{
    unsigned int fpuState = TwFPU_Save(); // force fpu precision

    if( g_TwMgr!=NULL && g_TwMgr->m_PopupBar!=NULL )
    {
        unsigned int Enum = *(unsigned int *)&_ClientData;
        CTwVarAtom *Var = g_TwMgr->m_PopupBar->m_VarEnumLinkedToPopupList;
        CTwBar *Bar = g_TwMgr->m_PopupBar->m_BarLinkedToPopupList;
        if( Bar!=NULL && Var!=NULL && !Var->m_ReadOnly && IsEnumType(Var->m_Type) )
        {
            CTwVarAtom_ValueFromDouble(Var, Enum);
            //Bar->UnHighlightLine();
            CTwBar_HaveFocus(Bar, true);
            CTwBar_NotUpToDate(Bar);
        }
        if( g_TwMgr->m_PopupBar!=NULL ) // check again because it might have been destroyed by an enum callback
            TwDeleteBar(g_TwMgr->m_PopupBar);
        g_TwMgr->m_PopupBar = NULL;
    }
    TwFPU_Restore(fpuState);
}

//  ---------------------------------------------------------------------------

bool CTwBar_MouseButton(CTwBar *_Bar, ETwMouseButtonID _Button, bool _Pressed, int _X, int _Y)
{
    assert(g_TwMgr->m_Graph && g_TwMgr->m_WndHeight>0 && g_TwMgr->m_WndWidth>0);
    bool Handled = false;
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);
    bool EditInPlaceActive = false;
    bool CustomArea = false;

    if( !_Bar->m_IsMinimized )
    {
        // Multiline-text atom whose own scrollbar is under the cursor, if any (see the
        // branch using it further below, next to the bar's own scrollbar handling).
        CTwVarAtom *ClickedMLAtom = CTwBar_MultilineScrollbarAtomAt(_Bar, _X, _Y);

        int TabHit = _Bar->m_MouseDrag ? TW_TABRAIL_NONE : CTwBar_TabRailAt(_Bar, _X, _Y);
        if( TabHit!=TW_TABRAIL_NONE && _Button==TW_MOUSE_LEFT )
        {
            if( _Pressed )
            {
                if( _Bar->m_EditInPlace.m_Active )
                    CTwBar_EditInPlaceEnd(_Bar, true);
                CTwBar_TabRailPress(_Bar, TabHit);
            }
            return true;
        }
        if( CTwBar_PlotMouseButton(_Bar, _Button, _Pressed, _X, _Y) )
        {
            if( _Pressed && _Bar->m_EditInPlace.m_Active )
                CTwBar_EditInPlaceEnd(_Bar, true);
            return true;
        }
        if( CTwBar_PickerMouseButton(_Bar, _Button, _Pressed, _X, _Y) )
            return true;    // it starts or ends an edit of its hex code itself

        Handled = (_X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Height);
        if( _Button==TW_MOUSE_LEFT && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var )
        {
            bool OnFocus = (_Bar->m_HighlightedLine==CTwBar_LayoutRowAtY(_Bar, _Y) && Handled);
            if( CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
            {
                if( _Pressed && !g_TwMgr->m_IsRepeatingMousePressed && OnFocus )
                {
                    CTwVarGroup *Grp = ((CTwVarGroup *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                    Grp->m_Open = !Grp->m_Open;
                    CTwBar_NotUpToDate(_Bar);
                    ANT_SET_CURSOR(Arrow);
                }
            }
            else if( _Pressed && _Bar->m_HighlightIncrBtn )
            {
                CTwVarAtom_Increment((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var, 1);
                if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                    return true;
                CTwBar_NotUpToDate(_Bar);
            }
            else if( _Pressed && _Bar->m_HighlightDecrBtn )
            {
                CTwVarAtom_Increment((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var, -1);
                if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                    return true;
                CTwBar_NotUpToDate(_Bar);
            }
            else if( _Pressed && !_Bar->m_MouseDrag )
            {
                _Bar->m_MouseDrag = true;
                _Bar->m_MouseDragVar = true;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                _Bar->m_VarHasBeenIncr = false;
                CTwVarAtom * Var = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                if( !Var->m_NoSlider && !Var->m_ReadOnly && _Bar->m_HighlightRotoBtn )
                {
                    // begin rotoslider
                    if( _X>_Bar->m_PosX+_Bar->m_VarX1 && OnFocus )
                        CTwBar_RotoSliderOnLButtonDown(_Bar, _Bar->m_PosX+_Bar->m_VarX2-(1*IncrBtnWidth(_Bar->m_Font->m_CharHeight))/2, _Y);
                    else
                        CTwBar_RotoSliderOnLButtonDown(_Bar, _X, _Y);
                    _Bar->m_MouseDrag = true;
                    _Bar->m_MouseDragVar = true;
                }
                else if( (Var->m_Type==TW_TYPE_BOOL8 || Var->m_Type==TW_TYPE_BOOL16 || Var->m_Type==TW_TYPE_BOOL32 || Var->m_Type==TW_TYPE_BOOLCPP) && !Var->m_ReadOnly && OnFocus )
                {
                    CTwVarAtom_Increment(Var, 1);
                    //_Bar->m_HighlightClickBtn = true;
                    _Bar->m_VarHasBeenIncr = true;
                    _Bar->m_MouseDragVar = false;
                    _Bar->m_MouseDrag = false;
                    CTwBar_NotUpToDate(_Bar);
                }
                else if( Var->m_Type==TW_TYPE_BUTTON && !Var->m_ReadOnly )
                {
                    _Bar->m_HighlightClickBtn = true;
                    _Bar->m_MouseDragVar = false;
                    _Bar->m_MouseDrag = false;
                }
                //else if( (Var->m_Type==TW_TYPE_ENUM8 || Var->m_Type==TW_TYPE_ENUM16 || Var->m_Type==TW_TYPE_ENUM32) && !Var->m_ReadOnly )
                else if( IsEnumType(Var->m_Type) && !Var->m_ReadOnly && !g_TwMgr->m_IsRepeatingMousePressed && OnFocus )
                {
                    _Bar->m_MouseDragVar = false;
                    _Bar->m_MouseDrag = false;
                    if( g_TwMgr->m_PopupBar!=NULL )
                    {
                        TwDeleteBar(g_TwMgr->m_PopupBar);
                        g_TwMgr->m_PopupBar = NULL;
                    }
                    // popup list
                    CEnum *e = &g_TwMgr->m_Enums.items[Var->m_Type-TW_TYPE_ENUM_BASE];

                    // Width of the widest option's label, in the popup's own font, capped to the
                    // width of 32 of that font's widest glyph - a real upper bound on what 32
                    // characters can render as (an average would underestimate whenever the
                    // label leans toward wider-than-average letters, clipping text that's well
                    // under the 32-character limit). A label still wider than the cap isn't
                    // truncated here: CTwBar_ListLabels() already ellipsis-clips every label
                    // against the column width this produces below, same as any other atom.
                    int MaxCharWidth = 0;
                    for( int c=32; c<256; ++c )
                        if( _Bar->m_Font->m_CharWidth[c]>MaxCharWidth )
                            MaxCharWidth = _Bar->m_Font->m_CharWidth[c];
                    int popup_content_width_px = 0;
                    for( size_t k=0; k<e->m_Entries.count; ++k )
                    {
                        sds Label = e->m_Entries.items[k].Label;
                        int LabelWidth = CTwBar_MultilineRowPixelX(_Bar->m_Font, Label, 0, (int)sdslen(Label));
                        if( LabelWidth>popup_content_width_px )
                            popup_content_width_px = LabelWidth;
                    }
                    if( popup_content_width_px>32*MaxCharWidth )
                        popup_content_width_px = 32*MaxCharWidth;

                    g_TwMgr->m_PopupBar = TwNewBar("~ Enum Popup ~");
                    g_TwMgr->m_PopupBar->m_IsPopupList = true;
                    // Not resizable: a popup list is sized to fit its own content right below,
                    // so it must not be forced back up to CTwBar_Update()'s generic minimum bar
                    // width/height (8/5 * CharHeight), which exists for user-resizable bars and
                    // would otherwise override a deliberately narrow fit.
                    g_TwMgr->m_PopupBar->m_Resizable = false;
                    g_TwMgr->m_PopupBar->m_Color = _Bar->m_Color;
                    g_TwMgr->m_PopupBar->m_DarkText = _Bar->m_DarkText;
                    g_TwMgr->m_PopupBar->m_PosX = CTwBar_RowWidgetX0(_Bar, &Var->m_Base, _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Level) - 2;
                    g_TwMgr->m_PopupBar->m_PosY = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine+1);
                    // CTwBar_Update() gives a popup list m_VarX0=2 and clips labels to
                    // m_VarX2-m_VarX0 = m_Width-CharHeight-Sep-4, but CTwBar_Draw() always draws
                    // the label text itself starting at PosX+group_indent_px+6 (group_indent_px = max
                    // (CharHeight-6,4)), not PosX+m_VarX0 - so the actual on-screen room to the
                    // right border is m_Width-CharHeight-Sep-2-(group_indent_px+6), 4+group_indent_px less
                    // than the clipping column width above. Pad by that much extra so the widest
                    // label's full pixel width still lands inside the border once drawn.
                    int group_indent_px = _Bar->m_Style.geometry.group_indent_step_px;
                    g_TwMgr->m_PopupBar->m_Width = popup_content_width_px + _Bar->m_Font->m_CharHeight + g_TwMgr->m_PopupBar->m_Sep + group_indent_px + 8;
                    g_TwMgr->m_PopupBar->m_LineSep = g_TwMgr->m_PopupBar->m_Sep;
                    int popHeight0 = (int)e->m_Entries.count*(_Bar->m_Font->m_CharHeight+_Bar->m_Sep) + _Bar->m_Font->m_CharHeight/2+2;
                    int popHeight = popHeight0;
                    if( g_TwMgr->m_PopupBar->m_PosY+popHeight+2 > g_TwMgr->m_WndHeight )
                        popHeight = g_TwMgr->m_WndHeight-g_TwMgr->m_PopupBar->m_PosY-2;
                    if( popHeight<popHeight0/2 && popHeight<g_TwMgr->m_WndHeight/2 )
                        popHeight = min(popHeight0, g_TwMgr->m_WndHeight/2);
                    if( popHeight<3*(_Bar->m_Font->m_CharHeight+_Bar->m_Sep) )
                        popHeight = 3*(_Bar->m_Font->m_CharHeight+_Bar->m_Sep);
                    g_TwMgr->m_PopupBar->m_Height = popHeight;
                    g_TwMgr->m_PopupBar->m_VarEnumLinkedToPopupList = Var;
                    g_TwMgr->m_PopupBar->m_BarLinkedToPopupList = _Bar;
                    unsigned int CurrentEnumValue = (unsigned int)((int)CTwVarAtom_ValueToDouble(Var));
                    for( size_t k=0; k<e->m_Entries.count; ++k )
                    {
                        char ID[64];
                        sprintf(ID, "%u", e->m_Entries.items[k].Value);
                        //ultoa(e->m_Entries.items[k].Value, ID, 10);
                        TwAddButton(g_TwMgr->m_PopupBar, ID, PopupCallback, *(void**)&(e->m_Entries.items[k].Value), NULL);
                        CTwVar *Btn = (CTwVar *)CTwBar_Find(g_TwMgr->m_PopupBar, ID, NULL, NULL);
                        if( Btn!=NULL )
                        {
                            Btn->m_Label = sdscpy(Btn->m_Label, e->m_Entries.items[k].Label);
                            if( e->m_Entries.items[k].Value==CurrentEnumValue )
                            {
                                Btn->m_ColorPtr = &_Bar->m_ColValTextNE;
                                Btn->m_BgColorPtr = &_Bar->m_ColGrpBg;
                            }
                        }
                    }
                    g_TwMgr->m_HelpBarNotUpToDate = false;
                }
                else if( (Var->m_ReadOnly && (Var->m_Type==TW_TYPE_CDSTRING || IsCSStringType(Var->m_Type)) && CTwBar_EditInPlaceAcceptVar(_Bar, Var))
                         || (!Var->m_ReadOnly && CTwBar_EditInPlaceAcceptVar(_Bar, Var)) )
                    {
                        int dw = 0;
                        //if( _Bar->m_DrawIncrDecrBtn )
                        //  dw = 2*IncrBtnWidth(_Bar->m_Font->m_CharHeight);
                        if( !_Bar->m_EditInPlace.m_Active || _Bar->m_EditInPlace.m_Var!=Var )
                        {
                            // A multiline-text atom edits through the same flat-offset
                            // caret/selection model - just pin its Y to the block's first row,
                            // since any row of the block may be the clicked one, and
                            // CTwBar_EditInPlaceDraw/MouseMove lay the rows out from there. The
                            // identity check catches a block whose first row is scrolled out of
                            // the bar's own window.
                            int EditLine = _Bar->m_HighlightedLine;
                            if( IsMultilineValueVar(&Var->m_Base) )
                            {
                                int First = EditLine-_Bar->m_HierTags.items[EditLine].m_SubLine;
                                if( First>=0 && _Bar->m_HierTags.items[First].m_Var==(CTwVar *)Var )
                                    EditLine = First;
                            }
                            // CTwBar_RowWidgetX0 returns an absolute screen X, but
                            // CTwBar_EditInPlaceStart's _X is bar-relative like m_VarX1, so m_PosX
                            // has to come back out.
                            int EditX0 = CTwBar_RowWidgetX0(_Bar, &Var->m_Base, _Bar->m_HierTags.items[EditLine].m_Level) - _Bar->m_PosX;
                            CTwBar_EditInPlaceStart(_Bar, Var, EditX0, _Bar->m_VarY0+EditLine*(_Bar->m_Font->m_CharHeight+_Bar->m_LineSep), _Bar->m_VarX2-EditX0-dw-1);
                            if( CTwBar_EditInPlaceIsReadOnly(_Bar) )
                                CTwBar_EditInPlaceMouseMove(_Bar, _X, _Y, false);
                            _Bar->m_MouseDrag = false;
                            _Bar->m_MouseDragVar = false;
                        }
                        else
                        {
                            CTwBar_EditInPlaceMouseMove(_Bar, _X, _Y, false);
                            _Bar->m_MouseDrag = true;
                            _Bar->m_MouseDragVar = false;
                        }
                        EditInPlaceActive = _Bar->m_EditInPlace.m_Active;
                        if( Var->m_ReadOnly )
                            ANT_SET_CURSOR(No);
                        else
                            ANT_SET_CURSOR(IBeam);
                    }
                else if( Var->m_ReadOnly )
                    ANT_SET_CURSOR(No);
                else
                {
                    ANT_SET_CURSOR(Arrow);
                    CustomArea = true;
                }
            }
            else if ( !_Pressed && _Bar->m_MouseDragVar )
            {
                _Bar->m_MouseDrag = false;
                _Bar->m_MouseDragVar = false;
                if( !Handled )
                    _Bar->m_DrawHandles = false;
                Handled = true;
                // end rotoslider
                CTwBar_RotoSliderOnLButtonUp(_Bar, _X, _Y);

                /* Incr/decr on right or left click
                if( !_Bar->m_VarHasBeenIncr && !((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly )
                {
                    if( _Button==TW_MOUSE_LEFT )
                        CTwVarAtom_Increment((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var, -1);
                    else if( _Button==TW_MOUSE_RIGHT )
                        CTwVarAtom_Increment((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var, 1);
                    CTwBar_NotUpToDate(_Bar);
                }
                */

                if( ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var)->m_ReadOnly )
                    ANT_SET_CURSOR(No);
                else
                {
                    ANT_SET_CURSOR(Arrow);
                    CustomArea = true;
                }
            }
            else if( !_Pressed && _Bar->m_HighlightClickBtn ) // a button variable is activated
            {
                _Bar->m_HighlightClickBtn = false;
                _Bar->m_MouseDragVar = false;
                _Bar->m_MouseDrag = false;
                Handled = true;
                CTwBar_NotUpToDate(_Bar);
                if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
                {
                    CTwVarAtom * Var = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                    if( !Var->m_ReadOnly && Var->m_Type==TW_TYPE_BUTTON && Var->m_Val.m_Button.m_Callback!=NULL )
                    {
                        Var->m_Val.m_Button.m_Callback(Var->m_ClientData);
                        if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                            return true;
                    }
                }
            }
            else if( !_Pressed )
            {
                _Bar->m_MouseDragVar = false;
                _Bar->m_MouseDrag = false;
                CustomArea = true;
            }
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_Movable && !_Bar->m_IsPopupList 
                 && ( (_Button==TW_MOUSE_LEFT && CTwBar_InTitleDragColumns(_Bar, _X) && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight)
                      || (_Button==TW_MOUSE_MIDDLE && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Height) ) )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragTitle = true;
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_DragFreeX = _Bar->m_PosX;
            _Bar->m_DragFreeY = _Bar->m_PosY;
            _Bar->m_HighlightTitle = true;
            ANT_SET_CURSOR(Move);
        }
        else if( !_Pressed && _Bar->m_MouseDragTitle )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragTitle = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_VarX1-3 && _X<_Bar->m_PosX+_Bar->m_VarX1+3 && _Y>_Bar->m_PosY+_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_VarY0 )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragValWidth = true;
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            ANT_SET_CURSOR(WE);
        }
        else if( !_Pressed && _Bar->m_MouseDragValWidth )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragValWidth = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( !_Pressed && _Bar->m_MultilineScrollDragVar!=NULL )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MultilineScrollDragVar = NULL;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Button==TW_MOUSE_LEFT && ClickedMLAtom!=NULL )
        {
            // Widget-local scrollbar, analogous to the bar's own scrollbar click-handling
            // just below: on the thumb starts a drag, above/below it single-steps.
            struct CTwMultilineVal *ML = &ClickedMLAtom->m_Val.m_Multiline;
            if( _Y>=ML->m_ScrollY0 && _Y<ML->m_ScrollY1 )
            {
                _Bar->m_MouseDrag = true;
                _Bar->m_MultilineScrollDragVar = ClickedMLAtom;
                _Bar->m_MouseOriginX = _X;
                _Bar->m_MouseOriginY = _Y;
                ML->m_FirstTextLine0 = ML->m_FirstTextLine;
              #ifdef ANT_WINDOWS
                ANT_SET_CURSOR(NS);
              #else
                ANT_SET_CURSOR(Arrow);
              #endif
            }
            else if( _Y<ML->m_ScrollY0 )
                CTwBar_MultilineScrollStep(_Bar, ClickedMLAtom, -1);
            else // _Y>=ML->m_ScrollY1
                CTwBar_MultilineScrollStep(_Bar, ClickedMLAtom, +1);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_NbDisplayedLines<_Bar->m_NbHierLines && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_ScrollY0 && _Y<_Bar->m_ScrollY1 )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragScroll = true;
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_FirstLine0 = _Bar->m_FirstLine;
          #ifdef ANT_WINDOWS
            ANT_SET_CURSOR(NS);
          #else
            ANT_SET_CURSOR(Arrow);
          #endif
        }
        else if( !_Pressed && _Bar->m_MouseDragScroll )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragScroll = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_PosY+_Bar->m_VarY0 && _Y<_Bar->m_ScrollY0 )
        {
            if( _Bar->m_FirstLine>0 )
            {
                --_Bar->m_FirstLine;
                CTwBar_NotUpToDate(_Bar);
            }
        }
        else if( _Pressed && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_VarX2+2 && _X<_Bar->m_PosX+_Bar->m_Width-2 && _Y>=_Bar->m_ScrollY1 && _Y<_Bar->m_PosY+_Bar->m_VarY1 )
        {
            if( _Bar->m_FirstLine<_Bar->m_NbHierLines-_Bar->m_NbDisplayedLines )
            {
                ++_Bar->m_FirstLine;
                CTwBar_NotUpToDate(_Bar);
            }
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_Resizable && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragResizeUL = true;
            CTwBar_ResizeStart(_Bar);
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_ValuesWidthRatio = (_Bar->m_Width>0) ? (double)_Bar->m_ValuesWidth/_Bar->m_Width : 0;
            ANT_SET_CURSOR(TopLeft);
        }
        else if( !_Pressed && _Bar->m_MouseDragResizeUL )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragResizeUL = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_Resizable && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragResizeUR = true;
            CTwBar_ResizeStart(_Bar);
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_ValuesWidthRatio = (_Bar->m_Width>0) ? (double)_Bar->m_ValuesWidth/_Bar->m_Width : 0;
            ANT_SET_CURSOR(TopRight);
        }
        else if( !_Pressed && _Bar->m_MouseDragResizeUR )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragResizeUR = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_Resizable && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX && _X<_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _Y>=_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragResizeLL = true;
            CTwBar_ResizeStart(_Bar);
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_ValuesWidthRatio = (_Bar->m_Width>0) ? (double)_Bar->m_ValuesWidth/_Bar->m_Width : 0;
            ANT_SET_CURSOR(BottomLeft);
        }
        else if( !_Pressed && _Bar->m_MouseDragResizeLL )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragResizeLL = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_MouseDrag && _Bar->m_Resizable && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _X>=_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+_Bar->m_Width && _Y>=_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
        {
            _Bar->m_MouseDrag = true;
            _Bar->m_MouseDragResizeLR = true;
            CTwBar_ResizeStart(_Bar);
            _Bar->m_MouseOriginX = _X;
            _Bar->m_MouseOriginY = _Y;
            _Bar->m_ValuesWidthRatio = (_Bar->m_Width>0) ? (double)_Bar->m_ValuesWidth/_Bar->m_Width : 0;
            ANT_SET_CURSOR(BottomRight);
        }
        else if( !_Pressed && _Bar->m_MouseDragResizeLR )
        {
            _Bar->m_MouseDrag = false;
            _Bar->m_MouseDragResizeLR = false;
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _Bar->m_HighlightLabelsHeader )
        {
            int w = CTwBar_ComputeLabelsWidth(_Bar, _Bar->m_Font);
            if( w<_Bar->m_Font->m_CharHeight )
                w = _Bar->m_Font->m_CharHeight;
            _Bar->m_ValuesWidth = _Bar->m_VarX2 - _Bar->m_VarX0 - w;
            if( _Bar->m_ValuesWidth<_Bar->m_Font->m_CharHeight )
                _Bar->m_ValuesWidth = _Bar->m_Font->m_CharHeight;
            if( _Bar->m_ValuesWidth>_Bar->m_VarX2 - _Bar->m_VarX0 )
                _Bar->m_ValuesWidth = max(_Bar->m_VarX2 - _Bar->m_VarX0 - _Bar->m_Font->m_CharHeight, 0);
            CTwBar_NotUpToDate(_Bar);
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && _Bar->m_HighlightValuesHeader )
        {
            int w = CTwBar_ComputeValuesWidth(_Bar, _Bar->m_Font);
            if( w<2*_Bar->m_Font->m_CharHeight )
                w = 2*_Bar->m_Font->m_CharHeight; // enough to draw a button
            _Bar->m_ValuesWidth = w;
            if( _Bar->m_ValuesWidth>_Bar->m_VarX2 - _Bar->m_VarX0 )
                _Bar->m_ValuesWidth = max(_Bar->m_VarX2 - _Bar->m_VarX0 - _Bar->m_Font->m_CharHeight, 0);
            CTwBar_NotUpToDate(_Bar);
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && _Button==TW_MOUSE_LEFT && CTwBar_InSnapButton(_Bar, _X, _Y) )
        {
            _Bar->m_Snap = !_Bar->m_Snap;
            CTwBar_NotUpToDate(_Bar);
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && g_TwMgr->m_FontResizable && !_Bar->m_IsPopupList && _X>=_Bar->m_PosX+_Bar->m_Font->m_CharHeight && _X<_Bar->m_PosX+2*_Bar->m_Font->m_CharHeight && _Y>_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
        {
            // change font
            if( _Button==TW_MOUSE_LEFT )
            {
                if( _Bar->m_Font==g_DefaultSmallFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultNormalFont, true);
                else if( _Bar->m_Font==g_DefaultNormalFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultLargeFont, true);
                else if( _Bar->m_Font==g_DefaultLargeFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultSmallFont, true);
                else
                    CTwMgr_SetFont(g_TwMgr, g_DefaultNormalFont, true);
            }
            else if( _Button==TW_MOUSE_RIGHT )
            {
                if( _Bar->m_Font==g_DefaultSmallFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultLargeFont, true);
                else if( _Bar->m_Font==g_DefaultNormalFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultSmallFont, true);
                else if( _Bar->m_Font==g_DefaultLargeFont )
                    CTwMgr_SetFont(g_TwMgr, g_DefaultNormalFont, true);
                else
                    CTwMgr_SetFont(g_TwMgr, g_DefaultNormalFont, true);
            }

            ANT_SET_CURSOR(Arrow);
        }
        else if( _Pressed && _Bar->m_Iconifiable && !_Bar->m_IsPopupList && _Button==TW_MOUSE_LEFT && CTwBar_InMinimizeColumns(_Bar, _X) && _Y>_Bar->m_PosY && _Y<_Bar->m_PosY+_Bar->m_Font->m_CharHeight )
        {
            // minimize
            CTwMgr_Minimize(g_TwMgr, _Bar);
            ANT_SET_CURSOR(Arrow);
        }
        else if( _Bar->m_IsHelpBar && _Pressed && !g_TwMgr->m_IsRepeatingMousePressed && _X>=_Bar->m_PosX+_Bar->m_VarX0 && _X<_Bar->m_PosX+_Bar->m_Width-_Bar->m_Font->m_CharHeight && _Y>_Bar->m_PosY+_Bar->m_Height-_Bar->m_Font->m_CharHeight && _Y<_Bar->m_PosY+_Bar->m_Height )
        {
            // Used to open the AntTweakBar web page in the system's default
            // browser; removed as part of the C99 rewrite (no portable
            // ShellExecute/system()-based browser launch was ported). Kept
            // as a no-op branch (rather than falling through to the
            // CustomArea handling below) to preserve this click region's
            // existing behavior.
        }
        else
        {
            CustomArea = true;
        }
    }
    else // minimized
    {
        if( _Pressed && _Bar->m_HighlightMaximize )
        {
            _Bar->m_HighlightMaximize = false;
            CTwMgr_Maximize(g_TwMgr, _Bar);
            ANT_SET_CURSOR(Arrow);
            Handled = true;
        }
    }

    if( g_TwMgr!=NULL ) // Mgr might have been destroyed by the client inside a callback call
        if( _Pressed && !EditInPlaceActive && _Bar->m_EditInPlace.m_Active )
            CTwBar_EditInPlaceEnd(_Bar, true);
        
    // Handled by a custom widget?
    if( g_TwMgr!=NULL && (!Handled || CustomArea) && !_Bar->m_IsMinimized && _Bar->m_CustomRecords.count>0 )
    {
        bool CustomHandled = false;
        for( int s=0; s<2; ++s )    // 2 iterations: first for custom widget having focus, second for others if no focused widget.
            for( size_t ci=0; ci<_Bar->m_CustomRecords.count; ++ci )
            {
                CStructProxy *sProxy = _Bar->m_CustomRecords.items[ci].m_Key;
                const CCustomRecord *r = &_Bar->m_CustomRecords.items[ci].m_Value;
                if( (s==1 || sProxy->m_CustomCaptureFocus) && !CustomHandled && sProxy!=NULL && sProxy->m_CustomMouseButtonCallback!=NULL && r->m_XMin<r->m_XMax && r->m_Y0<r->m_Y1 && r->m_YMin<=r->m_YMax && r->m_YMin>=r->m_Y0 && r->m_YMax<=r->m_Y1 )
                {
                    if( sProxy->m_CustomCaptureFocus || (_X>=r->m_XMin && _X<r->m_XMax && _Y>=r->m_YMin && _Y<r->m_YMax) )
                    {
                        sProxy->m_CustomCaptureFocus = _Pressed;
                        CustomHandled = sProxy->m_CustomMouseButtonCallback(_Button, _Pressed, _X-r->m_XMin, _Y-r->m_Y0, r->m_XMax-r->m_XMin, r->m_Y1-r->m_Y0, sProxy->m_StructExtData, sProxy->m_StructClientData, _Bar, r->m_Var);
                        s = 2; // force s-loop exit
                    }
                }
                else if( sProxy!=NULL )
                {
                    sProxy->m_CustomCaptureFocus = false;   // force free focus, just in case.
                    ANT_SET_CURSOR(Arrow);
                }
            }
        if( CustomHandled )
            Handled = true;
    }

    return Handled;
}


//  ---------------------------------------------------------------------------

// Any wheel event over the bar is reported as handled, even one that scrolls
// nothing (top or bottom reached, or a fractional trackpad step that did not
// change the integer wheel position): the application uses the return value
// to decide whether the wheel is its own, and must not zoom its scene while
// the pointer is over a bar.
bool CTwBar_MouseWheel(CTwBar *_Bar, int _Pos, int _PrevPos, int _MouseX, int _MouseY)
{
    assert(g_TwMgr->m_Graph && g_TwMgr->m_WndHeight>0 && g_TwMgr->m_WndWidth>0);
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);
    
    bool Handled = false;
    if( !_Bar->m_IsMinimized && _MouseX>=_Bar->m_PosX && _MouseX<_Bar->m_PosX+_Bar->m_Width && _MouseY>=_Bar->m_PosY && _MouseY<_Bar->m_PosY+_Bar->m_Height )
    {
        Handled = true;
        if( _Pos!=_PrevPos && CTwBar_InTabRail(_Bar, _MouseX, _MouseY) && CTwBar_ScrollTabRail(_Bar, (_Pos>_PrevPos) ? -1 : +1) )
            return true;
        // If the cursor is over a multiline-text atom's own block and its text overflows,
        // scroll that widget instead of the bar; otherwise fall through to the bar's own
        // wheel handling below. Gated from m_VarX0 rather than m_VarX1 so it also covers a
        // help-text block, which renders through the label column, further left than a
        // CDSTRING's value column - harmless for the value-column case, since
        // CTwBar_MultilineScrollableAtomAtY still scopes to each atom's own Y-span.
        if( CTwBar_PlotWheel(_Bar, _Pos, _PrevPos, _MouseX, _MouseY) )
            return true;
        if( _MouseX>=_Bar->m_PosX+_Bar->m_VarX0 && _MouseX<_Bar->m_PosX+_Bar->m_VarX2 )
        {
            CTwVarAtom *MLAtom = CTwBar_MultilineScrollableAtomAtY(_Bar, _MouseY);
            if( MLAtom!=NULL )
            {
                if( _Pos>_PrevPos )
                    CTwBar_MultilineScrollStep(_Bar, MLAtom, -1);
                else if( _Pos<_PrevPos )
                    CTwBar_MultilineScrollStep(_Bar, MLAtom, +1);
                if( _Pos!=_PrevPos && _Bar->m_EditInPlace.m_Active )
                    CTwBar_EditInPlaceEnd(_Bar, true);
                return true;
            }
        }

        if( _Pos>_PrevPos && _Bar->m_FirstLine>0 )
        {
            --_Bar->m_FirstLine;
            CTwBar_NotUpToDate(_Bar);
        }
        else if( _Pos<_PrevPos && _Bar->m_FirstLine<_Bar->m_NbHierLines-_Bar->m_NbDisplayedLines )
        {
            ++_Bar->m_FirstLine;
            CTwBar_NotUpToDate(_Bar);
        }

        if( _Pos!=_PrevPos && _Bar->m_EditInPlace.m_Active )
            CTwBar_EditInPlaceEnd(_Bar, true);
    }

    return Handled;
}

//  ---------------------------------------------------------------------------

CTwVarAtom *CTwVarGroup_FindShortcut(CTwVarGroup *_Grp, int _Key, int _Modifiers, bool *_DoIncr)
{
    CTwVarAtom *Atom;
    int Mask = 0xffffffff;
    if( _Key>' ' && _Key<256 ) // don't test SHIFT if _Key is a common key
        Mask &= ~TW_KMOD_SHIFT;

    // don't test KMOD_NUM and KMOD_CAPS modifiers coming from SDL
    Mask &= ~(0x1000);  // 0x1000 is the KMOD_NUM value defined in SDL_keysym.h
    Mask &= ~(0x2000);  // 0x2000 is the KMOD_CAPS value defined in SDL_keysym.h

    // complete partial modifiers comming from SDL
    if( _Modifiers & TW_KMOD_SHIFT )
        _Modifiers |= TW_KMOD_SHIFT;
    if( _Modifiers & TW_KMOD_CTRL )
        _Modifiers |= TW_KMOD_CTRL;
    if( _Modifiers & TW_KMOD_ALT )
        _Modifiers |= TW_KMOD_ALT;
    if( _Modifiers & TW_KMOD_META )
        _Modifiers |= TW_KMOD_META;

    for(size_t i=0; i<_Grp->m_Vars.count; ++i)
        if( _Grp->m_Vars.items[i]!=NULL )
        {
            if( CTwVar_IsGroup(_Grp->m_Vars.items[i]) )
            {
                Atom = CTwVarGroup_FindShortcut((CTwVarGroup *)_Grp->m_Vars.items[i], _Key, _Modifiers, _DoIncr);
                if( Atom!=NULL )
                    return Atom;
            }
            else
            {
                Atom = (CTwVarAtom *)_Grp->m_Vars.items[i];
                if( Atom->m_KeyIncr[0]==_Key && (Atom->m_KeyIncr[1]&Mask)==(_Modifiers&Mask) )
                {
                    if( _DoIncr!=NULL )
                        *_DoIncr = true;
                    return Atom;
                }
                else if( Atom->m_KeyDecr[0]==_Key && (Atom->m_KeyDecr[1]&Mask)==(_Modifiers&Mask) )
                {
                    if( _DoIncr!=NULL )
                        *_DoIncr = false;
                    return Atom;
                }
            }
        }
    return NULL;
}

bool CTwBar_KeyPressed(CTwBar *_Bar, int _Key, int _Modifiers)
{
    assert(g_TwMgr->m_Graph && g_TwMgr->m_WndHeight>0 && g_TwMgr->m_WndWidth>0);
    bool Handled = false;
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);

    if( _Key>0 && _Key<TW_KEY_LAST )
    {
        if( _Bar->m_EditInPlace.m_Active )
        {
            Handled = CTwBar_EditInPlaceKeyPressed(_Bar, _Key, _Modifiers);
        }
        else
        {
            bool BarActive = (_Bar->m_DrawHandles || _Bar->m_IsPopupList) && !_Bar->m_IsMinimized;
            bool DoIncr = true;
            CTwVarAtom *Atom = CTwVarGroup_FindShortcut(&_Bar->m_VarRoot, _Key, _Modifiers, &DoIncr);
            if( Atom!=NULL && Atom->m_Base.m_Visible )
            {
                if( !Atom->m_ReadOnly )
                {
                    CTwVarAtom_Increment(Atom, DoIncr ? +1 : -1 );
                    if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                        return true;
                    _Bar->m_HighlightClickBtnAuto = TwGetTimeSeconds();
                }
                CTwBar_NotUpToDate(_Bar);
                CTwBar_Show(_Bar, &Atom->m_Base);
                Handled = true;
            }
            else if( BarActive && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var )
            {
                if( _Key==TW_KEY_RIGHT )
                {
                    if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) ) 
                    {
                        CTwVarAtom *Atom = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        bool Accept = !Atom->m_NoSlider || Atom->m_Type==TW_TYPE_BUTTON 
                                      || Atom->m_Type==TW_TYPE_BOOL8 || Atom->m_Type==TW_TYPE_BOOL16 || Atom->m_Type==TW_TYPE_BOOL32 || Atom->m_Type==TW_TYPE_BOOLCPP
                                      || IsEnumType(Atom->m_Type);
                        if( !CTwVarAtom_IsReadOnly(Atom) && !_Bar->m_IsPopupList && Accept )
                        {
                            CTwVarAtom_Increment(Atom, +1);
                            if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                                return true;
                            _Bar->m_HighlightClickBtnAuto = TwGetTimeSeconds();
                            CTwBar_NotUpToDate(_Bar);
                        }
                    } 
                    else 
                    {
                        CTwVarGroup *Grp = ((CTwVarGroup *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        if( !Grp->m_Open )
                        {
                            Grp->m_Open = true;
                            CTwBar_NotUpToDate(_Bar);
                        }
                    }
                    Handled = true;
                }
                else if( _Key==TW_KEY_LEFT )
                {
                    if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) ) 
                    {
                        CTwVarAtom *Atom = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        bool Accept = !Atom->m_NoSlider || Atom->m_Type==TW_TYPE_BUTTON 
                                      || Atom->m_Type==TW_TYPE_BOOL8 || Atom->m_Type==TW_TYPE_BOOL16 || Atom->m_Type==TW_TYPE_BOOL32 || Atom->m_Type==TW_TYPE_BOOLCPP
                                      || IsEnumType(Atom->m_Type);
                        if( !CTwVarAtom_IsReadOnly(Atom) && Accept && !_Bar->m_IsPopupList )
                        {
                            CTwVarAtom_Increment(Atom, -1);
                            if( g_TwMgr==NULL ) // Mgr might have been destroyed by the client inside a callback call
                                return true;
                            _Bar->m_HighlightClickBtnAuto = TwGetTimeSeconds();
                            CTwBar_NotUpToDate(_Bar);
                        }
                    } 
                    else 
                    {
                        CTwVarGroup *Grp = ((CTwVarGroup *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        if( Grp->m_Open )
                        {
                            Grp->m_Open = false;
                            CTwBar_NotUpToDate(_Bar);
                        }
                    }
                    Handled = true;
                }
                else if( _Key==TW_KEY_RETURN )
                {
                    if( !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) ) 
                    {
                        CTwVarAtom *Atom = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        if( !CTwVarAtom_IsReadOnly(Atom) )
                        {
                            if( Atom->m_Type==TW_TYPE_BUTTON || Atom->m_Type==TW_TYPE_BOOLCPP 
                                || Atom->m_Type==TW_TYPE_BOOL8 || Atom->m_Type==TW_TYPE_BOOL16 || Atom->m_Type==TW_TYPE_BOOL32 )
                            {
                                bool isPopup =  _Bar->m_IsPopupList;
                                CTwVarAtom_Increment(Atom, +1);
                                if( g_TwMgr==NULL // Mgr might have been destroyed by the client inside a callback call
                                    || isPopup )  // A popup destroys itself
                                    return true;
                                _Bar->m_HighlightClickBtnAuto = TwGetTimeSeconds();
                                CTwBar_NotUpToDate(_Bar);
                            } 
                            else // if( IsEnumType(Atom->m_Type) )
                            {
                                // simulate a mouse click
                                int y = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine) + _Bar->m_Font->m_CharHeight/2;
                                int x = _Bar->m_PosX + _Bar->m_VarX1 + 2;
                                if( x>_Bar->m_PosX+_Bar->m_VarX2-2 ) 
                                    x = _Bar->m_PosX + _Bar->m_VarX2 - 2;
                                CTwBar_MouseMotion(_Bar, x, y);
                                CTwBar_MouseButton(_Bar, TW_MOUSE_LEFT, true, x, y);
                            }
                        }
                    } 
                    else 
                    {
                        CTwVarGroup *Grp = ((CTwVarGroup *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
                        Grp->m_Open = !Grp->m_Open;
                        CTwBar_NotUpToDate(_Bar);
                    }
                    Handled = true;
                }
                else if( _Key==TW_KEY_UP )
                {
                    --_Bar->m_HighlightedLine;
                    if( _Bar->m_HighlightedLine<0 )
                    {
                        _Bar->m_HighlightedLine = 0;
                        if( _Bar->m_FirstLine>0 )
                        {
                            --_Bar->m_FirstLine;
                            CTwBar_NotUpToDate(_Bar);
                        }
                    }
                    _Bar->m_HighlightedLineLastValid = _Bar->m_HighlightedLine;
                    Handled = true;
                }
                else if( _Key==TW_KEY_DOWN )
                {
                    ++_Bar->m_HighlightedLine;
                    if( _Bar->m_HighlightedLine>=(int)_Bar->m_HierTags.count )
                    {
                        _Bar->m_HighlightedLine = (int)_Bar->m_HierTags.count - 1;
                        if( _Bar->m_FirstLine<_Bar->m_NbHierLines-_Bar->m_NbDisplayedLines )
                        {
                            ++_Bar->m_FirstLine;
                            CTwBar_NotUpToDate(_Bar);
                        }                    
                    }
                    _Bar->m_HighlightedLineLastValid = _Bar->m_HighlightedLine;
                    Handled = true;
                }
                else if( _Key==TW_KEY_ESCAPE && _Bar->m_IsPopupList )
                {
                    Handled = true;
                    CTwBar *LinkedBar = _Bar->m_BarLinkedToPopupList;
                    TwDeleteBar(_Bar);
                    g_TwMgr->m_PopupBar = NULL;                
                    if( LinkedBar!=NULL )
                        LinkedBar->m_DrawHandles = true;
                    return true; // _Bar bar has been destroyed
                }
            }
            else if( BarActive )
            {
                if( _Key==TW_KEY_UP || _Key==TW_KEY_DOWN || _Key==TW_KEY_LEFT || _Key==TW_KEY_RIGHT || _Key==TW_KEY_RETURN )
                {
                    if( _Bar->m_HighlightedLineLastValid>=0 && _Bar->m_HighlightedLineLastValid<(int)_Bar->m_HierTags.count )
                        _Bar->m_HighlightedLine = _Bar->m_HighlightedLineLastValid;
                    else if( _Bar->m_HierTags.count>0 )
                    {
                        if( _Key==TW_KEY_UP )
                            _Bar->m_HighlightedLine = (int)_Bar->m_HierTags.count-1;
                        else
                            _Bar->m_HighlightedLine = 0;
                    }
                    Handled = true;
                }
                else if( _Key==TW_KEY_ESCAPE && _Bar->m_IsPopupList )
                {
                    Handled = true;
                    CTwBar *LinkedBar = _Bar->m_BarLinkedToPopupList;
                    TwDeleteBar(_Bar);
                    g_TwMgr->m_PopupBar = NULL;                
                    if( LinkedBar!=NULL )
                        LinkedBar->m_DrawHandles = true;
                    return true; // _Bar bar has been destroyed
                }
            }
        }
    }
    return Handled;
}

//  ---------------------------------------------------------------------------

bool CTwBar_KeyTest(CTwBar *_Bar, int _Key, int _Modifiers)
{
    assert(g_TwMgr->m_Graph && g_TwMgr->m_WndHeight>0 && g_TwMgr->m_WndWidth>0);
    bool Handled = false;
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);

    if( _Key>0 && _Key<TW_KEY_LAST )
    {
        if( _Bar->m_EditInPlace.m_Active )
            Handled = true;
        else
        {
            bool BarActive = (_Bar->m_DrawHandles || _Bar->m_IsPopupList) && !_Bar->m_IsMinimized;
            bool DoIncr;
            CTwVarAtom *Atom = CTwVarGroup_FindShortcut(&_Bar->m_VarRoot, _Key, _Modifiers, &DoIncr);
            if( Atom!=NULL && Atom->m_Base.m_Visible )
                Handled = true;
            else if( BarActive && ( _Key==TW_KEY_RIGHT || _Key==TW_KEY_LEFT || _Key==TW_KEY_UP || _Key==TW_KEY_DOWN
                                    || _Key==TW_KEY_RETURN || (_Key==TW_KEY_ESCAPE && _Bar->m_IsPopupList) ) )
                Handled = true;
        }
    }
    return Handled;
}

//  ---------------------------------------------------------------------------

bool CTwBar_Show(CTwBar *_Bar, CTwVar *_Var)
{
    if( _Var==NULL || !_Var->m_Visible )
        return false;
    if( !_Bar->m_UpToDate )
        CTwBar_Update(_Bar);

    if( CTwBar_IsTabbed(_Bar) )
    {
        const char *Tab = CTwVarGroup_TabOf(&_Bar->m_VarRoot, NULL, _Var);
        if( Tab!=NULL && strcmp(Tab, CTwBar_PageFilter(_Bar))!=0 )
        {
            CTwBar_ShowTab(_Bar, Tab);
            CTwBar_Update(_Bar);
        }
    }

    if( CTwBar_OpenHier(_Bar, &_Bar->m_VarRoot, _Var) )
    {
        if( !_Bar->m_UpToDate )
            CTwBar_Update(_Bar);
        int l = CTwBar_LineInHier(_Bar, &_Bar->m_VarRoot, NULL, _Var);
        if( l>=0 )
        {
            int visible_line_count = (_Bar->m_VarY1-_Bar->m_VarY0+1)/(_Bar->m_Font->m_CharHeight+_Bar->m_LineSep);
            if( visible_line_count<= 0 )
                visible_line_count = 1;
            if( l<_Bar->m_FirstLine || l>=_Bar->m_FirstLine+visible_line_count )
            {
                _Bar->m_FirstLine = l-visible_line_count/2;
                if( _Bar->m_FirstLine<0 )
                    _Bar->m_FirstLine = 0;
                CTwBar_NotUpToDate(_Bar);
                CTwBar_Update(_Bar);
                if( _Bar->m_NbDisplayedLines<visible_line_count )
                {
                    _Bar->m_FirstLine -= visible_line_count-_Bar->m_NbDisplayedLines;
                    if( _Bar->m_FirstLine<0 )
                        _Bar->m_FirstLine = 0;                    
                    CTwBar_NotUpToDate(_Bar);
                }
            }
            _Bar->m_HighlightedLine = l-_Bar->m_FirstLine;
            return true;
        }
    }

    return false;
}

//  ---------------------------------------------------------------------------

bool CTwBar_OpenHier(CTwBar *_Bar, CTwVarGroup *_Root, CTwVar *_Var)
{
    assert( _Root!=NULL );
    for(size_t i=0; i<_Root->m_Vars.count; ++i)
        if( _Root->m_Vars.items[i]!=NULL )
        {
            if( _Var==_Root->m_Vars.items[i]
                || (CTwVar_IsGroup(_Root->m_Vars.items[i]) && CTwBar_OpenHier(_Bar, (CTwVarGroup *)_Root->m_Vars.items[i], _Var)) )
            {
                _Root->m_Open = true;
                CTwBar_NotUpToDate(_Bar);
                return true;
            }
        }
    return false;
}

//  ---------------------------------------------------------------------------

int CTwBar_LineInHier(CTwBar *_Bar, CTwVarGroup *_Root, const char *_Tab, CTwVar *_Var)
{
    assert( _Root!=NULL );
    const char *Page = CTwBar_PageFilter(_Bar);
    const char *Tab = CTwVar_EffectiveTab(&_Root->m_Base, _Tab);
    int l = 0;
    for(size_t i=0; i<_Root->m_Vars.count; ++i)
        if( _Root->m_Vars.items[i]!=NULL && CTwVar_ShownOnPage(_Root->m_Vars.items[i], Tab, Page) )
        {
            if( _Var==_Root->m_Vars.items[i] )
                return l;
            else if( CTwVar_IsGroup(_Root->m_Vars.items[i]) && ((CTwVarGroup *)_Root->m_Vars.items[i])->m_Open )
            {
                ++l;
                int ll = CTwBar_LineInHier(_Bar, (CTwVarGroup *)_Root->m_Vars.items[i], Tab, _Var);
                if( ll>=0 )
                    return l+ll;
                else
                    l += -ll-2;
            }
            ++l;
        }
    return -l-1;
}

//  ---------------------------------------------------------------------------

void DrawArc(int _X, int _Y, int _Radius, float _StartAngleDeg, float _EndAngleDeg, color32 _Color) // angles in degree
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    if( Gr==NULL || !Gr->IsDrawing(Gr) || _Radius==0 || _StartAngleDeg==_EndAngleDeg )
        return;

    float startAngle = (float)M_PI*_StartAngleDeg/180;
    float endAngle = (float)M_PI*_EndAngleDeg/180;
    //float stepAngle = 8/(float)_Radius;   // segment length = 8 pixels
    float stepAngle = 4/(float)_Radius; // segment length = 4 pixels
    if( stepAngle>(float)M_PI/4 )
        stepAngle = (float)M_PI/4;
    bool fullCircle = fabsf(endAngle-startAngle)>=2.0f*(float)M_PI+fabsf(stepAngle);
    int numSteps;
    if( fullCircle )
    {
        numSteps = (int)((2.0f*(float)M_PI)/stepAngle);
        startAngle = 0;
        endAngle = 2.0f*(float)M_PI;
    }
    else
        numSteps = (int)(fabsf(endAngle-startAngle)/stepAngle);
    if( startAngle>endAngle )
        stepAngle = -stepAngle;

    int x0 = (int)(_X + _Radius * cosf(startAngle) + 0.5f);
    int y0 = (int)(_Y - _Radius * sinf(startAngle) + 0.5f);
    int x1, y1;
    float angle = startAngle+stepAngle;

    for( int i=0; i<numSteps; ++i, angle+=stepAngle )
    {
        x1 = (int)(_X + _Radius * cosf(angle) + 0.5f);
        y1 = (int)(_Y - _Radius * sinf(angle) + 0.5f);
        Gr->DrawLine(Gr, x0, y0, x1, y1, _Color, _Color, true);
        x0 = x1;
        y0 = y1;
    }

    if( fullCircle )
    {
        x1 = (int)(_X + _Radius * cosf(startAngle) + 0.5f);
        y1 = (int)(_Y - _Radius * sinf(startAngle) + 0.5f);
    }
    else
    {
        x1 = (int)(_X + _Radius * cosf(endAngle) + 0.5f);
        y1 = (int)(_Y - _Radius * sinf(endAngle) + 0.5f);
    }
    Gr->DrawLine(Gr, x0, y0, x1, y1, _Color, _Color, true);
}

// Thick arc: the ring sector between _InnerRadius and _OuterRadius (both
// inclusive, so it is _OuterRadius-_InnerRadius+1 pixels wide), angles in
// degrees, counter-clockwise like DrawArc. The body is one batch of
// triangles whose neighbouring segments share their vertices, so there are no
// gaps and no doubled alpha. DrawTriangles does not antialias, so both rims
// are traced once with DrawArc.
#define TW_RING_MAX_SEGMENTS 128
static void DrawRingArc(int _X, int _Y, int _InnerRadius, int _OuterRadius, float _StartAngleDeg, float _EndAngleDeg, color32 _Color)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    if( Gr==NULL || !Gr->IsDrawing(Gr) || _InnerRadius<0 || _OuterRadius<_InnerRadius || _StartAngleDeg==_EndAngleDeg )
        return;

    float rIn = (float)_InnerRadius;
    float rOut = (float)(_OuterRadius+1);
    float startAngle = (float)M_PI*_StartAngleDeg/180;
    float sweep = (float)M_PI*(_EndAngleDeg-_StartAngleDeg)/180;
    if( fabsf(sweep)>2.0f*(float)M_PI )
        sweep = (sweep>0) ? 2.0f*(float)M_PI : -2.0f*(float)M_PI;

    // About 4 pixels of outer rim per segment, like DrawArc, and at least 8.
    int numSegments = (int)ceilf(fabsf(sweep)*rOut/4.0f);
    if( numSegments<8 )
        numSegments = 8;
    if( numSegments>TW_RING_MAX_SEGMENTS )
        numSegments = TW_RING_MAX_SEGMENTS;

    int vertices[TW_RING_MAX_SEGMENTS*2*3*2];
    color32 colors[TW_RING_MAX_SEGMENTS*2*3];
    int *v = vertices;
    float c = cosf(startAngle), s = sinf(startAngle);
    int xi0 = _X+(int)floorf(rIn*c+0.5f),  yi0 = _Y-(int)floorf(rIn*s+0.5f);
    int xo0 = _X+(int)floorf(rOut*c+0.5f), yo0 = _Y-(int)floorf(rOut*s+0.5f);
    for( int i=1; i<=numSegments; ++i )
    {
        float a = startAngle + sweep*(float)i/(float)numSegments;
        c = cosf(a);
        s = sinf(a);
        int xi1 = _X+(int)floorf(rIn*c+0.5f),  yi1 = _Y-(int)floorf(rIn*s+0.5f);
        int xo1 = _X+(int)floorf(rOut*c+0.5f), yo1 = _Y-(int)floorf(rOut*s+0.5f);
        *v++ = xi0; *v++ = yi0;  *v++ = xo0; *v++ = yo0;  *v++ = xo1; *v++ = yo1;
        *v++ = xi0; *v++ = yi0;  *v++ = xo1; *v++ = yo1;  *v++ = xi1; *v++ = yi1;
        xi0 = xi1; yi0 = yi1;
        xo0 = xo1; yo0 = yo1;
    }
    for( int i=0; i<numSegments*2*3; ++i )
        colors[i] = _Color;
    Gr->DrawTriangles(Gr, numSegments*2, vertices, colors, TW_GRAPH_CULL_NONE);

    DrawArc(_X, _Y, _InnerRadius, _StartAngleDeg, _EndAngleDeg, _Color);
    DrawArc(_X, _Y, _OuterRadius+1, _StartAngleDeg, _EndAngleDeg, _Color);
}

static inline int RoundPx(float _V)
{
    return (int)floorf(_V+0.5f);
}

// Filled disc _Diameter pixels across around (_X,_Y): a fan of triangles in one
// batch, its rim traced by antialiased lines through the same vertices. An odd
// diameter centres the disc half a pixel right and down of (_X,_Y), since the
// vertices are whole pixels.
static void DrawDisc(int _X, int _Y, int _Diameter, color32 _Color)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    if( _Diameter<=0 )
        return;
    float r = 0.5f*(float)_Diameter;
    float cx = (float)_X + ((_Diameter&1) ? 0.5f : 0.0f);
    float cy = (float)_Y + ((_Diameter&1) ? 0.5f : 0.0f);
    // About 4 pixels of rim per segment, at least 8.
    int n = (int)ceilf(2.0f*(float)M_PI*r/4.0f);
    if( n<8 )
        n = 8;
    if( n>TW_RING_MAX_SEGMENTS )
        n = TW_RING_MAX_SEGMENTS;
    int vertices[TW_RING_MAX_SEGMENTS*3*2];
    color32 colors[TW_RING_MAX_SEGMENTS*3];
    int *v = vertices;
    int px = RoundPx(cx+r), py = RoundPx(cy);
    int x0 = RoundPx(cx), y0 = RoundPx(cy);
    for( int i=1; i<=n; ++i )
    {
        float a = 2.0f*(float)M_PI*(float)i/(float)n;
        int qx = RoundPx(cx+r*cosf(a)), qy = RoundPx(cy-r*sinf(a));
        *v++ = x0; *v++ = y0;  *v++ = px; *v++ = py;  *v++ = qx; *v++ = qy;
        Gr->DrawLine(Gr, px, py, qx, qy, _Color, _Color, true);
        px = qx;
        py = qy;
    }
    for( int i=0; i<n*3; ++i )
        colors[i] = _Color;
    Gr->DrawTriangles(Gr, n, vertices, colors, TW_GRAPH_CULL_NONE);
}

// Straight stroke _Width pixels wide, centred on the segment, butt ends: two
// triangles, with both long sides traced by antialiased lines.
static void DrawThickSegment(float _X0, float _Y0, float _X1, float _Y1, int _Width, color32 _Color)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    float dx = _X1-_X0, dy = _Y1-_Y0;
    float len = sqrtf(dx*dx+dy*dy);
    if( len<=0 || _Width<=0 )
        return;
    if( _Width==1 )
    {
        // Offsetting a 1 px stroke by half a pixel each side would round the
        // two edges unevenly and shift the line; draw it centred instead.
        Gr->DrawLine(Gr, RoundPx(_X0), RoundPx(_Y0), RoundPx(_X1), RoundPx(_Y1), _Color, _Color, true);
        return;
    }
    float h = 0.5f*(float)_Width;
    float nx = -dy/len*h, ny = dx/len*h;
    int ax = RoundPx(_X0+nx), ay = RoundPx(_Y0+ny);
    int bx = RoundPx(_X1+nx), by = RoundPx(_Y1+ny);
    int cx = RoundPx(_X1-nx), cy = RoundPx(_Y1-ny);
    int ex = RoundPx(_X0-nx), ey = RoundPx(_Y0-ny);
    int vertices[2*3*2] = { ax, ay, bx, by, cx, cy,  ax, ay, cx, cy, ex, ey };
    color32 colors[2*3] = { _Color, _Color, _Color, _Color, _Color, _Color };
    Gr->DrawTriangles(Gr, 2, vertices, colors, TW_GRAPH_CULL_NONE);
    Gr->DrawLine(Gr, ax, ay, bx, by, _Color, _Color, true);
    Gr->DrawLine(Gr, ex, ey, cx, cy, _Color, _Color, true);
}

//  ---------------------------------------------------------------------------

void CRotoSlider_Init(CRotoSlider *_Roto)
{
    _Roto->m_Var = NULL;
    _Roto->m_Active = false;
    _Roto->m_Subdiv = 256; // will be recalculated in RotoSliderOnLButtonDown
}

static void CRotoSlider_ClearInteraction(CRotoSlider *_Roto)
{
    _Roto->m_Var = NULL;
    _Roto->m_Active = false;
    _Roto->m_HasPrevious = false;
    _Roto->m_AngleDT = 0;
}

// RotoSlider colours. Sizes are in TwStyleGeometry (TwBar.h), scaled with the font.
#define TW_ROTO_WHITE           0x99ffffffu // white, alpha 0.6: ring, cursor line, handle, centre dot
#define TW_ROTO_MIN_COLOR       0xffe8c340u // yellow: the min bound and moves towards it
#define TW_ROTO_MAX_COLOR       0xffb07cffu // light violet: the max bound and moves towards it

// Point at _Radius from _Origin along _AngleRad (counter-clockwise, screen y down).
static void RotoPolar(CPoint _Origin, float _Radius, float _AngleRad, float *_X, float *_Y)
{
    *_X = (float)_Origin.x + _Radius*cosf(_AngleRad);
    *_Y = (float)_Origin.y - _Radius*sinf(_AngleRad);
}

// Radial tick across the ring at _AngleRad, shifted _Shift pixels along the ring.
static void RotoDrawTick(CPoint _Origin, const TwStyleGeometry *_Style, float _AngleRad, float _Shift, color32 _Color)
{
    float half = 0.5f*(float)_Style->roto_ring_width_px + (float)_Style->roto_tick_overhang_px;
    float r = (float)_Style->roto_ring_radius_px;
    float tx = -sinf(_AngleRad)*_Shift, ty = -cosf(_AngleRad)*_Shift;
    float x0, y0, x1, y1;
    RotoPolar(_Origin, r-half, _AngleRad, &x0, &y0);
    RotoPolar(_Origin, r+half, _AngleRad, &x1, &y1);
    DrawThickSegment(x0+tx, y0+ty, x1+tx, y1+ty, _Style->roto_tick_width_px, _Color);
}

void CTwBar_DrawRotoSlider(CTwBar *_Bar)
{
    ITwGraph *Gr = g_TwMgr->m_Graph;
    if( Gr==NULL || !Gr->IsDrawing(Gr) || !_Bar->m_Roto.m_Active )
        return;

    const TwStyleGeometry *style = &_Bar->m_Style.geometry;
    const CRotoSlider *roto = &_Bar->m_Roto;
    const CPoint origin = roto->m_Origin;
    const int ringIn = style->roto_ring_radius_px - style->roto_ring_width_px/2;
    const int ringOut = ringIn + style->roto_ring_width_px - 1;

    // 1. Ring, and 2. the progress arc on it: from the anchor angle (m_Angle0)
    // by the unwrapped angle turned since (m_AngleDT), in the colour of the
    // bound the value moves towards. No arc while the value has not changed;
    // past a full turn the arc fills the ring and hides it.
    double change = roto->m_HasPrevious ? roto->m_CurrentValue - roto->m_ValueAngle0 : 0;
    color32 arcColor = (change>0) ? TW_ROTO_MAX_COLOR : TW_ROTO_MIN_COLOR;
    float a0 = (float)roto->m_Angle0;
    float a1 = a0 + (float)roto->m_AngleDT;
    bool fullArc = (change!=0 && fabsf(a1-a0)>=360.0f);
    DrawRingArc(origin.x, origin.y, ringIn, ringOut, 0, 360, fullArc ? arcColor : TW_ROTO_WHITE);
    if( change!=0 && !fullArc && fabsf(a1-a0)>=1.0f )
    {
        DrawRingArc(origin.x, origin.y, ringIn, ringOut, a0, a1, arcColor);
        float capR = (float)(ringIn+ringOut+1)*0.5f;   // round caps
        for( int end=0; end<2; ++end )
        {
            float x, y;
            RotoPolar(origin, capR, (float)M_PI*(end ? a1 : a0)/180, &x, &y);
            DrawDisc(RoundPx(x), RoundPx(y), style->roto_ring_width_px, arcColor);
        }
    }

    if( roto->m_HasPrevious )
    {
        // 3. Bound ticks, only when the whole range fits in one turn: one
        // yellow tick where the value reaches min, two violet ticks with max
        // exactly between them. A longer range has no ticks.
        double varMin = -DOUBLE_MAX, varMax = DOUBLE_MAX, varStep = 1;
        CTwVarAtom_MinMaxStepToDouble(roto->m_Var, &varMin, &varMax, &varStep);
        if( varMax<DOUBLE_MAX && varMin>-DOUBLE_MAX && fabs(varStep)>DOUBLE_EPS && roto->m_Subdiv>0 )
        {
            double rangeSteps = (varMax-varMin)/fabs(varStep);
            if( rangeSteps<=(double)roto->m_Subdiv+1e-9 )
            {
                double turn = (double)roto->m_Subdiv*fabs(varStep);   // value change per turn
                double dtMax = 360.0*(varMax-roto->m_ValueAngle0)/turn;
                double dtMin = 360.0*(varMin-roto->m_ValueAngle0)/turn;
                // A range one step short of a full turn (for instance an 8-bit
                // type without limits: 255 steps of 256) would leave the min
                // tick a fraction of a degree off the max pair's centre; such
                // a range draws both bounds at one angle.
                if( rangeSteps>=(double)roto->m_Subdiv-1-1e-9 )
                    dtMax = dtMin+360.0;
                float aMax = (float)(M_PI*(roto->m_Angle0+dtMax)/180);
                float aMin = (float)(M_PI*(roto->m_Angle0+dtMin)/180);
                float gap = 0.5f*(float)style->roto_max_tick_gap_px;
                RotoDrawTick(origin, style, aMin, 0, TW_ROTO_MIN_COLOR);
                RotoDrawTick(origin, style, aMax, -gap, TW_ROTO_MAX_COLOR);
                RotoDrawTick(origin, style, aMax, gap, TW_ROTO_MAX_COLOR);
            }
        }
    }

    // 4. Cursor line, stopping short of the handle; 5. handle at the hidden cursor.
    const CPoint cursor = roto->m_Current;
    float dx = (float)(cursor.x-origin.x), dy = (float)(cursor.y-origin.y);
    float dist = sqrtf(dx*dx+dy*dy);
    // The handle is a disc the size of a title-bar button (F, U). The line stops the
    // gap short of its edge.
    const int handleRadius = style->roto_handle_diameter_px/2;
    float lineLen = dist - (float)(handleRadius+style->roto_cursor_line_gap_px);
    if( lineLen>0 )
        DrawThickSegment((float)origin.x, (float)origin.y, (float)origin.x+dx*lineLen/dist, (float)origin.y+dy*lineLen/dist, style->roto_cursor_line_width_px, TW_ROTO_WHITE);
    DrawDisc(cursor.x, cursor.y, style->roto_handle_diameter_px, TW_ROTO_WHITE);

    // 6. Centre dot.
    DrawDisc(origin.x, origin.y, style->roto_center_dot_diameter_px, TW_ROTO_WHITE);
}

double CTwBar_GetRotoSliderValue(const CTwBar *_Bar)
{
    assert(_Bar->m_Roto.m_Var!=NULL);
    return CTwVarAtom_ValueToDouble(_Bar->m_Roto.m_Var);
}

void CTwBar_SetRotoSliderValue(CTwBar *_Bar, double _Val)
{
    assert(_Bar->m_Roto.m_Var!=NULL);
    if( _Val!=_Bar->m_Roto.m_CurrentValue )
    {
        _Bar->m_Roto.m_CurrentValue = _Val;
        CTwVarAtom_ValueFromDouble(_Bar->m_Roto.m_Var, _Val);
        CTwBar_NotUpToDate(_Bar);
    }
}

double CTwBar_GetRotoSliderMin(const CTwBar *_Bar)
{
    assert(_Bar->m_Roto.m_Var!=NULL);
    double min = -DOUBLE_MAX;
    CTwVarAtom_MinMaxStepToDouble(_Bar->m_Roto.m_Var, &min, NULL, NULL);
    return min;
}

double CTwBar_GetRotoSliderMax(const CTwBar *_Bar)
{
    assert(_Bar->m_Roto.m_Var!=NULL);
    double max = DOUBLE_MAX;
    CTwVarAtom_MinMaxStepToDouble(_Bar->m_Roto.m_Var, NULL, &max, NULL);
    return max;
}

double CTwBar_GetRotoSliderStep(const CTwBar *_Bar)
{
    assert(_Bar->m_Roto.m_Var!=NULL);
    double step = 1;
    CTwVarAtom_MinMaxStepToDouble(_Bar->m_Roto.m_Var, NULL, NULL, &step);
    return step;
}

double CTwBar_GetRotoSliderSteppedValue(const CTwBar *_Bar)
{
    const double step = CTwBar_GetRotoSliderStep(_Bar);
    double d = _Bar->m_Roto.m_PreciseValue-_Bar->m_Roto.m_Value0;
    double n = (int)(d/step);
    return _Bar->m_Roto.m_Value0 + step*n;
}

// NSK 1
void CTwBar_RotoSliderOnMouseMove(CTwBar *_Bar, int _X, int _Y)
{
    CPoint p = CPoint_Make(_X, _Y);
    if( _Bar->m_Roto.m_Active ){
        _Bar->m_Roto.m_Current = p;
        CTwBar_SetRotoSliderValue(_Bar, CTwBar_GetRotoSliderSteppedValue(_Bar));
        /* Query the step once per motion event. SetRotoSliderValue above may
           invoke client code, so this intentionally stays afterward. */
        const double step = CTwBar_GetRotoSliderStep(_Bar);
        const double min_value = CTwBar_GetRotoSliderMin(_Bar);
        const double max_value = CTwBar_GetRotoSliderMax(_Bar);
        //DrawManip();

        double t = 0;
        float r = sqrtf((float)(  (_Bar->m_Roto.m_Current.x-_Bar->m_Roto.m_Origin.x)*(_Bar->m_Roto.m_Current.x-_Bar->m_Roto.m_Origin.x) 
                              + (_Bar->m_Roto.m_Current.y-_Bar->m_Roto.m_Origin.y)*(_Bar->m_Roto.m_Current.y-_Bar->m_Roto.m_Origin.y)));
        if( r>_Bar->m_Style.geometry.roto_activation_radius_px ){
            t = - atan2((double)(_Bar->m_Roto.m_Current.y-_Bar->m_Roto.m_Origin.y), (double)(_Bar->m_Roto.m_Current.x-_Bar->m_Roto.m_Origin.x));
            if( _Bar->m_Roto.m_HasPrevious ){
                CPoint v0 = CPoint_Sub(_Bar->m_Roto.m_Previous, _Bar->m_Roto.m_Origin);
                CPoint v1 = CPoint_Sub(_Bar->m_Roto.m_Current, _Bar->m_Roto.m_Origin);
                double l0 = sqrt((double)(v0.x*v0.x+v0.y*v0.y));
                double l1 = sqrt((double)(v1.x*v1.x+v1.y*v1.y));
                double dt = acos(max(-1+1.0e-30,min(1-1.0e-30,(double)(v0.x*v1.x+v0.y*v1.y)/(l0*l1))));
                if( v0.x*v1.y-v0.y*v1.x>0 )
                    dt = - dt;
                double preciseInc = (double)(_Bar->m_Roto.m_Subdiv) * dt/(2.0*M_PI) * step;
                if( preciseInc>step || preciseInc<-step )
                {
                    _Bar->m_Roto.m_PreciseValue += preciseInc;
                    if( _Bar->m_Roto.m_PreciseValue>max_value )
                    {
                        _Bar->m_Roto.m_PreciseValue = max_value;
                        _Bar->m_Roto.m_Value0 = max_value;

                        double da = 360*(max_value-_Bar->m_Roto.m_ValueAngle0)/((double)(_Bar->m_Roto.m_Subdiv)*step);
                        _Bar->m_Roto.m_Angle0 = (((int)((t/(2.0*M_PI)+1.0)*360.0+0.5)) % 360) - da;
                        _Bar->m_Roto.m_AngleDT = da;
                    }
                    else if( _Bar->m_Roto.m_PreciseValue<min_value )
                    {
                        _Bar->m_Roto.m_PreciseValue = min_value;
                        _Bar->m_Roto.m_Value0 = min_value;

                        double da = 360*(min_value-_Bar->m_Roto.m_ValueAngle0)/((double)(_Bar->m_Roto.m_Subdiv)*step);
                        _Bar->m_Roto.m_Angle0 = (((int)((t/(2.0*M_PI)+1.0)*360.0+0.5)) % 360) - da;
                        _Bar->m_Roto.m_AngleDT = da;
                    }
                    _Bar->m_Roto.m_Previous = _Bar->m_Roto.m_Current;
                    _Bar->m_Roto.m_AngleDT += 180.0*dt/M_PI;
                }
            }else{
                _Bar->m_Roto.m_Previous = _Bar->m_Roto.m_Current;
                _Bar->m_Roto.m_Value0 = CTwBar_GetRotoSliderValue(_Bar);
                _Bar->m_Roto.m_PreciseValue = _Bar->m_Roto.m_Value0;
                _Bar->m_Roto.m_HasPrevious = true;
                _Bar->m_Roto.m_Angle0 = ((int)((t/(2.0*M_PI)+1.0)*360.0+0.5)) % 360;
                _Bar->m_Roto.m_ValueAngle0 = _Bar->m_Roto.m_Value0;
                _Bar->m_Roto.m_AngleDT = 0;
            }
        }
        else
        {
            if( _Bar->m_Roto.m_HasPrevious )
            {
                CTwBar_SetRotoSliderValue(_Bar, CTwBar_GetRotoSliderSteppedValue(_Bar));
                _Bar->m_Roto.m_Value0 = CTwBar_GetRotoSliderValue(_Bar);
                _Bar->m_Roto.m_ValueAngle0 = _Bar->m_Roto.m_Value0;
                _Bar->m_Roto.m_PreciseValue = _Bar->m_Roto.m_Value0;
                _Bar->m_Roto.m_Angle0 = 0;    
            }
            _Bar->m_Roto.m_HasPrevious = false;
            _Bar->m_Roto.m_AngleDT = 0;
        }
        ANT_SET_CURSOR(Hidden);
    }else{
        if( _Bar->m_HighlightRotoBtn ){
            ANT_SET_CURSOR(Cross);
        }else{
            ANT_SET_CURSOR(Arrow);
        }
    }
}

void CTwBar_RotoSliderOnLButtonDown(CTwBar *_Bar, int _X, int _Y)
{
    CPoint p = CPoint_Make(_X, _Y);
    if( !_Bar->m_Roto.m_Active && _Bar->m_HighlightedLine>=0 && _Bar->m_HighlightedLine<(int)_Bar->m_HierTags.count && _Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var && !CTwVar_IsGroup(_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var) )
    {
        _Bar->m_Roto.m_Var = ((CTwVarAtom *)_Bar->m_HierTags.items[_Bar->m_HighlightedLine].m_Var);
        int y = CTwBar_LayoutRowY(_Bar, _Bar->m_HighlightedLine) + _Bar->m_Font->m_CharHeight/2;
        _Bar->m_Roto.m_Origin = CPoint_Make(p.x, y); //r.CenterPoint().y);
        _Bar->m_Roto.m_Current = p;
        _Bar->m_Roto.m_Active = true;
        _Bar->m_Roto.m_HasPrevious = false;
        _Bar->m_Roto.m_Angle0 = 0;
        _Bar->m_Roto.m_AngleDT = 0;
        //SetCapture();

        _Bar->m_Roto.m_Value0 = CTwBar_GetRotoSliderValue(_Bar);
        _Bar->m_Roto.m_CurrentValue = _Bar->m_Roto.m_Value0;
        _Bar->m_Roto.m_ValueAngle0 = _Bar->m_Roto.m_Value0;
        _Bar->m_Roto.m_PreciseValue = _Bar->m_Roto.m_Value0;
        //CTwBar_SetRotoSliderValue(_Bar, CTwBar_GetRotoSliderSteppedValue(_Bar));  Not here
        //DrawManip();

        _Bar->m_Roto.m_Subdiv = CTwBar_RotoStepsFor(_Bar, _Bar->m_Roto.m_Var);

        ANT_SET_CURSOR(Hidden);
    }
}

void CTwBar_RotoSliderOnLButtonUp(CTwBar *_Bar, int _X, int _Y)
{
    (void)_X, (void)_Y;
    //if( _Bar->m_Roto.m_Var )
    //  CTwBar_SetRotoSliderValue(_Bar, CTwBar_GetRotoSliderSteppedValue(_Bar));

    CRotoSlider_ClearInteraction(&_Bar->m_Roto);
    ANT_SET_CURSOR(Arrow);
}


//  ---------------------------------------------------------------------------

void CEditInPlace_Init(CEditInPlace *_Edit)
{
    assert( g_TwMgr!=NULL && g_TwMgr->m_Graph!=NULL );

    _Edit->m_Var = NULL;
    _Edit->m_Active = false;
    _Edit->m_String = sdsempty();
    _Edit->m_Clipboard = sdsempty();
    _Edit->m_EditTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);
    _Edit->m_EditSelTextObj = g_TwMgr->m_Graph->NewTextObj(g_TwMgr->m_Graph);

    _Edit->m_X = _Edit->m_Y = _Edit->m_Width = 0;
}

void CEditInPlace_Free(CEditInPlace *_Edit)
{
    assert( g_TwMgr!=NULL && g_TwMgr->m_Graph!=NULL );

    sdsfree(_Edit->m_String);
    sdsfree(_Edit->m_Clipboard);
    if( _Edit->m_EditTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Edit->m_EditTextObj);
    if( _Edit->m_EditSelTextObj )
        g_TwMgr->m_Graph->DeleteTextObj(g_TwMgr->m_Graph, _Edit->m_EditSelTextObj);
}

bool CTwBar_EditInPlaceIsReadOnly(CTwBar *_Bar)
{
    if( _Bar->m_EditInPlace.m_Var==NULL )
        return true;
    else if( _Bar->m_EditInPlace.m_Var->m_ReadOnly )
        return true;
    else if( _Bar->m_EditInPlace.m_Var->m_Type==TW_TYPE_CDSTRING && ((_Bar->m_EditInPlace.m_Var->m_Ptr==NULL && _Bar->m_EditInPlace.m_Var->m_SetCallback==NULL) || (_Bar->m_EditInPlace.m_Var->m_Ptr!=NULL && g_TwMgr->m_CopyCDStringToClient==NULL)) )
        return true;
    else
        return false;
}

// Wraps the LIVE edit buffer (not the atom's last-committed value) through the same
// wrap-and-cache machinery, and the atom's own m_NbTextLines/m_FirstTextLine scroll state, the
// read-only display uses - so the widget's scrollbar stays meaningful while typing and the text
// never re-wraps differently once the edit commits. Its own cache, since the display path's
// value_wrap_cache/full_width_wrap_cache/help_wrap_cache all hold the committed value instead. Cache-backed, hence
// cheap to call again per frame or per keystroke. Only the row ranges are of interest: the rows
// themselves are cut straight out of m_String, which the caller already has.
static void CTwBar_EditInPlaceMultilineWrap(CTwBar *_Bar, const CIntArray **_OutStarts, const CIntArray **_OutEnds)
{
    static CTwMultilineWrapCache edit_wrap_cache = {0};
    int WrapWidth = CTwMultilineWrapWidth(_Bar->m_Font, _Bar->m_EditInPlace.m_Width);
    CTwBar_MultilineWrapText(&edit_wrap_cache, _Bar->m_EditInPlace.m_Var, _Bar->m_EditInPlace.m_String, WrapWidth, _Bar->m_Font);
    *_OutStarts = &edit_wrap_cache.m_LineStarts;
    *_OutEnds = &edit_wrap_cache.m_LineEnds;
}

// CTwBar_EditInPlaceDraw's multiline branch: the same text/selection/caret drawing as the
// single-line code below, repeated once per visible row instead of once for the whole
// horizontally-scrolled string.
static void CTwBar_EditInPlaceDrawMultiline(CTwBar *_Bar)
{
    struct CTwMultilineVal *ML = &_Bar->m_EditInPlace.m_Var->m_Val.m_Multiline;
    const CIntArray *Starts, *Ends;
    CTwBar_EditInPlaceMultilineWrap(_Bar, &Starts, &Ends);
    int StringLen = (int)sdslen(_Bar->m_EditInPlace.m_String);
    int WrapWidth = CTwMultilineWrapWidth(_Bar->m_Font, _Bar->m_EditInPlace.m_Width);

    // Vertical analogue of the single-line branch's horizontal m_FirstChar auto-scroll.
    int CaretRow = CTwBar_MultilineRowForOffset(Starts, _Bar->m_EditInPlace.m_CaretPos);
    if( CaretRow<ML->m_FirstTextLine )
        ML->m_FirstTextLine = CaretRow;
    else if( CaretRow>=ML->m_FirstTextLine+ML->m_NbLines )
        ML->m_FirstTextLine = CaretRow-ML->m_NbLines+1;
    CTwBar_MultilineClampFirstTextLine(ML);

    int BlockY0, BlockY1;
    if( CTwBar_MultilineBlockYForAtom(_Bar, _Bar->m_EditInPlace.m_Var, &BlockY0, &BlockY1) )
        CTwBar_MultilineUpdateScrollThumb(_Bar, ML, BlockY0, BlockY1);

    int SelMin = min(_Bar->m_EditInPlace.m_CaretPos, _Bar->m_EditInPlace.m_SelectionStart);
    int SelMax = max(_Bar->m_EditInPlace.m_CaretPos, _Bar->m_EditInPlace.m_SelectionStart);
    color32 ColText = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValTextRO : _Bar->m_ColEditText;
    color32 ColBg = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValBg : _Bar->m_ColEditBg;
    color32 ColSelBg = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValTextRO : _Bar->m_ColEditSelBg;
    int row_height_px = _Bar->m_Font->m_CharHeight+_Bar->m_LineSep;
    int RowX = _Bar->m_PosX+_Bar->m_EditInPlace.m_X;

    for( int r=0; r<ML->m_NbLines; ++r )
    {
        int LineIdx = ML->m_FirstTextLine+r;
        int RowStart, RowEnd;
        CTwBar_MultilineSourceRangeAt(Starts, Ends, StringLen, LineIdx, &RowStart, &RowEnd);
        int RowY = _Bar->m_PosY+_Bar->m_EditInPlace.m_Y+r*row_height_px;

        // BuildText's width is WrapWidth, not the raw gutter-including m_EditInPlace.m_Width:
        // this runs after CTwBar_DrawMultilineWidgets drew the block's own scrollbar, so a wider
        // opaque row background would cover it for as long as editing is active. It still
        // occludes the stale committed text, which never rendered past WrapWidth either.
        sds RowStr = sdsnewlen(_Bar->m_EditInPlace.m_String+RowStart, RowEnd-RowStart);
        const char *RowStrC = RowStr;
        g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditTextObj, &RowStrC, NULL, NULL, 1, _Bar->m_Font, 0, WrapWidth);
        g_TwMgr->m_Graph->DrawText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditTextObj, RowX, RowY, ColText, ColBg);
        sdsfree(RowStr);

        // Selection highlight: this row's own slice of [SelMin,SelMax), if any.
        int Lo = max(SelMin, RowStart), Hi = min(SelMax, RowEnd);
        int SelWidth = CTwBar_MultilineRowPixelX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, Lo, Hi);
        if( Hi>Lo && SelWidth>0 )
        {
            int PreWidth = CTwBar_MultilineRowPixelX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, RowStart, Lo);
            sds SelStr = sdsnewlen(_Bar->m_EditInPlace.m_String+Lo, Hi-Lo);
            const char *SelStrC = SelStr;
            g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditSelTextObj, &SelStrC, NULL, NULL, 1, _Bar->m_Font, 0, SelWidth);
            g_TwMgr->m_Graph->DrawText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditSelTextObj, RowX+PreWidth, RowY, _Bar->m_ColEditSelText, ColSelBg);
            sdsfree(SelStr);
        }

        // min(...,RowEnd) pins the caret to the visual end of the row when it has stepped onto
        // whitespace or a '\n' dropped at a wrap seam: those bytes are still in the flat string
        // but render on neither row.
        if( LineIdx==CaretRow )
        {
            int CaretEnd = min(_Bar->m_EditInPlace.m_CaretPos, RowEnd);
            int CaretX = RowX + CTwBar_MultilineRowPixelX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, RowStart, CaretEnd);
            g_TwMgr->m_Graph->DrawLine(g_TwMgr->m_Graph, CaretX, RowY+1, CaretX, RowY+_Bar->m_Font->m_CharHeight, _Bar->m_ColEditText, _Bar->m_ColEditText, false);
        }
    }
}

void CTwBar_EditInPlaceDraw(CTwBar *_Bar)
{
    if( !_Bar->m_EditInPlace.m_Active || _Bar->m_EditInPlace.m_Var==NULL || _Bar->m_EditInPlace.m_Width<=0 )
        return;

    if( IsMultilineTextVar(&_Bar->m_EditInPlace.m_Var->m_Base) )
    {
        CTwBar_EditInPlaceDrawMultiline(_Bar);
        return;
    }

    // adjust m_FirstChar to see the caret, and extract the visible sub-string
    int i, StringLen = (int)sdslen(_Bar->m_EditInPlace.m_String);
    if( _Bar->m_EditInPlace.m_FirstChar>_Bar->m_EditInPlace.m_CaretPos )
        _Bar->m_EditInPlace.m_FirstChar = _Bar->m_EditInPlace.m_CaretPos;
    int SubstrWidth = 0;
    for( i=min(_Bar->m_EditInPlace.m_CaretPos, StringLen-1); i>=0 && SubstrWidth<_Bar->m_EditInPlace.m_Width; --i )
    {
        unsigned char u = _Bar->m_EditInPlace.m_String[i];
        SubstrWidth += _Bar->m_Font->m_CharWidth[u];
    }
    int FirstChar = max(0, i);
    if( SubstrWidth>=_Bar->m_EditInPlace.m_Width )
        FirstChar += 2;
    if( _Bar->m_EditInPlace.m_FirstChar<FirstChar && FirstChar<StringLen )
        _Bar->m_EditInPlace.m_FirstChar = FirstChar;
    if( _Bar->m_EditInPlace.m_CaretPos==_Bar->m_EditInPlace.m_FirstChar && _Bar->m_EditInPlace.m_FirstChar>0 )
        --_Bar->m_EditInPlace.m_FirstChar;
    SubstrWidth = 0;
    for( i=_Bar->m_EditInPlace.m_FirstChar; i<StringLen && SubstrWidth<_Bar->m_EditInPlace.m_Width; ++i )
    {
        unsigned char u = _Bar->m_EditInPlace.m_String[i];
        SubstrWidth += _Bar->m_Font->m_CharWidth[u];
    }
    int LastChar = i;
    if( SubstrWidth>=_Bar->m_EditInPlace.m_Width )
        --LastChar;
    sds Substr = sdsnewlen( _Bar->m_EditInPlace.m_String+_Bar->m_EditInPlace.m_FirstChar, LastChar-_Bar->m_EditInPlace.m_FirstChar );

    // compute caret x pos
    int CaretX = _Bar->m_PosX + _Bar->m_EditInPlace.m_X;
    for( i=_Bar->m_EditInPlace.m_FirstChar; i<_Bar->m_EditInPlace.m_CaretPos && i<StringLen; ++i )
    {
        unsigned char u = _Bar->m_EditInPlace.m_String[i];
        CaretX += _Bar->m_Font->m_CharWidth[u];
    }

    // draw edit text
    color32 ColText = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValTextRO : _Bar->m_ColEditText;
    color32 ColBg = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValBg : _Bar->m_ColEditBg;
    const char *SubstrC = Substr;
    g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditTextObj, &SubstrC, NULL, NULL, 1, _Bar->m_Font, 0, _Bar->m_EditInPlace.m_Width);
    g_TwMgr->m_Graph->DrawText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditTextObj, _Bar->m_PosX+_Bar->m_EditInPlace.m_X, _Bar->m_PosY+_Bar->m_EditInPlace.m_Y, ColText, ColBg);
    sdsfree(Substr);

    // draw selected text
    sds StrSelected;
    if( _Bar->m_EditInPlace.m_CaretPos>_Bar->m_EditInPlace.m_SelectionStart )
    {
        int FirstSel = max(_Bar->m_EditInPlace.m_SelectionStart, _Bar->m_EditInPlace.m_FirstChar);
        int LastSel = min(_Bar->m_EditInPlace.m_CaretPos, LastChar);
        StrSelected = sdsnewlen( _Bar->m_EditInPlace.m_String+FirstSel, LastSel-FirstSel );
    }
    else
    {
        int FirstSel = max(_Bar->m_EditInPlace.m_CaretPos, _Bar->m_EditInPlace.m_FirstChar);
        int LastSel = min(_Bar->m_EditInPlace.m_SelectionStart, LastChar);
        StrSelected = sdsnewlen( _Bar->m_EditInPlace.m_String+FirstSel, LastSel-FirstSel );
    }
    int SelWidth = 0;
    for( i=0; i<(int)sdslen(StrSelected); ++i )
    {
        unsigned char u = StrSelected[i];
        SelWidth += _Bar->m_Font->m_CharWidth[u];
    }
    if( SelWidth>0 && sdslen(StrSelected)>0 )
    {
        color32 ColSelBg = CTwBar_EditInPlaceIsReadOnly(_Bar) ? _Bar->m_ColValTextRO : _Bar->m_ColEditSelBg;
        const char *StrSelectedC = StrSelected;
        g_TwMgr->m_Graph->BuildText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditSelTextObj, &StrSelectedC, NULL, NULL, 1, _Bar->m_Font, 0, SelWidth);
        if ( _Bar->m_EditInPlace.m_CaretPos>_Bar->m_EditInPlace.m_SelectionStart )
            g_TwMgr->m_Graph->DrawText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditSelTextObj, CaretX-SelWidth, _Bar->m_PosY+_Bar->m_EditInPlace.m_Y, _Bar->m_ColEditSelText, ColSelBg);
        else
            g_TwMgr->m_Graph->DrawText(g_TwMgr->m_Graph, _Bar->m_EditInPlace.m_EditSelTextObj, CaretX, _Bar->m_PosY+_Bar->m_EditInPlace.m_Y, _Bar->m_ColEditSelText, ColSelBg);
    }
    sdsfree(StrSelected);

    // draw caret
    if( CaretX<=_Bar->m_PosX+_Bar->m_EditInPlace.m_X+_Bar->m_EditInPlace.m_Width )
        g_TwMgr->m_Graph->DrawLine(g_TwMgr->m_Graph, CaretX, _Bar->m_PosY+_Bar->m_EditInPlace.m_Y+1, CaretX, _Bar->m_PosY+_Bar->m_EditInPlace.m_Y+_Bar->m_Font->m_CharHeight, _Bar->m_ColEditText, _Bar->m_ColEditText, false);
}

bool CTwBar_EditInPlaceAcceptVar(CTwBar *_Bar, const CTwVarAtom* _Var)
{
    (void)_Bar;
    if( _Var==NULL )
        return false;
    if( IsNumericAtomType(_Var->m_Type) )
        return true;
    if( _Var->m_Type==TW_TYPE_CDSTRING )
        return true;
    if( IsCSStringType(_Var->m_Type) )
        return true;

    return false;
}

void CTwBar_EditInPlaceStart(CTwBar *_Bar, CTwVarAtom* _Var, int _X, int _Y, int _Width)
{
    if( _Bar->m_EditInPlace.m_Active )
        CTwBar_EditInPlaceEnd(_Bar, true);

    _Bar->m_EditInPlace.m_Active = true;
    _Bar->m_EditInPlace.m_Var = _Var;
    _Bar->m_EditInPlace.m_X = _X;
    _Bar->m_EditInPlace.m_Y = _Y;
    _Bar->m_EditInPlace.m_Width = _Width;
    CTwVarAtom_ValueToString(_Bar->m_EditInPlace.m_Var, &_Bar->m_EditInPlace.m_String);
    if( _Bar->m_EditInPlace.m_Var->m_Type==TW_TYPE_CHAR )
        sdsrange(_Bar->m_EditInPlace.m_String, 0, 0);
    _Bar->m_EditInPlace.m_CaretPos = (int)sdslen(_Bar->m_EditInPlace.m_String);
    if( CTwBar_EditInPlaceIsReadOnly(_Bar) )
        _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
    else
        _Bar->m_EditInPlace.m_SelectionStart = 0;
    _Bar->m_EditInPlace.m_FirstChar = 0;
    _Bar->m_EditInPlace.m_DesiredX = -1;
}

static void CTwBar_EditInPlaceClearInteraction(CEditInPlace *_Edit)
{
    _Edit->m_Active = false;
    _Edit->m_Var = NULL;
}

void CTwBar_EditInPlaceEnd(CTwBar *_Bar, bool _Commit)
{
    if( _Commit && _Bar->m_EditInPlace.m_Active && _Bar->m_EditInPlace.m_Var!=NULL )
    {
        if( _Bar->m_EditInPlace.m_Var->m_Type==TW_TYPE_CDSTRING )
        {
            if( _Bar->m_EditInPlace.m_Var->m_SetCallback!=NULL )
            {
                const char *String = _Bar->m_EditInPlace.m_String;
                _Bar->m_EditInPlace.m_Var->m_SetCallback(&String, _Bar->m_EditInPlace.m_Var->m_ClientData);
            }
            else
            {
                char **StringPtr = (char **)_Bar->m_EditInPlace.m_Var->m_Ptr;
                if( StringPtr!=NULL && g_TwMgr->m_CopyCDStringToClient!=NULL )
                    g_TwMgr->m_CopyCDStringToClient(StringPtr, _Bar->m_EditInPlace.m_String);
            }
        }
        else if( IsCSStringType(_Bar->m_EditInPlace.m_Var->m_Type) )
        {
            int n = TW_CSSTRING_SIZE(_Bar->m_EditInPlace.m_Var->m_Type);
            if( n>0 )
            {
                if( (int)sdslen(_Bar->m_EditInPlace.m_String)>n-1 )
                    sdsrange(_Bar->m_EditInPlace.m_String, 0, n-2);
                if( _Bar->m_EditInPlace.m_Var->m_SetCallback!=NULL )
                    _Bar->m_EditInPlace.m_Var->m_SetCallback(_Bar->m_EditInPlace.m_String, _Bar->m_EditInPlace.m_Var->m_ClientData);
                else if( _Bar->m_EditInPlace.m_Var->m_Ptr!=NULL )
                {
                    if( n>1 )
                        strncpy((char *)_Bar->m_EditInPlace.m_Var->m_Ptr, _Bar->m_EditInPlace.m_String, n-1);
                    ((char *)_Bar->m_EditInPlace.m_Var->m_Ptr)[n-1] = '\0';
                }
            }
        }
        else if( _Bar->m_EditInPlace.m_Var->m_Type==TW_TYPE_COLORPICKER )
        {
            // A color picker's hex code: a code that does not parse changes nothing.
            CTwVarAtom *Var = _Bar->m_EditInPlace.m_Var;
            float Current[4], Rgba[4];
            CTwVarAtom_PickerRead(Var, Current);
            memcpy(Rgba, Current, sizeof(Rgba));
            if( TwColorPicker_ParseHex(_Bar->m_EditInPlace.m_String, Var->m_Val.m_Picker.m_HasAlpha, Rgba) )
                CTwVarAtom_PickerWrite(Var, Current, Rgba);
        }
        else
        {
            double Val = 0, Min = 0, Max = 0, Step = 0;
            int n = 0;
            if( _Bar->m_EditInPlace.m_Var->m_Type==TW_TYPE_CHAR )
            {
                unsigned char Char = 0;
                n = sscanf(_Bar->m_EditInPlace.m_String, "%c", &Char);
                Val = Char;
            }
            else
                n = sscanf(_Bar->m_EditInPlace.m_String, "%lf", &Val);
            if( n==1 )
            {
                CTwVarAtom_MinMaxStepToDouble(_Bar->m_EditInPlace.m_Var, &Min, &Max, &Step);
                if( Val<Min )
                    Val = Min;
                else if( Val>Max )
                    Val = Max;
                CTwVarAtom_ValueFromDouble(_Bar->m_EditInPlace.m_Var, Val);
            }
        }
        if( g_TwMgr!=NULL ) // Mgr might have been destroyed by the client inside a callback call
            CTwBar_NotUpToDate(_Bar);
    }
    CTwBar_EditInPlaceClearInteraction(&_Bar->m_EditInPlace);
}

// Insert _Len bytes from _Text at byte offset _Pos into _S, growing it as needed.
static sds SdsInsertAt(sds _S, int _Pos, const char *_Text, size_t _Len)
{
    size_t oldLen = sdslen(_S);
    assert( _Pos>=0 && (size_t)_Pos<=oldLen );
    _S = sdsMakeRoomFor(_S, _Len);
    memmove(_S+_Pos+_Len, _S+_Pos, oldLen-_Pos);
    memcpy(_S+_Pos, _Text, _Len);
    sdsIncrLen(_S, (ssize_t)_Len);
    return _S;
}

// Remove _Len bytes at byte offset _Pos from _S, in place (never reallocates).
static void SdsEraseAt(sds _S, int _Pos, int _Len)
{
    size_t oldLen = sdslen(_S);
    assert( _Pos>=0 && _Len>=0 && (size_t)(_Pos+_Len)<=oldLen );
    memmove(_S+_Pos, _S+_Pos+_Len, oldLen-_Pos-_Len);
    sdssetlen(_S, oldLen-_Len);
    _S[oldLen-_Len] = '\0';
}

// The next word boundary in _String[0.._Len) from _From: skip whitespace, then skip the
// following run of non-whitespace. '\n' and '\t' get no special casing beyond isspace, matching
// how the rest of the edit-in-place code treats them.
static int CTwBar_EditInPlaceWordBoundary(const char *_String, int _Len, int _From, bool _Forward)
{
    int i = _From;
    if( _Forward )
    {
        while( i<_Len && isspace((unsigned char)_String[i]) )
            ++i;
        while( i<_Len && !isspace((unsigned char)_String[i]) )
            ++i;
    }
    else
    {
        while( i>0 && isspace((unsigned char)_String[i-1]) )
            --i;
        while( i>0 && !isspace((unsigned char)_String[i-1]) )
            --i;
    }
    return i;
}

bool CTwBar_EditInPlaceKeyPressed(CTwBar *_Bar, int _Key, int _Modifiers)
{
    if( !_Bar->m_EditInPlace.m_Active )
        return false;
    bool Handled = true; // if EditInPlace is active, it catches all key events
    bool DoCopy = false, DoPaste = false;
    // macOS reserves Ctrl+Left/Right system-wide for Mission Control, so it never reaches the
    // app; every macOS text editor uses Option+Arrow to jump by word instead - the same
    // per-platform accommodation this function already makes for Cmd-vs-Ctrl copy/paste below.
#if defined ANT_OSX
    int WordJumpMod = TW_KMOD_ALT;
#else
    int WordJumpMod = TW_KMOD_CTRL;
#endif
    bool WordJump = (_Modifiers==WordJumpMod);
    bool WordJumpSelect = (_Modifiers==(WordJumpMod|TW_KMOD_SHIFT));

    switch( _Key )
    {
    case TW_KEY_ESCAPE:
        CTwBar_EditInPlaceEnd(_Bar, false);
        break;
    case TW_KEY_RETURN:
        CTwBar_EditInPlaceEnd(_Bar, true);
        break;
    case TW_KEY_LEFT:
        if( WordJump || WordJumpSelect )
        {
            _Bar->m_EditInPlace.m_CaretPos = CTwBar_EditInPlaceWordBoundary(_Bar->m_EditInPlace.m_String, (int)sdslen(_Bar->m_EditInPlace.m_String), _Bar->m_EditInPlace.m_CaretPos, false);
            if( !WordJumpSelect )
                _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        }
        else if( _Modifiers==TW_KMOD_SHIFT )
            _Bar->m_EditInPlace.m_CaretPos = max(0, _Bar->m_EditInPlace.m_CaretPos-1);
        else
        {
            if( _Bar->m_EditInPlace.m_SelectionStart!=_Bar->m_EditInPlace.m_CaretPos )
                _Bar->m_EditInPlace.m_CaretPos = min(_Bar->m_EditInPlace.m_SelectionStart, _Bar->m_EditInPlace.m_CaretPos);
            else
                _Bar->m_EditInPlace.m_CaretPos = max(0, _Bar->m_EditInPlace.m_CaretPos-1);
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        }
        _Bar->m_EditInPlace.m_DesiredX = -1;
        break;
    case TW_KEY_RIGHT:
        if( WordJump || WordJumpSelect )
        {
            _Bar->m_EditInPlace.m_CaretPos = CTwBar_EditInPlaceWordBoundary(_Bar->m_EditInPlace.m_String, (int)sdslen(_Bar->m_EditInPlace.m_String), _Bar->m_EditInPlace.m_CaretPos, true);
            if( !WordJumpSelect )
                _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        }
        else if( _Modifiers==TW_KMOD_SHIFT )
            _Bar->m_EditInPlace.m_CaretPos = min((int)sdslen(_Bar->m_EditInPlace.m_String), _Bar->m_EditInPlace.m_CaretPos+1);
        else
        {
            if( _Bar->m_EditInPlace.m_SelectionStart!=_Bar->m_EditInPlace.m_CaretPos )
                _Bar->m_EditInPlace.m_CaretPos = max(_Bar->m_EditInPlace.m_SelectionStart, _Bar->m_EditInPlace.m_CaretPos);
            else
                _Bar->m_EditInPlace.m_CaretPos = min((int)sdslen(_Bar->m_EditInPlace.m_String), _Bar->m_EditInPlace.m_CaretPos+1);
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        }
        _Bar->m_EditInPlace.m_DesiredX = -1;
        break;
    case TW_KEY_UP:
    case TW_KEY_DOWN:
        // Only a multiline-configured atom has rows to move between; for every other atom this
        // stays the no-op it already was, and it is the one case that keeps m_DesiredX.
        if( IsMultilineTextVar(&_Bar->m_EditInPlace.m_Var->m_Base) )
        {
            const CIntArray *Starts, *Ends;
            CTwBar_EditInPlaceMultilineWrap(_Bar, &Starts, &Ends);
            int StringLen = (int)sdslen(_Bar->m_EditInPlace.m_String);
            int CurRow = CTwBar_MultilineRowForOffset(Starts, _Bar->m_EditInPlace.m_CaretPos);
            int TargetRow = (_Key==TW_KEY_UP) ? CurRow-1 : CurRow+1;
            int RowStart, RowEnd;
            if( _Bar->m_EditInPlace.m_DesiredX<0 )
            {
                CTwBar_MultilineSourceRangeAt(Starts, Ends, StringLen, CurRow, &RowStart, &RowEnd);
                _Bar->m_EditInPlace.m_DesiredX = CTwBar_MultilineRowPixelX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, RowStart, _Bar->m_EditInPlace.m_CaretPos);
            }
            if( TargetRow>=0 && TargetRow<(int)Starts->count ) // else already at the first/last row: caret stays put
            {
                CTwBar_MultilineSourceRangeAt(Starts, Ends, StringLen, TargetRow, &RowStart, &RowEnd);
                _Bar->m_EditInPlace.m_CaretPos = CTwBar_MultilineOffsetForRowX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, RowStart, RowEnd, _Bar->m_EditInPlace.m_DesiredX);
                if( _Modifiers!=TW_KMOD_SHIFT )
                    _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
            }
        }
        break;
    case TW_KEY_BACKSPACE:
        if( !CTwBar_EditInPlaceIsReadOnly(_Bar) )
        {
            if( _Bar->m_EditInPlace.m_SelectionStart==_Bar->m_EditInPlace.m_CaretPos )
                _Bar->m_EditInPlace.m_SelectionStart = max(0, _Bar->m_EditInPlace.m_CaretPos-1);
            CTwBar_EditInPlaceEraseSelect(_Bar);
        }
        break;
    case TW_KEY_DELETE:
        if( !CTwBar_EditInPlaceIsReadOnly(_Bar) )
        {
            if( _Bar->m_EditInPlace.m_SelectionStart==_Bar->m_EditInPlace.m_CaretPos )
                _Bar->m_EditInPlace.m_SelectionStart = min(_Bar->m_EditInPlace.m_CaretPos+1, (int)sdslen(_Bar->m_EditInPlace.m_String));
            CTwBar_EditInPlaceEraseSelect(_Bar);
        }
        break;
    case TW_KEY_HOME:
        _Bar->m_EditInPlace.m_CaretPos = 0;
        if( _Modifiers!=TW_KMOD_SHIFT )
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        _Bar->m_EditInPlace.m_DesiredX = -1;
        break;
    case TW_KEY_END:
        _Bar->m_EditInPlace.m_CaretPos = (int)sdslen(_Bar->m_EditInPlace.m_String);
        if( _Modifiers!=TW_KMOD_SHIFT )
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        _Bar->m_EditInPlace.m_DesiredX = -1;
        break;
    case TW_KEY_INSERT:
        if( _Modifiers==TW_KMOD_CTRL )
            DoCopy = true;
        else if( _Modifiers==TW_KMOD_SHIFT )
            DoPaste = true;
        break;
    default:
#if defined ANT_OSX
        // macOS convention is Command+C/Command+V, not Control+C/Control+V;
        // accept either so both muscle memories work.
        if( _Modifiers==TW_KMOD_CTRL || _Modifiers==TW_KMOD_META )
#else
        if( _Modifiers==TW_KMOD_CTRL )
#endif
        {
            if( _Key=='c' || _Key=='C' )
                DoCopy = true;
            else if( _Key=='v' || _Key=='V' )
                DoPaste = true;
        }
        else if( _Key>=32 && _Key<=255 )
        {
            if( !CTwBar_EditInPlaceIsReadOnly(_Bar) && _Bar->m_EditInPlace.m_CaretPos>=0 && _Bar->m_EditInPlace.m_CaretPos<=(int)sdslen(_Bar->m_EditInPlace.m_String) )
            {
                if( _Bar->m_EditInPlace.m_SelectionStart!=_Bar->m_EditInPlace.m_CaretPos )
                    CTwBar_EditInPlaceEraseSelect(_Bar);
                char Ch = (char)_Key;
                _Bar->m_EditInPlace.m_String = SdsInsertAt(_Bar->m_EditInPlace.m_String, _Bar->m_EditInPlace.m_CaretPos, &Ch, 1);
                ++_Bar->m_EditInPlace.m_CaretPos;
                _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
                _Bar->m_EditInPlace.m_DesiredX = -1;
            }
        }
    }

    if( DoPaste && !CTwBar_EditInPlaceIsReadOnly(_Bar) )
    {
        if( _Bar->m_EditInPlace.m_SelectionStart!=_Bar->m_EditInPlace.m_CaretPos )
            CTwBar_EditInPlaceEraseSelect(_Bar);
        sds Str = sdsempty();
        if( CTwBar_EditInPlaceGetClipboard(_Bar, &Str) && sdslen(Str)>0 )
        {
            _Bar->m_EditInPlace.m_String = SdsInsertAt(_Bar->m_EditInPlace.m_String, _Bar->m_EditInPlace.m_CaretPos, Str, sdslen(Str));
            _Bar->m_EditInPlace.m_CaretPos += (int)sdslen(Str);
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
            _Bar->m_EditInPlace.m_DesiredX = -1;
        }
        sdsfree(Str);
    }
    if( DoCopy )
    {
        sds Str;
        if( _Bar->m_EditInPlace.m_CaretPos>_Bar->m_EditInPlace.m_SelectionStart )
            Str = sdsnewlen(_Bar->m_EditInPlace.m_String+_Bar->m_EditInPlace.m_SelectionStart, _Bar->m_EditInPlace.m_CaretPos-_Bar->m_EditInPlace.m_SelectionStart);
        else if( _Bar->m_EditInPlace.m_CaretPos<_Bar->m_EditInPlace.m_SelectionStart )
            Str = sdsnewlen(_Bar->m_EditInPlace.m_String+_Bar->m_EditInPlace.m_CaretPos, _Bar->m_EditInPlace.m_SelectionStart-_Bar->m_EditInPlace.m_CaretPos);
        else
            Str = sdsempty();
        CTwBar_EditInPlaceSetClipboard(_Bar, Str);
        sdsfree(Str);
    }

    return Handled;
}


bool CTwBar_EditInPlaceEraseSelect(CTwBar *_Bar)
{
    assert(_Bar->m_EditInPlace.m_Active);
    if( !CTwBar_EditInPlaceIsReadOnly(_Bar) && _Bar->m_EditInPlace.m_SelectionStart!=_Bar->m_EditInPlace.m_CaretPos )
    {
        int PosMin = min( _Bar->m_EditInPlace.m_CaretPos, _Bar->m_EditInPlace.m_SelectionStart );
        SdsEraseAt( _Bar->m_EditInPlace.m_String, PosMin, abs(_Bar->m_EditInPlace.m_CaretPos - _Bar->m_EditInPlace.m_SelectionStart) );
        _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos = PosMin;
        if( _Bar->m_EditInPlace.m_FirstChar>PosMin )
            _Bar->m_EditInPlace.m_FirstChar = PosMin;
        _Bar->m_EditInPlace.m_DesiredX = -1;
        return true;
    }
    else
        return false;
}


bool CTwBar_EditInPlaceMouseMove(CTwBar *_Bar, int _X, int _Y, bool _Select)
{
    if( !_Bar->m_EditInPlace.m_Active )
        return false;

    if( IsMultilineTextVar(&_Bar->m_EditInPlace.m_Var->m_Base) )
    {
        // The block spans several rows, so the Y gate covers all of them rather than the single
        // CharHeight-tall band the single-line case below tests.
        struct CTwMultilineVal *ML = &_Bar->m_EditInPlace.m_Var->m_Val.m_Multiline;
        int row_height_px = _Bar->m_Font->m_CharHeight+_Bar->m_LineSep;
        int BlockY0 = _Bar->m_PosY+_Bar->m_EditInPlace.m_Y;
        int BlockY1 = BlockY0+ML->m_NbLines*row_height_px;
        if( _Y<BlockY0 || _Y>=BlockY1 )
            return false;

        const CIntArray *Starts, *Ends;
        CTwBar_EditInPlaceMultilineWrap(_Bar, &Starts, &Ends);
        int StringLen = (int)sdslen(_Bar->m_EditInPlace.m_String);
        int LineIdx = ML->m_FirstTextLine + (_Y-BlockY0)/row_height_px;
        int RowStart, RowEnd;
        CTwBar_MultilineSourceRangeAt(Starts, Ends, StringLen, LineIdx, &RowStart, &RowEnd);
        int RowX = _Bar->m_PosX+_Bar->m_EditInPlace.m_X;

        _Bar->m_EditInPlace.m_CaretPos = CTwBar_MultilineOffsetForRowX(_Bar->m_Font, _Bar->m_EditInPlace.m_String, RowStart, RowEnd, _X-RowX);
        if( !_Select )
            _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
        _Bar->m_EditInPlace.m_DesiredX = -1;
        return true;
    }

    if ( _Y<_Bar->m_PosY+_Bar->m_EditInPlace.m_Y || _Y>_Bar->m_PosY+_Bar->m_EditInPlace.m_Y+_Bar->m_Font->m_CharHeight )
        return false;

    int i, CaretX = _Bar->m_PosX+_Bar->m_EditInPlace.m_X;
    for( i=_Bar->m_EditInPlace.m_FirstChar; i<(int)sdslen(_Bar->m_EditInPlace.m_String) && CaretX<_Bar->m_PosX+_Bar->m_EditInPlace.m_X+_Bar->m_EditInPlace.m_Width; ++i )
    {
        unsigned char u = _Bar->m_EditInPlace.m_String[i];
        int CharWidth = _Bar->m_Font->m_CharWidth[u];
        if( _X < CaretX + CharWidth / 2 )
            break;
        CaretX += CharWidth;
    }
    if( CaretX>=_Bar->m_PosX+_Bar->m_EditInPlace.m_X+_Bar->m_EditInPlace.m_Width )
        i = max(0, i-1);

    _Bar->m_EditInPlace.m_CaretPos = i;
    if( !_Select )
        _Bar->m_EditInPlace.m_SelectionStart = _Bar->m_EditInPlace.m_CaretPos;
    _Bar->m_EditInPlace.m_DesiredX = -1;
    return true;
}


bool CTwBar_EditInPlaceGetClipboard(CTwBar *_Bar, sds *_OutString)
{
    assert( _OutString!=NULL );
    *_OutString = sdscpy(*_OutString, _Bar->m_EditInPlace.m_Clipboard); // default implementation, used if
                                              // the system clipboard is empty
                                              // or no TwSetClipboardCallback is installed

    // Delegate to the callback installed via TwSetClipboardCallback (see
    // AntTweakBar.h and CTwMgr_GetClipboard) rather than AntTweakBar's own
    // hand-rolled Win32/NSPasteboard/X11-ICCCM clipboard code, or reaching
    // into a toolkit (e.g. GLFW3) directly - keeps the library itself
    // toolkit-agnostic, same rationale as TwSetCursorCallback.
    const char *ClipboardText = CTwMgr_GetClipboard();
    if( ClipboardText!=NULL )
        *_OutString = sdscpy(*_OutString, ClipboardText);

    return true;
}


bool CTwBar_EditInPlaceSetClipboard(CTwBar *_Bar, const char *_String)
{
    if( _String==NULL || strlen(_String)<=0 )
        return false;   // keep last clipboard
    _Bar->m_EditInPlace.m_Clipboard = sdscpy(_Bar->m_EditInPlace.m_Clipboard, _String); // default implementation

    CTwMgr_SetClipboard(_String);

    return true;
}


#if defined ANT_UNIX
int TW_CALL TwHandleX11SelectionRequest(void *_XEvent)
{
    // AntTweakBar no longer claims the X11 CLIPBOARD/PRIMARY selection
    // itself (see EditInPlaceSetClipboard, above - clipboard access is
    // delegated to whatever TwSetClipboardCallback installs, if anything),
    // so there is nothing left to answer here. Kept as a no-op (rather than
    // removed) since it's still a documented part of the public API
    // (AntTweakBar.h) for callers pumping X11 events through their own
    // event loop.
    (void)_XEvent;
    return 0;
}
#endif


//  ---------------------------------------------------------------------------
