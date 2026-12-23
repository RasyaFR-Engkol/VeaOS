#pragma once

#define CALLBACK VEAPI

#ifndef DEFINE_HANDLE
    #define DEFINE_HANDLE(x) typedef struct x##__ { int unused; } *x
#endif

/* =========================================================================
 * Module & Memory Handles
 * ========================================================================= */
DEFINE_HANDLE(HINSTANCE);
typedef HINSTANCE HMODULE;      /* Di Win32, HMODULE & HINSTANCE identik */
DEFINE_HANDLE(HGLOBAL);
DEFINE_HANDLE(HLOCAL);
DEFINE_HANDLE(HRSRC);

/* =========================================================================
 * USER Handles (Window, Menu, Input, WindowStation/Desktop)
 * ========================================================================= */
DEFINE_HANDLE(HWND);
DEFINE_HANDLE(HMENU);
DEFINE_HANDLE(HICON);
typedef HICON HCURSOR;          /* HCURSOR & HICON berbagi tipe dasar di Win32 */
DEFINE_HANDLE(HACCEL);
DEFINE_HANDLE(HHOOK);
DEFINE_HANDLE(HDWP);
DEFINE_HANDLE(HMONITOR);
DEFINE_HANDLE(HWINSTA);
DEFINE_HANDLE(HDESK);

/* =========================================================================
 * GDI Handles (veagdi)
 * ========================================================================= */
typedef PVOID HGDIOBJ;          /* Base handle untuk SelectObject / DeleteObject */

DEFINE_HANDLE(HDC);
DEFINE_HANDLE(HBITMAP);
DEFINE_HANDLE(HBRUSH);
DEFINE_HANDLE(HPEN);
DEFINE_HANDLE(HFONT);
DEFINE_HANDLE(HRGN);
DEFINE_HANDLE(HPALETTE);
DEFINE_HANDLE(HCOLORSPACE);
DEFINE_HANDLE(HMETAFILE);
DEFINE_HANDLE(HENHMETAFILE);
DEFINE_HANDLE(HDEV);
DEFINE_HANDLE(DHPDEV);

typedef LONG_PTR LRESULT, LSTATUS;
typedef ULONG_PTR WPARAM;
typedef LONG_PTR  LPARAM;
typedef LONG     HRESULT;
typedef INT BOOL;

typedef LRESULT (CALLBACK *WNDPROC)(
    HWND      hWnd,
    UINT     Msg,
    ULONG_PTR wParam,
    LONG_PTR  lParam
);

#define WA_INACTIVE             0

#define WM_NULL                 0x0000
#define WM_CREATE               0x0001
#define WM_DESTROY              0x0002
#define WM_MOVE                 0x0003
#define WM_SIZE                 0x0005
#define WM_ACTIVATE             0x0006
#define WM_SETFOCUS             0x0007
#define WM_KILLFOCUS            0x0008
#define WM_ENABLE               0x000A
#define WM_PAINT                0x000F
#define WM_CLOSE                0x0010
#define WM_QUIT                 0x0012
#define WM_ERASEBKGND           0x0014
#define WM_GETMINMAXINFO        0x0024
#define WM_SETTINGCHANGE        26
#define WM_CANCELMODE           31
#define WM_COPYDATA             74
#define WM_NCDESTROY            0x0082
#define WM_KEYDOWN              0x0100
#define WM_KEYUP                0x0101
#define WM_CHAR                 0x0102
#define WM_DEADCHAR             0x0103
#define WM_SYSKEYDOWN           0x0104
#define WM_SYSKEYUP             0x0105
#define WM_SYSCHAR              0x0106
#define WM_SYSDEADCHAR          0x0107
#define WM_SYSCOMMAND           0x0112
#define WM_KEYFIRST 256
#define WM_UNICHAR 0x0109
#define WM_KEYLAST WM_UNICHAR
#define WM_APP 0x8000
#define WM_SAS  0x03B0
#define WM_CTLCOLORMSGBOX 306
#define WM_CTLCOLOREDIT 307
#define WM_CTLCOLORLISTBOX 308
#define WM_CTLCOLORBTN 309
#define WM_CTLCOLORDLG 310
#define WM_CTLCOLORSCROLLBAR 311
#define WM_CTLCOLORSTATIC 312
#define MN_GETHMENU 481
#define WM_MOUSEFIRST 512
#define WM_TIMER 275
#define WM_DRAWITEM         0x002B
#define WM_GETDLGCODE       0x0087
#define WM_HSCROLL      0x0114
#define WM_VSCROLL      0x0115
#define WM_USER 0x0400
#define WM_CAPTURECHANGED 533
#define WM_SHELLHOOKMESSAGE         0xC001

#define WS_OVERLAPPED           0x00000000L
#define WS_EX_TOOLWINDOW        0x00000080L
#define WS_CLIPCHILDREN         0x02000000L
#define WS_CLIPSIBLINGS         0x04000000L
#define WS_POPUP                0x80000000L
#define WS_CHILD                0x40000000L
#define WS_THICKFRAME           0x00040000L
#define WS_VSCROLL              0x00200000L
#define WS_HSCROLL              0x00100000L
#define WS_VISIBLE              0x10000000L
#define WS_DISABLED             0x08000000L
#define WS_CAPTION              0x00C00000L
#define WS_BORDER               0x00800000L
#define WS_SYSMENU              0x00080000L
#define WS_OVERLAPPEDWINDOW     0x00CF0000L

#define CS_VREDRAW          0x0001
#define CS_HREDRAW          0x0002
#define CS_DBLCLKS          0x0008
#define CS_OWNDC            0x0020
#define CS_CLASSDC          0x0040
#define CS_PARENTDC         0x0080
#define CS_NOCLOSE          0x0200
#define CS_SAVEBITS         0x0800
#define CS_BYTEALIGNCLIENT  0x1000
#define CS_BYTEALIGNWINDOW  0x2000
#define CS_GLOBALCLASS      0x4000

typedef struct _WNDCLASS {
    ULONG     Style;
    WNDPROC   lpfnWndProc;
    LONG      cbClsExtra;
    LONG      cbWndExtra;
    HINSTANCE hInstance;
    HICON     hIcon;
    HCURSOR   hCursor;
    HBRUSH    hbrBackground;
    PCHAR     lpszMenuName;
    PCHAR     lpszClassName;
} WNDCLASS, *PWNDCLASS, *LPWNDCLASS;

typedef struct tagWNDCLASSEXA {
    UINT      cbSize;
    UINT      style;
    WNDPROC   lpfnWndProc;
    INT       cbClsExtra;
    INT       cbWndExtra;
    HINSTANCE hInstance;
    HICON     hIcon;
    HCURSOR   hCursor;
    HBRUSH    hbrBackground;
    PSTR    lpszMenuName;
    PSTR    lpszClassName;
    HICON     hIconSm;
} WNDCLASSEXA, *PWNDCLASSEXA, *NPWNDCLASSEXA, *LPWNDCLASSEXA;
typedef WNDCLASSEXA WNDCLASSEX, *PWNDCLASSEX, *NPWNDCLASSEX, *LPWNDCLASSEX;

#define USER_CALLBACK_WNDPROC   0

#define WNDPROC_FLAG_LPARAM_OFFSET  0x00000001
#define WNDPROC_MAX_FIXUPS          4

typedef struct _WNDPROC_CALLBACK_ARGS {
    PVOID     lpfnWndProc;              /* +0x00 */
    HWND      hWnd;                     /* +0x04 */
    ULONG     Msg;                      /* +0x08 */
    WPARAM    wParam;                   /* +0x0C */
    LPARAM    lParam;                   /* +0x10 (berisi offset dari awal Args jika flag aktif) */
    ULONG     Flags;                    /* +0x14 */
    ULONG     FixupCount;               /* +0x18 */
    ULONG     FixupOffsets[WNDPROC_MAX_FIXUPS]; /* +0x1C: offset field pointer di dalam payload */
} WNDPROC_CALLBACK_ARGS, *PWNDPROC_CALLBACK_ARGS;

typedef struct tagCREATESTRUCTA
{
    PVOID     lpCreateParams;
    HINSTANCE hInstance;
    HMENU     hMenu;
    HWND      hwndParent;
    INT       cy;
    INT       cx;
    INT       y;
    INT       x;
    LONG      style;
    PSTR    lpszName;
    PSTR    lpszClass;
    ULONG     dwExStyle;
} CREATESTRUCTA, *PCREATESTRUCTA, *LPCREATESTRUCTA;

/* Window Styles tambahan */
#define WS_CHILD            0x40000000L
#define WS_VISIBLE          0x10000000L
#define WS_DISABLED         0x08000000L
#define WS_BORDER           0x00800000L
#define WS_TABSTOP          0x00010000L
#define WS_EX_TOPMOST       0x00000008L
#define WS_EX_CLIENTEDGE    0x00000200L
#define WS_EX_TOOLWINDOW    0x00000080L
#define WS_EX_APPWINDOW     0x00040000L

/* Static (Label) Styles */
#define SS_LEFT             0x0000L
#define SS_CENTER           0x0001L
#define SS_RIGHT            0x0002L
#define SS_ICON             0x0003L
#define SS_BLACKRECT        0x0004L
#define SS_GRAYRECT         0x0005L
#define SS_WHITERECT        0x0006L
#define SS_BLACKFRAME       0x0007L
#define SS_GRAYFRAME        0x0008L
#define SS_WHITEFRAME       0x0009L
#define SS_USERITEM         0x000AL
#define SS_SIMPLE           0x000BL
#define SS_LEFTNOWORDWRAP   0x000CL
#define SS_OWNERDRAW        0x000DL
#define SS_REALSIZEIMAGE    0x0800L
#define SS_BITMAP           0x000EL
#define SS_ETCHEDHORZ       0x0010L
#define SS_ETCHEDVERT       0x0011L
#define SS_ETCHEDFRAME      0x0012L
#define SS_TYPEMASK         0x001FL
#define SS_NOPREFIX         0x0080L
#define SS_NOTIFY           0x0100L
#define SS_CENTERIMAGE      0x0200L
#define SS_SUNKEN           0x1000L

#define STN_CLICKED         0
#define STM_SETIMAGE        0x0172
#define STM_GETIMAGE        0x0173

/* Edit (TextBox) Styles */
#define ES_LEFT             0x0000L
#define ES_CENTER           0x0001L
#define ES_RIGHT            0x0002L
#define ES_PASSWORD         0x0020L
#define ES_AUTOHSCROLL      0x0080L
#define ES_READONLY         0x0800L

/* Button Styles & Notifications */
#define BS_PUSHBUTTON       0x00000000L
#define BS_DEFPUSHBUTTON    0x00000001L
#define BS_OWNERDRAW        0x0000000BL
#define BS_TYPEMASK         0x0000000FL
#define BS_ICON             0x00000040L
#define BS_BITMAP           0x00000080L
#define BS_CHECKBOX         0x00000002L
#define BS_AUTOCHECKBOX     0x00000003L
#define BS_3STATE           0x00000005L
#define BS_AUTO3STATE       0x00000006L
#define BS_LEFTTEXT         0x00000020L
#define BS_RIGHTBUTTON      BS_LEFTTEXT
#define BN_CLICKED          0

/* Messages & Helper Macros */
#define WM_COMMAND          0x0111
#define WM_SETTEXT          0x000C
#define WM_GETTEXT          0x000D
#define WM_GETTEXTLENGTH    0x000E
#define WM_LBUTTONDOWN      0x0201
#define WM_LBUTTONUP        0x0202

/* SW */
#define SW_HIDE             0
#define SW_SHOWNORMAL       1
#define SW_NORMAL           1
#define SW_SHOWMINIMIZED    2
#define SW_SHOWMAXIMIZED    3
#define SW_MAXIMIZE         3
#define SW_SHOW             5
#define SW_MINIMIZE         6
#define SW_RESTORE          9

/* SC */
#define SC_SIZE 0xF000
#define SC_MOVE 0xF010
#define SC_MINIMIZE 0xF020
#define SC_ICON 0xf020
#define SC_MAXIMIZE 0xF030
#define SC_ZOOM 0xF030
#define SC_NEXTWINDOW 0xF040
#define SC_PREVWINDOW 0xF050
#define SC_CLOSE 0xF060
#define SC_VSCROLL 0xF070
#define SC_HSCROLL 0xF080
#define SC_MOUSEMENU 0xF090
#define SC_KEYMENU 0xF100
#define SC_ARRANGE 0xF110
#define SC_RESTORE 0xF120
#define SC_TASKLIST 0xF130
#define SC_SCREENSAVE 0xF140
#define SC_HOTKEY 0xF150
#define SC_DEFAULT 0xF160
#define SC_MONITORPOWER 0xF170
#define SC_CONTEXTHELP 0xF180
#define SC_SEPARATOR 0xF00F

#define LOWORD(l)           ((USHORT)((ULONG_PTR)(l) & 0xFFFF))
#define HIWORD(l)           ((USHORT)(((ULONG_PTR)(l) >> 16) & 0xFFFF))
#define MAKEWORD(a,b)       ((WORD)(((BYTE)(a))|(((WORD)((BYTE)(b)))<<8)))
#define MAKELONG(a,b)       ((LONG)(((WORD)(a))|(((DWORD)((WORD)(b)))<<16)))
#define MAKEWPARAM(l, h)    ((WPARAM)(((USHORT)(l)) | ((ULONG)((USHORT)(h)) << 16)))
#define MAKELPARAM(l, h)      ((LPARAM)(DWORD)MAKELONG(l, h))
#define MAKELRESULT(l,h)    ((LRESULT)(DWORD)MAKELONG(l,h))

#ifndef MAKEINTRESOURCEA
#define MAKEINTRESOURCEA(i) ((PSTR)((ULONG_PTR)((USHORT)(i))))
#endif
#ifndef IDI_APPLICATION
#define IDI_APPLICATION      MAKEINTRESOURCEA(32512)
#define IDI_HAND             MAKEINTRESOURCEA(32513)
#define IDI_QUESTION         MAKEINTRESOURCEA(32514)
#define IDI_EXCLAMATION      MAKEINTRESOURCEA(32515)
#define IDI_ASTERISK         MAKEINTRESOURCEA(32516)
#define IDI_WINLOGO          MAKEINTRESOURCEA(32517)
#define IDI_SHIELD           MAKEINTRESOURCEA(32518)
#define IDI_ERROR            IDI_HAND
#define IDI_STOP             IDI_HAND
#define IDI_WARNING          IDI_EXCLAMATION
#define IDI_INFORMATION      IDI_ASTERISK
#endif

#define DI_MASK              0x0001
#define DI_IMAGE             0x0002
#define DI_NORMAL            (DI_MASK | DI_IMAGE)
#define DI_COMPAT            0x0004
#define DI_DEFAULTSIZE       0x0008
#define DI_NOMIRROR          0x0010

#ifndef IS_INTRESOURCE
#define IS_INTRESOURCE(r)   ((((ULONG_PTR)(r)) >> 16) == 0)
#endif

#define IDC_ARROW           MAKEINTRESOURCEA(32512)
#define IDC_IBEAM           MAKEINTRESOURCEA(32513)
#define IDC_WAIT            MAKEINTRESOURCEA(32514)
#define IDC_CROSS           MAKEINTRESOURCEA(32515)
#define IDC_UPARROW         MAKEINTRESOURCEA(32516)
#define IDC_SIZENWSE        MAKEINTRESOURCEA(32642)
#define IDC_SIZENESW        MAKEINTRESOURCEA(32643)
#define IDC_SIZEWE          MAKEINTRESOURCEA(32644)
#define IDC_SIZENS          MAKEINTRESOURCEA(32645)
#define IDC_SIZEALL         MAKEINTRESOURCEA(32646)
#define IDC_NO              MAKEINTRESOURCEA(32648)
#define IDC_HAND            MAKEINTRESOURCEA(32649)
#define IDC_APPSTARTING     MAKEINTRESOURCEA(32650)
#define IDC_HELP            MAKEINTRESOURCEA(32651)

#define MAX_THREAD_MESSAGES     4096

/* Wake bitmask standar Win32k */
#define QS_KEY              0x0001
#define QS_MOUSEMOVE        0x0002
#define QS_MOUSEBUTTON      0x0004
#define QS_POSTMESSAGE      0x0008
#define QS_TIMER            0x0010
#define QS_PAINT            0x0020
#define QS_SENDMESSAGE      0x0040
#define QS_HOTKEY           0x0080
#define QS_POSTQUIT         0x0100

#define QS_MOUSE            (QS_MOUSEMOVE | QS_MOUSEBUTTON)
#define QS_INPUT            (QS_MOUSE | QS_KEY)
#define QS_ALLEVENTS        (QS_INPUT | QS_POSTMESSAGE | QS_TIMER | QS_PAINT | QS_HOTKEY)
#define QS_ALLINPUT         (QS_ALLEVENTS | QS_SENDMESSAGE | QS_POSTQUIT)

#define PM_NOREMOVE 0
#define PM_REMOVE 1
#define PM_NOYIELD 2

#define DCX_WINDOW              0x00000001UL
#define DCX_CACHE               0x00000002UL
#define DCX_NORESETATTRS        0x00000004UL
#define DCX_CLIPCHILDREN        0x00000008UL
#define DCX_CLIPSIBLINGS        0x00000010UL
#define DCX_PARENTCLIP          0x00000020UL
#define DCX_EXCLUDERGN          0x00000040UL
#define DCX_INTERSECTRGN        0x00000080UL
#define DCX_EXCLUDEUPDATE       0x00000100UL
#define DCX_INTERSECTUPDATE     0x00000200UL
#define DCX_LOCKWINDOWUPDATE    0x00000400UL
#define DCX_USESTYLE            0x00010000UL
#define DCX_VALIDATE            0x00200000UL
#define DCX_INTERNAL_RELEASE    0x80000000UL

#define GW_HWNDFIRST        0
#define GW_HWNDLAST         1
#define GW_HWNDNEXT         2
#define GW_HWNDPREV         3
#define GW_OWNER            4
#define GW_CHILD            5
#define GW_ENABLEDPOPUP     6

#define HTNOWHERE           0
#define HTCLIENT            1
#define HTCAPTION           2
#define HTMENU              5
#define HTMINBUTTON         8
#define HTMAXBUTTON         9
#define HTCLOSE             20

#define WS_MAXIMIZEBOX      0x00010000L
#define WS_MINIMIZEBOX      0x00020000L
#define WS_MAXIMIZE         0x01000000L
#define WS_MINIMIZE         0x20000000L

/* GetSystemMetrics index */
#ifndef SM_CXSCREEN
#define SM_CXSCREEN         0
#define SM_CYSCREEN         1
#define SM_CXBORDER         5
#define SM_CYBORDER         6
#define SM_CYCAPTION        4
#define SM_CXFULLSCREEN     16
#define SM_CYFULLSCREEN     17
#endif

/* GetWindowLong / SetWindowLong index */
#ifndef GWL_WNDPROC
#define GWL_WNDPROC         (-4)
#define GWL_HINSTANCE       (-6)
#define GWL_HWNDPARENT      (-8)
#define GWL_STYLE           (-16)
#define GWL_EXSTYLE         (-20)
#define GWL_USERDATA        (-21)
#define GWL_ID              (-12)
#endif

/* GetClassLong / SetClassLong Indices */
#ifndef GCL_MENUNAME
#define GCL_MENUNAME        (-8)
#define GCL_HBRBACKGROUND   (-10)
#define GCL_HCURSOR         (-12)
#define GCL_HICON           (-14)
#define GCL_HMODULE         (-16)
#define GCL_CBWNDEXTRA      (-18)
#define GCL_CBCLSEXTRA      (-20)
#define GCL_WNDPROC         (-24)
#define GCL_STYLE           (-26)
#define GCW_ATOM            (-32)
#define GCL_HICONSM         (-34)
#endif

/* SetWindowPos flags & insert-after handles */
#ifndef SWP_NOSIZE
#define SWP_NOSIZE          0x0001
#define SWP_NOMOVE          0x0002
#define SWP_NOZORDER        0x0004
#define SWP_NOREDRAW        0x0008
#define SWP_NOACTIVATE      0x0010
#define SWP_FRAMECHANGED    0x0020
#define SWP_SHOWWINDOW      0x0040
#define SWP_HIDEWINDOW      0x0080
#define SWP_NOCOPYBITS      0x0100
#define SWP_NOOWNERZORDER   0x0200
#define SWP_NOSENDCHANGING  0x0400
#endif

#ifndef HWND_TOP
#define HWND_TOP            ((HWND)0)
#define HWND_BOTTOM         ((HWND)1)
#define HWND_TOPMOST        ((HWND)-1)
#define HWND_NOTOPMOST      ((HWND)-2)
#endif

#define SIZE_RESTORED       0
#define SIZE_MINIMIZED      1
#define SIZE_MAXIMIZED      2

/* Brush Styles */
#define BS_SOLID                0
#define BS_NULL                 1
#define BS_HOLLOW               BS_NULL

/* Pen Styles */
#define PS_SOLID                0
#define PS_DASH                 1
#define PS_DOT                  2
#define PS_NULL                 5

/* Stock Objects (Win32 Standard) */
#define WHITE_BRUSH             0
#define LTGRAY_BRUSH            1
#define GRAY_BRUSH              2
#define DKGRAY_BRUSH            3
#define BLACK_BRUSH             4
#define NULL_BRUSH              5
#define HOLLOW_BRUSH            NULL_BRUSH
#define WHITE_PEN               6
#define BLACK_PEN               7
#define NULL_PEN                8
#define STOCK_OBJECT_MAX        9

/* System Color Indices (untuk (HBRUSH)(COLOR_* + 1)) */
#define COLOR_SCROLLBAR         0
#define COLOR_BACKGROUND        1
#define COLOR_ACTIVECAPTION     2
#define COLOR_INACTIVECAPTION   3
#define COLOR_MENU              4
#define COLOR_WINDOW            5
#define COLOR_WINDOWFRAME       6
#define COLOR_MENUTEXT          7
#define COLOR_WINDOWTEXT        8
#define COLOR_CAPTIONTEXT       9
#define COLOR_ACTIVEBORDER      10
#define COLOR_INACTIVEBORDER    11
#define COLOR_APPWORKSPACE      12
#define COLOR_HIGHLIGHT         13
#define COLOR_HIGHLIGHTTEXT     14
#define COLOR_BTNFACE           15
#define COLOR_BTNSHADOW         16
#define COLOR_GRAYTEXT          17
#define COLOR_BTNTEXT           18
#define COLOR_BTNHIGHLIGHT      20
#define COLOR_3DFACE            COLOR_BTNFACE
#define COLOR_DESKTOP           COLOR_BACKGROUND

#define FR_PRIVATE  0x10
#define FR_NOT_ENUM 0x20

#define FW_DONTCARE	0
#define FW_THIN	100
#define FW_EXTRALIGHT	200
#define FW_ULTRALIGHT	FW_EXTRALIGHT
#define FW_LIGHT	300
#define FW_NORMAL	400
#define FW_REGULAR	400
#define FW_MEDIUM	500
#define FW_SEMIBOLD	600
#define FW_DEMIBOLD	FW_SEMIBOLD
#define FW_BOLD	700
#define FW_EXTRABOLD	800
#define FW_ULTRABOLD	FW_EXTRABOLD
#define FW_HEAVY	900
#define FW_BLACK	FW_HEAVY

/* Non-Client & Size/Move Messages */
#define WM_SETREDRAW            0x000B
#define WM_SETCURSOR            0x0020
#define WM_NCCREATE             0x0081
#define WM_NCDESTROY            0x0082
#define WM_NCCALCSIZE           0x0083
#define WM_NCHITTEST            0x0084
#define WM_NCPAINT              0x0085
#define WM_NCACTIVATE           0x0086
#define WM_NCMOUSEMOVE          0x00A0
#define WM_NCLBUTTONDOWN        0x00A1
#define WM_NCLBUTTONUP          0x00A2
#define WM_NCRBUTTONDOWN        0x00A4
#define WM_NCRBUTTONUP          0x00A5
#define WM_NCMBUTTONDOWN        0x00A7
#define WM_NCMBUTTONUP          0x00A8
#define WM_SIZING               0x0214
#define WM_MOVING               0x0216
#define WM_ENTERSIZEMOVE        0x0231
#define WM_EXITSIZEMOVE         0x0232

/* WM_NCHITTEST Return Codes */
#define HTERROR             (-2)
#define HTTRANSPARENT       (-1)
#define HTNOWHERE           0
#define HTCLIENT            1
#define HTCAPTION           2
#define HTSYSMENU           3
#define HTGROWBOX           4
#define HTSIZE              HTGROWBOX
#define HTMENU              5
#define HTHSCROLL           6
#define HTVSCROLL           7
#define HTMINBUTTON         8
#define HTREDUCE            HTMINBUTTON
#define HTMAXBUTTON         9
#define HTZOOM              HTMAXBUTTON
#define HTLEFT              10
#define HTRIGHT             11
#define HTTOP               12
#define HTTOPLEFT           13
#define HTTOPRIGHT          14
#define HTBOTTOM            15
#define HTBOTTOMLEFT        16
#define HTBOTTOMRIGHT       17
#define HTBORDER            18

#define CAPTION_BTN_NONE    0
#define CAPTION_BTN_MIN     1
#define CAPTION_BTN_MAX     2
#define CAPTION_BTN_CLOSE   3

#define CAPTION_STATE_NORMAL   0
#define CAPTION_STATE_HOVER    1
#define CAPTION_STATE_PRESSED  2

/* Owner-Draw Control Types */
#define ODT_MENU            1
#define ODT_LISTBOX         2
#define ODT_COMBOBOX        3
#define ODT_BUTTON          4
#define ODT_STATIC          5

/* Owner-Draw Actions */
#define ODA_DRAWENTIRE      0x0001
#define ODA_SELECT          0x0002
#define ODA_FOCUS           0x0004

/* Owner-Draw States */
#define ODS_SELECTED        0x0001
#define ODS_GRAYED          0x0002
#define ODS_DISABLED        0x0004
#define ODS_CHECKED         0x0008
#define ODS_FOCUS           0x0010
#define ODS_DEFAULT         0x0020
#define ODS_HOTLIGHT        0x0040
#define ODS_COMBOBOXEDIT    0x1000

typedef struct tagRECT {
    LONG left;
    LONG top;
    LONG right;
    LONG bottom;
} RECT, *PRECT, *NPRECT, *LPRECT;

typedef struct tagDRAWITEMSTRUCT {
    UINT      CtlType;
    UINT      CtlID;
    UINT      itemID;
    UINT      itemAction;
    UINT      itemState;
    HWND      hwndItem;
    HDC       hDC;
    RECT      rcItem;
    ULONG_PTR itemData;
} DRAWITEMSTRUCT, *PDRAWITEMSTRUCT, *LPDRAWITEMSTRUCT;

/* WParam for  */
#define HSHELL_WINDOWCREATED        1
#define HSHELL_WINDOWDESTROYED      2
#define HSHELL_ACTIVATESHELLWINDOW  3
#define HSHELL_WINDOWACTIVATED      4
#define HSHELL_GETMINRECT           5
#define HSHELL_REDRAW               6
#define HSHELL_TASKMAN              7
#define HSHELL_LANGUAGE             8

/* -----------------------------------------------------------------------
 * Process Creation Flags (dwCreationFlags)
 * --------------------------------------------------------------------- */
#define DEBUG_PROCESS                     0x00000001
#define DEBUG_ONLY_THIS_PROCESS           0x00000002
#define CREATE_SUSPENDED                  0x00000004
#define DETACHED_PROCESS                  0x00000008
#define CREATE_NEW_CONSOLE                0x00000010
#define NORMAL_PRIORITY_CLASS             0x00000020
#define IDLE_PRIORITY_CLASS               0x00000040
#define HIGH_PRIORITY_CLASS               0x00000080
#define REALTIME_PRIORITY_CLASS           0x00000100
#define CREATE_NEW_PROCESS_GROUP          0x00000200
#define CREATE_UNICODE_ENVIRONMENT        0x00000400
#define CREATE_SEPARATE_WOW_VDM           0x00000800
#define CREATE_SHARED_WOW_VDM             0x00001000
#define CREATE_FORCEDOS                   0x00002000
#define BELOW_NORMAL_PRIORITY_CLASS       0x00004000
#define ABOVE_NORMAL_PRIORITY_CLASS       0x00008000
#define CREATE_BREAKAWAY_FROM_JOB         0x01000000
#define CREATE_PRESERVE_CODE_AUTHZ_LEVEL  0x02000000
#define CREATE_DEFAULT_ERROR_MODE         0x04000000
#define CREATE_NO_WINDOW                  0x08000000

/* -----------------------------------------------------------------------
 * Startup Info Flags (STARTUPINFOA.dwFlags)
 * --------------------------------------------------------------------- */
#define STARTF_USESHOWWINDOW              0x00000001
#define STARTF_USESIZE                    0x00000002
#define STARTF_USEPOSITION                0x00000004
#define STARTF_USECOUNTCHARS              0x00000008
#define STARTF_USEFILLATTRIBUTE           0x00000010
#define STARTF_RUNFULLSCREEN              0x00000020
#define STARTF_FORCEONFEEDBACK            0x00000040
#define STARTF_FORCEOFFFEEDBACK           0x00000080
#define STARTF_USESTDHANDLES              0x00000100
#define STARTF_USEHOTKEY                  0x00000200

typedef struct _PROCESS_INFORMATION {
    HANDLE hProcess;
    HANDLE hThread;
    DWORD dwProcessId;
    DWORD dwThreadId;
} PROCESS_INFORMATION, *PPROCESS_INFORMATION, *LPPROCESS_INFORMATION;

typedef struct _STARTUPINFOA {
    DWORD cb;
    PSTR lpReserved;
    PSTR lpDesktop;
    PSTR lpTitle;
    DWORD dwX;
    DWORD dwY;
    DWORD dwXSize;
    DWORD dwYSize;
    DWORD dwXCountChars;
    DWORD dwYCountChars;
    DWORD dwFillAttribute;
    DWORD dwFlags;
    WORD wShowWindow;
    WORD cbReserved2;
    PBYTE lpReserved2;
    HANDLE hStdInput;
    HANDLE hStdOutput;
    HANDLE hStdError;
} STARTUPINFOA, *PSTARTUPINFOA, *LPSTARTUPINFOA;

typedef struct tagCOPYDATASTRUCT {
  ULONG_PTR dwData;
  DWORD cbData;
  PVOID lpData;
} COPYDATASTRUCT,*PCOPYDATASTRUCT;

typedef struct _FILETIME {
    ULONG dwLowDateTime;
    ULONG dwHighDateTime;
} FILETIME, *PFILETIME, *LPFILETIME;

typedef struct _SYSTEMTIME {
    USHORT wYear;
    USHORT wMonth;
    USHORT wDayOfWeek;
    USHORT wDay;
    USHORT wHour;
    USHORT wMinute;
    USHORT wSecond;
    USHORT wMilliseconds;
} SYSTEMTIME, *PSYSTEMTIME, *LPSYSTEMTIME;

#define HWND_BROADCAST (HWND)(ULONG_PTR)0xFFFF

#define WM_WINDOWPOSCHANGING    0x0046
#define WM_WINDOWPOSCHANGED     0x0047

typedef struct tagWINDOWPOS {
    HWND hwnd;
    HWND hwndInsertAfter;
    int  x;
    int  y;
    int  cx;
    int  cy;
    UINT flags;
} WINDOWPOS, *LPWINDOWPOS, *PWINDOWPOS;

typedef struct tagPOINT
{
    LONG x;
    LONG y;
} POINT, *PPOINT, *LPPOINT;

typedef struct tagMINMAXINFO {
    POINT ptReserved;
    POINT ptMaxSize;
    POINT ptMaxPosition;
    POINT ptMinTrackSize;
    POINT ptMaxTrackSize;
} MINMAXINFO, *PMINMAXINFO, *LPMINMAXINFO;

#define WS_EX_NOACTIVATE    0x08000000L

/* Wallpaper Style Constants */
#define WPSTYLE_CENTER              0
#define WPSTYLE_TILE                1
#define WPSTYLE_STRETCH             2

/* SystemParametersInfo Flags (fWinIni) */
#define SPIF_UPDATEINIFILE          0x0001
#define SPIF_SENDCHANGE             0x0002
#define SPIF_SENDWININICHANGE       SPIF_SENDCHANGE

/* SystemParametersInfo Actions (uiAction) */
#define SPI_GETBEEP                 0x0001
#define SPI_SETBEEP                 0x0002
#define SPI_GETMOUSE                0x0003
#define SPI_SETMOUSE                0x0004
#define SPI_GETBORDER               0x0005
#define SPI_SETBORDER               0x0006
#define SPI_GETKEYBOARDSPEED        0x000A
#define SPI_SETKEYBOARDSPEED        0x000B
#define SPI_GETSCREENSAVETIMEOUT    0x000E
#define SPI_SETSCREENSAVETIMEOUT    0x000F
#define SPI_GETSCREENSAVEACTIVE     0x0010
#define SPI_SETSCREENSAVEACTIVE     0x0011
#define SPI_SETDESKWALLPAPER        0x0014
#define SPI_SETDESKPATTERN          0x0015
#define SPI_GETKEYBOARDDELAY        0x0016
#define SPI_SETKEYBOARDDELAY        0x0017
#define SPI_SETDOUBLECLKWIDTH       0x001D
#define SPI_SETDOUBLECLKHEIGHT      0x001E
#define SPI_GETDOUBLECLKTIME        0x001F
#define SPI_SETDOUBLECLKTIME        0x0020
#define SPI_SETMOUSEBUTTONSWAP      0x0021
#define SPI_GETDRAGFULLWINDOWS      0x0026
#define SPI_SETDRAGFULLWINDOWS      0x0027
#define SPI_GETNONCLIENTMETRICS     0x0029
#define SPI_SETNONCLIENTMETRICS     0x002A
#define SPI_GETICONMETRICS          0x002D
#define SPI_SETICONMETRICS          0x002E
#define SPI_SETWORKAREA             0x002F
#define SPI_GETWORKAREA             0x0030
#define SPI_GETFONTSMOOTHING        0x004A
#define SPI_SETFONTSMOOTHING        0x004B
#define SPI_GETWHEELSCROLLLINES     0x0068
#define SPI_SETWHEELSCROLLLINES     0x0069
#define SPI_GETMOUSESPEED           0x0070
#define SPI_SETMOUSESPEED           0x0071
#define SPI_GETDESKWALLPAPER        0x0073
#define SPI_GETFLATMENU             0x1022
#define SPI_SETFLATMENU             0x1023
#define SPI_GETDROPSHADOW           0x1024
#define SPI_SETDROPSHADOW           0x1025
#define SPI_GETCARETWIDTH           0x2006
#define SPI_SETCARETWIDTH           0x2007

#define VEAPI_SYS_COLOR_COUNT       31

#define MAX_PATH 255

#define CREATE_NEW	1
#define CREATE_ALWAYS	2
#define OPEN_EXISTING	3
#define OPEN_ALWAYS	4
#define TRUNCATE_EXISTING	5

#define INVALID_HANDLE_VALUE (HANDLE)(-1)
#define INVALID_FILE_SIZE 0xFFFFFFFF
#define INVALID_FILE_ATTRIBUTES    ((DWORD)-1)

typedef struct _OVERLAPPED
{
    ULONG_PTR Internal;
    ULONG_PTR InternalHigh;
    union
    {
        struct
        {
            DWORD Offset;
            DWORD OffsetHigh;
        } DUMMYSTRUCTNAME;
        PVOID Pointer;
    };
    HANDLE hEvent;
} OVERLAPPED, *POVERLAPPED, *LPOVERLAPPED;

#define IMAGE_BITMAP	0
#define IMAGE_ICON	1
#define IMAGE_CURSOR	2
#define IMAGE_ENHMETAFILE	3
#define LR_DEFAULTCOLOR 0
#define LR_MONOCHROME 1
#define LR_COLOR 2
#define LR_COPYRETURNORG 4
#define LR_COPYDELETEORG 8
#define LR_LOADFROMFILE 16
#define LR_LOADTRANSPARENT 32
#define LR_DEFAULTSIZE 64
#define LR_LOADREALSIZE 128
#define LR_VGACOLOR 128
#define LR_LOADMAP3DCOLORS 4096
#define LR_CREATEDIBSECTION 8192
#define LR_COPYFROMRESOURCE 0x4000
#define LR_SHARED 32768

typedef struct tagBITMAP {
	LONG	bmType;
	LONG	bmWidth;
	LONG	bmHeight;
	LONG	bmWidthBytes;
	WORD	bmPlanes;
	WORD	bmBitsPixel;
	PVOID	bmBits;
} BITMAP,*PBITMAP,*LPBITMAP;

#define LF_FACESIZE             32

typedef struct _LOGFONTA {
    LONG lfHeight;
    LONG lfWidth;
    LONG lfEscapement;
    LONG lfOrientation;
    LONG lfWeight;
    BYTE lfItalic;
    BYTE lfUnderline;
    BYTE lfStrikeOut;
    BYTE lfCharSet;
    BYTE lfOutPrecision;
    BYTE lfClipPrecision;
    BYTE lfQuality;
    BYTE lfPitchAndFamily;
    CHAR lfFaceName[LF_FACESIZE];
} LOGFONTA, *PLOGFONTA, *LPLOGFONTA;

#define WAIT_OBJECT_0 0
#define WAIT_ABANDONED_0 128
#define WAIT_TIMEOUT 258
#define WAIT_ABANDONED 128
#define WAIT_FAILED ((DWORD)0xFFFFFFFF)

#define INFINITE	0xFFFFFFFF

#define HKEY_CLASSES_ROOT        ((HKEY)(ULONG_PTR)0x80000000)
#define HKEY_CURRENT_USER        ((HKEY)(ULONG_PTR)0x80000001)
#define HKEY_LOCAL_MACHINE       ((HKEY)(ULONG_PTR)0x80000002)
#define HKEY_USERS               ((HKEY)(ULONG_PTR)0x80000003)

#define IS_PREDEFINED_HKEY(h)    (((ULONG_PTR)(h) & 0xF0000000) == 0x80000000)

typedef ULONG ACCESS_MASK;
typedef ACCESS_MASK REGSAM;

#define SERVICE_WIN32_OWN_PROCESS   0x00000010
#define SERVICE_AUTO_START          0x00000002

#define SERVICE_STOPPED             0x00000001
#define SERVICE_START_PENDING       0x00000002
#define SERVICE_RUNNING             0x00000004
#define SERVICE_STOP_PENDING        0x00000008

#define EN_CHANGE 0x0300

#define EM_GETSEL       0x00B0
#define EM_SETSEL       0x00B1
#define EM_REPLACESEL   0x00C2



//
// BM 
//

#define BM_GETCHECK         0x00F0
#define BM_SETCHECK         0x00F1
#define BM_GETSTATE         0x00F2
#define BM_SETSTATE         0x00F3
#define BM_SETSTYLE         0x00F4
#define BM_CLICK            0x00F5
#define BM_GETIMAGE         0x00F6
#define BM_SETIMAGE         0x00F7

// 
// BST
//

#define BST_UNCHECKED       0x0000
#define BST_CHECKED         0x0001
#define BST_INDETERMINATE   0x0002
#define BST_PUSHED          0x0004
#define BST_FOCUS           0x0008

#define WC_DIALOG           "#32770"
#define WC_MENU             "#32768"

/* Dialog Messages & Styles */
#define DM_GETDEFID         (WM_USER + 0)
#define DM_SETDEFID         (WM_USER + 1)
#define DC_HASDEFID         0x534B

#define DS_ABSALIGN         0x01L
#define DS_SYSMODAL         0x02L
#define DS_3DLOOK           0x04L
#define DS_FIXEDSYS         0x08L
#define DS_NOFAILCREATE     0x10L
#define DS_LOCALEDIT        0x20L
#define DS_SETFONT          0x40L
#define DS_MODALFRAME       0x80L
#define DS_NOIDLEMSG        0x100L
#define DS_SETFOREGROUND    0x200L
#define DS_CONTROL          0x400L
#define DS_CENTER           0x800L
#define DS_CENTERMOUSE      0x1000L
#define DS_CONTEXTHELP      0x2000L

/* DWL_* offsets  */
#define DWL_MSGRESULT       0
#define DWL_DLGPROC         4
#define DWL_USER            8

typedef INT_PTR (CALLBACK *DLGPROC)(HWND hDlg, UINT Msg, WPARAM wParam, LPARAM lParam);

#pragma pack(push, 2)
typedef struct _DLGTEMPLATE
{
    DWORD style;
    DWORD dwExtendedStyle;
    WORD  cdit;     /* Jumlah child control (item) */
    short x;
    short y;
    short cx;
    short cy;
} DLGTEMPLATE, *LPDLGTEMPLATE;
typedef const DLGTEMPLATE *LPCDLGTEMPLATE;

typedef struct _DLGITEMTEMPLATE
{
    DWORD style;
    DWORD dwExtendedStyle;
    short x;
    short y;
    short cx;
    short cy;
    WORD  id;
} DLGITEMTEMPLATE, *LPDLGITEMTEMPLATE;
typedef const DLGITEMTEMPLATE *LPCDLGITEMTEMPLATE;
#pragma pack(pop)

#define WM_NEXTDLGCTL       0x0028
#define WM_INITDIALOG       0x0110

#define DM_GETDEFID         (WM_USER + 0)
#define DM_SETDEFID         (WM_USER + 1)
#define DM_REPOSITION       (WM_USER + 2)
#define DC_HASDEFID         0x534B

#define VEA_SHORTCUT_MAGIC          0x54534556  /* "VEST" (Vea Shortcut) */
#define VEA_SHORTCUT_VERSION_1      0x00010000  /* v1.0 */

/* Target Subsystem / Tipe Eksekusi */
#define VS_SUBSYSTEM_NATIVE         0   /* Native VeaOS ELF */
#define VS_SUBSYSTEM_WIN32          1   /* Win32-compat ANSI App */
#define VS_SUBSYSTEM_LINUX          2   /* liblinux.so ELF */
#define VS_SUBSYSTEM_SHELL_OPEN     3   /* Buka dokumen/folder pakai default handler */

/* Tag untuk VS_EXTENSION (bisa ditambah terus di masa depan) */
#define VS_EXT_TAG_NONE             0x0000
#define VS_EXT_TAG_ICON             0x0001  /* Custom path ikon & index */
#define VS_EXT_TAG_HOTKEY           0x0002  /* Global shortcut key */
#define VS_EXT_TAG_ENV_OVERRIDE     0x0003  /* Custom env vars khusus app ini */
#define VS_EXT_TAG_SECURITY         0x0004  /* Run as Administrator / RID tertentu */

typedef struct _VS_EXTENSION
{
    USHORT Tag;         /* Jenis ekstensi (VS_EXT_TAG_*) */
    USHORT Flags;       /* Flag khusus ekstensi ini (0 jika tidak ada) */
    ULONG  Size;        /* Ukuran total blok ini DALAM BYTE (termasuk header VS_EXTENSION) */
    /* Data payload menyusul tepat setelah field Size (Size - sizeof(VS_EXTENSION) byte) */
} VS_EXTENSION, *PVS_EXTENSION;

typedef struct _VS_EXT_ICON_DATA
{
    VS_EXTENSION Header;            /* Tag = VS_EXT_TAG_ICON, Size = sizeof(VS_EXT_ICON_DATA) */
    INT          IconIndex;
    CHAR         IconPath[MAX_PATH];
} VS_EXT_ICON_DATA, *PVS_EXT_ICON_DATA;

typedef struct _VEA_SHORTCUT
{
    ULONG  Magic;                   /* Wajib VEA_SHORTCUT_MAGIC ("VEST") */
    ULONG  Version;                 /* Versi format (VEA_SHORTCUT_VERSION_1) */
    USHORT HeaderSize;              /* sizeof(VEA_SHORTCUT) untuk validasi versi */
    USHORT Subsystem;               /* VS_SUBSYSTEM_* */
    ULONG  ShowCommand;             /* SW_SHOWNORMAL (1), SW_SHOWMAXIMIZED (3), dll */
    ULONG  Flags;                   /* Bitmask opsi dasar */

    CHAR   DisplayName[64];         /* Nama yang tampil di Start Menu / Desktop */
    CHAR   TargetPath[MAX_PATH];    /* Misal: "D1P1:\\VeaOS\\explorer.elf" */
    CHAR   WorkingDir[MAX_PATH];    /* Misal: "D1P1:\\VeaOS" */
    CHAR   Arguments[192];          /* Argumen CLI opsional */

    ULONG  ExtensionOffset;         /* Offset dari awal file ke VS_EXTENSION pertama (0 = tidak ada) */
    ULONG  ExtensionCount;          /* Jumlah blok VS_EXTENSION yang menyusul */
} VEA_SHORTCUT, *PVEA_SHORTCUT;

#define INVALID_SET_FILE_POINTER ((ULONG)-1)

#define FILE_BEGIN	0
#define FILE_CURRENT	1
#define FILE_END	2

typedef struct _WIN32_FIND_DATA
{
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD dwReserved0;
    DWORD dwReserved1;
    CHAR cFileName[MAX_PATH];
    CHAR cAlternateFileName[14];
} WIN32_FIND_DATA, *PWIN32_FIND_DATA, *LPWIN32_FIND_DATA,
  WIN32_FIND_DATAA, *PWIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;

#define FILE_FLAG_WRITE_THROUGH                 0x80000000
#define FILE_FLAG_OVERLAPPED                    0x40000000
#define FILE_FLAG_NO_BUFFERING                  0x20000000
#define FILE_FLAG_RANDOM_ACCESS                 0x10000000
#define FILE_FLAG_SEQUENTIAL_SCAN               0x08000000
#define FILE_FLAG_DELETE_ON_CLOSE               0x04000000
#define FILE_FLAG_BACKUP_SEMANTICS              0x02000000
#define FILE_FLAG_POSIX_SEMANTICS               0x01000000
#define FILE_FLAG_OPEN_REPARSE_POINT            0x00200000
#define FILE_FLAG_OPEN_NO_RECALL                0x00100000

#define MF_STRING       0x00000000L
#define MF_UNCHECKED    0x00000000L
#define MF_GRAYED       0x00000001L
#define MF_DISABLED     0x00000002L
#define MF_CHECKED      0x00000008L
#define MF_POPUP        0x00000010L
#define MF_MENUBREAK    0x00000040L
#define MF_OWNERDRAW    0x00000100L
#define MF_SEPARATOR    0x00000800L

#define MF_BYPOSITION   0x00000400L
#define MF_BYCOMMAND    0x00000000L

typedef struct _MENU_ITEM
{
    ULONG           Flags;          /* MF_STRING, MF_SEPARATOR, MF_GRAYED, MF_CHECKED, MF_POPUP */
    UINT_PTR        Id;             /* Command ID (wParam di WM_COMMAND) atau nilai HMENU kalau MF_POPUP */
    HMENU           hSubMenu;       /* Handle submenu kalau Flags & MF_POPUP, NULL kalau item biasa */
    PSTR            Text;           /* String label item (dialokasikan via WND_POOL_ALLOC, NULL kalau separator) */
    ULONG           TextLen;        /* Panjang karakter Text (tanpa '\0') */
    HICON           hIcon;          /* Opsional: ikon kecil 16x16 di sebelah kiri teks (biar sinkron sama HICON!) */
    ULONG_PTR       ItemData;       /* Custom user data (dwItemData) */
    RECT            ItemRect;       /* Koordinat hasil kalkulasi layout (dipakai saat paint & hit-test mouse) */
} MENU_ITEM, *PMENU_ITEM;

/* TrackPopupMenu Flags */
#define TPM_LEFTBUTTON      0x0000L
#define TPM_RIGHTBUTTON     0x0002L
#define TPM_LEFTALIGN       0x0000L
#define TPM_CENTERALIGN     0x0004L
#define TPM_RIGHTALIGN      0x0008L
#define TPM_TOPALIGN        0x0000L
#define TPM_VCENTERALIGN    0x0010L
#define TPM_BOTTOMALIGN     0x0020L
#define TPM_HORIZONTAL      0x0000L
#define TPM_VERTICAL        0x0040L
#define TPM_NONOTIFY        0x0080L
#define TPM_RETURNCMD       0x0100L

/* Scrollbar Styles */
#define SBS_HORZ                    0x0000L
#define SBS_VERT                    0x0001L
#define SBS_TOPALIGN                0x0002L
#define SBS_LEFTALIGN               0x0002L
#define SBS_BOTTOMALIGN             0x0004L
#define SBS_RIGHTALIGN              0x0004L
#define SBS_SIZEBOXTOPLEFTALIGN     0x0002L
#define SBS_SIZEBOXBOTTOMRIGHTALIGN 0x0004L
#define SBS_SIZEBOX                 0x0008L
#define SBS_SIZEGRIP                0x0010L

/* Scrollbar Constants */
#define SB_HORZ             0
#define SB_VERT             1
#define SB_CTL              2
#define SB_BOTH             3

/* Scrollbar Commands (wParam LOWORD di WM_HSCROLL / WM_VSCROLL) */
#define SB_LINEUP           0
#define SB_LINELEFT         0
#define SB_LINEDOWN         1
#define SB_LINERIGHT        1
#define SB_PAGEUP           2
#define SB_PAGELEFT         2
#define SB_PAGEDOWN         3
#define SB_PAGERIGHT        3
#define SB_THUMBPOSITION    4
#define SB_THUMBTRACK       5
#define SB_TOP              6
#define SB_LEFT             6
#define SB_BOTTOM           7
#define SB_RIGHT            7
#define SB_ENDSCROLL        8

/* Scrollbar Messages */
#define SBM_SETPOS          0x00E0
#define SBM_GETPOS          0x00E1
#define SBM_SETRANGE        0x00E2
#define SBM_SETRANGEREDRAW  0x00E6
#define SBM_GETRANGE        0x00E3
#define SBM_ENABLE_ARROWS   0x00E4
#define SBM_SETSCROLLINFO   0x00E9
#define SBM_GETSCROLLINFO   0x00EA

/* SCROLLINFO fMask */
#define SIF_RANGE           0x0001
#define SIF_PAGE            0x0002
#define SIF_POS             0x0004
#define SIF_DISABLENOSCROLL 0x0008
#define SIF_TRACKPOS        0x0010
#define SIF_ALL             (SIF_RANGE | SIF_PAGE | SIF_POS | SIF_TRACKPOS)

/* EnableScrollBar flags */
#define ESB_ENABLE_BOTH     0x0000
#define ESB_DISABLE_BOTH    0x0003
#define ESB_DISABLE_LEFT    0x0001
#define ESB_DISABLE_RIGHT   0x0002
#define ESB_DISABLE_UP      0x0001
#define ESB_DISABLE_DOWN    0x0002

typedef struct tagSCROLLINFO
{
    UINT cbSize;
    UINT fMask;
    int  nMin;
    int  nMax;
    UINT nPage;
    int  nPos;
    int  nTrackPos;
} SCROLLINFO, *LPSCROLLINFO;
typedef const SCROLLINFO *LPCSCROLLINFO;

#define WHEEL_DELTA             120
#define GET_WHEEL_DELTA_WPARAM(wp)  ((SHORT)HIWORD(wp))
#define GET_KEYSTATE_WPARAM(wp)     (LOWORD(wp))

#define SB_HORZ                     0
#define SB_VERT                     1
#define SB_CTL                      2
#define SB_BOTH                     3

#define SIF_RANGE                   0x0001
#define SIF_PAGE                    0x0002
#define SIF_POS                     0x0004
#define SIF_DISABLENOSCROLL         0x0008
#define SIF_TRACKPOS                0x0010
#define SIF_ALL                     (SIF_RANGE | SIF_PAGE | SIF_POS | SIF_TRACKPOS)

#define ESB_ENABLE_BOTH             0x0000
#define ESB_DISABLE_LTUP            0x0001
#define ESB_DISABLE_RTDN            0x0002
#define ESB_DISABLE_BOTH            0x0003
#define ESB_DISABLE_LEFT            0x0001
#define ESB_DISABLE_RIGHT           0x0002
#define ESB_DISABLE_UP              0x0001
#define ESB_DISABLE_DOWN            0x0002

typedef struct tagSCROLLINFO {
    UINT cbSize;
    UINT fMask;
    int  nMin;
    int  nMax;
    UINT nPage;
    int  nPos;
    int  nTrackPos;
} SCROLLINFO, *LPSCROLLINFO;
typedef const SCROLLINFO *LPCSCROLLINFO;

#define WND_SCROLLBAR_SIZE 16

/* ===== Window class ===== */
#define WC_LISTBOXA             "LISTBOX"
#define LB_CTLCODE              0L

/* ===== Return values ===== */
#define LB_OKAY                 0
#define LB_ERR                  (-1)
#define LB_ERRSPACE             (-2)

/* ===== Notification codes (WM_COMMAND, HIWORD(wParam)) ===== */
#define LBN_ERRSPACE            (-2)
#define LBN_SELCHANGE           1
#define LBN_DBLCLK              2
#define LBN_SELCANCEL           3
#define LBN_SETFOCUS            4
#define LBN_KILLFOCUS           5

/* ===== Listbox styles ===== */
#define LBS_NOTIFY              0x0001L
#define LBS_SORT                0x0002L
#define LBS_NOREDRAW            0x0004L
#define LBS_MULTIPLESEL         0x0008L
#define LBS_OWNERDRAWFIXED      0x0010L
#define LBS_OWNERDRAWVARIABLE   0x0020L
#define LBS_HASSTRINGS          0x0040L
#define LBS_USETABSTOPS         0x0080L
#define LBS_NOINTEGRALHEIGHT    0x0100L
#define LBS_MULTICOLUMN         0x0200L
#define LBS_WANTKEYBOARDINPUT   0x0400L
#define LBS_EXTENDEDSEL         0x0800L
#define LBS_DISABLENOSCROLL     0x1000L
#define LBS_NODATA              0x2000L
#define LBS_NOSEL               0x4000L
#define LBS_COMBOBOX            0x8000L
#define LBS_STANDARD            (LBS_NOTIFY | LBS_SORT | WS_VSCROLL | WS_BORDER)

/* ===== Listbox messages ===== */
#define LB_ADDSTRING            0x0180
#define LB_INSERTSTRING         0x0181
#define LB_DELETESTRING         0x0182
#define LB_SELITEMRANGEEX       0x0183
#define LB_RESETCONTENT         0x0184
#define LB_SETSEL               0x0185
#define LB_SETCURSEL            0x0186
#define LB_GETSEL               0x0187
#define LB_GETCURSEL            0x0188
#define LB_GETTEXT              0x0189
#define LB_GETTEXTLEN           0x018A
#define LB_GETCOUNT             0x018B
#define LB_SELECTSTRING         0x018C
#define LB_DIR                  0x018D
#define LB_GETTOPINDEX          0x018E
#define LB_FINDSTRING           0x018F
#define LB_GETSELCOUNT          0x0190
#define LB_GETSELITEMS          0x0191
#define LB_SETTABSTOPS          0x0192
#define LB_GETHORIZONTALEXTENT  0x0193
#define LB_SETHORIZONTALEXTENT  0x0194
#define LB_SETCOLUMNWIDTH       0x0195
#define LB_ADDFILE              0x0196
#define LB_SETTOPINDEX          0x0197
#define LB_GETITEMRECT          0x0198
#define LB_GETITEMDATA          0x0199
#define LB_SETITEMDATA          0x019A
#define LB_SELITEMRANGE         0x019B
#define LB_SETANCHORINDEX       0x019C
#define LB_GETANCHORINDEX       0x019D
#define LB_SETCARETINDEX        0x019E
#define LB_GETCARETINDEX        0x019F
#define LB_SETITEMHEIGHT        0x01A0
#define LB_GETITEMHEIGHT        0x01A1
#define LB_FINDSTRINGEXACT      0x01A2
#define LB_SETLOCALE            0x01A5
#define LB_GETLOCALE            0x01A6
#define LB_SETCOUNT             0x01A7
#define LB_INITSTORAGE          0x01A8
#define LB_ITEMFROMPOINT        0x01A9
#define LB_MULTIPLEADDSTRING    0x01B1
#define LB_GETLISTBOXINFO       0x01B2
#define LB_MSGMAX               0x01B3   /* WINVER >= 0x0501 */

/* ===== Pesan ke parent window (owner-draw, dll.) ===== */
#define WM_DRAWITEM             0x002B
#define WM_MEASUREITEM          0x002C
#define WM_DELETEITEM           0x002D
#define WM_VKEYTOITEM           0x002E   /* LBS_WANTKEYBOARDINPUT */
#define WM_CHARTOITEM           0x002F   /* LBS_WANTKEYBOARDINPUT */
#define WM_COMPAREITEM          0x0039   /* LBS_SORT + owner-draw */

/* Nilai CtlType pada DRAWITEMSTRUCT / MEASUREITEMSTRUCT / DELETEITEMSTRUCT */
#define ODT_LISTBOX             2

/* ===== Flag DlgDirList / DlgDirListComboBox / LB_DIR ===== */
#define DDL_READWRITE           0x0000
#define DDL_READONLY            0x0001
#define DDL_HIDDEN              0x0002
#define DDL_SYSTEM              0x0004
#define DDL_DIRECTORY           0x0010
#define DDL_ARCHIVE             0x0020
#define DDL_POSTMSGS            0x2000
#define DDL_DRIVES              0x4000
#define DDL_EXCLUSIVE           0x8000

#define DLGC_WANTARROWS         0x0001
#define DLGC_WANTCHARS          0x0080

/* ===== WM_MEASUREITEM (lParam -> MEASUREITEMSTRUCT*) ===== */
typedef struct tagMEASUREITEMSTRUCT {
    UINT      CtlType;      /* ODT_LISTBOX */
    UINT      CtlID;
    UINT      itemID;       /* index item (hanya relevan untuk OWNERDRAWVARIABLE) */
    UINT      itemWidth;
    UINT      itemHeight;   /* isi dengan tinggi item dalam piksel */
    ULONG_PTR itemData;
} MEASUREITEMSTRUCT, *PMEASUREITEMSTRUCT, *LPMEASUREITEMSTRUCT;

/* ===== WM_COMPAREITEM (lParam -> COMPAREITEMSTRUCT*) ===== */
typedef struct tagCOMPAREITEMSTRUCT {
    UINT      CtlType;
    UINT      CtlID;
    HWND      hwndItem;
    UINT      itemID1;
    ULONG_PTR itemData1;
    UINT      itemID2;
    ULONG_PTR itemData2;
    DWORD     dwLocaleId;
} COMPAREITEMSTRUCT, *PCOMPAREITEMSTRUCT, *LPCOMPAREITEMSTRUCT;

/* ===== WM_DELETEITEM (lParam -> DELETEITEMSTRUCT*) ===== */
typedef struct tagDELETEITEMSTRUCT {
    UINT      CtlType;
    UINT      CtlID;
    UINT      itemID;
    HWND      hwndItem;
    ULONG_PTR itemData;
} DELETEITEMSTRUCT, *PDELETEITEMSTRUCT, *LPDELETEITEMSTRUCT;

#define WM_LBUTTONDBLCLK        0x0203
#define WM_RBUTTONDBLCLK        0x0206
#define WM_MBUTTONDBLCLK        0x0209

/* Non-client double-click (buat diterjemahin di msg.c lewat WM_NCHITTEST) */
#define WM_NCLBUTTONDBLCLK      0x00A3
#define WM_NCRBUTTONDBLCLK      0x00A6
#define WM_NCMBUTTONDBLCLK      0x00A9

/* ===== Clipboard formats ===== */
#define CF_TEXT                 1
#define CF_BITMAP               2
#define CF_OEMTEXT              7
#define CF_UNICODETEXT          13

/* ===== Edit / Clipboard messages ===== */
#define WM_CUT                  0x0300
#define WM_COPY                 0x0301
#define WM_PASTE                0x0302
#define WM_CLEAR                0x0303
#define WM_UNDO                 0x0304
#define WM_CLIPBOARDUPDATE      0x031D

/* ===== GlobalAlloc flags (untuk kompatibilitas Win32 clipboard) ===== */
#define GMEM_FIXED              0x0000
#define GMEM_MOVEABLE           0x0002
#define GMEM_ZEROINIT           0x0040
#define GHND                    (GMEM_MOVEABLE | GMEM_ZEROINIT)
#define GPTR                    (GMEM_FIXED | GMEM_ZEROINIT)

#define SUCCEEDED(hr)   (((HRESULT)(hr)) >= 0)
#define FAILED(hr)      (((HRESULT)(hr)) < 0)

#define CLASS_E_NOAGGREGATION   ((HRESULT)0x80040110L)
#define CLASS_E_CLASSNOTAVAILABLE ((HRESULT)0x80040111L)
#define REGDB_E_CLASSNOTREG     ((HRESULT)0x80040154L)
#define CO_E_NOTINITIALIZED     ((HRESULT)0x800401F0L)
#define CO_E_DLLNOTFOUND        ((HRESULT)0x800401F8L)
#define RPC_E_CHANGED_MODE      ((HRESULT)0x80010106L)

#define S_OK                    ((HRESULT)0x00000000L)
#define S_FALSE                 ((HRESULT)0x00000001L)
#define E_NOTIMPL               ((HRESULT)0x80004001L)
#define E_NOINTERFACE           ((HRESULT)0x80004002L)
#define E_POINTER               ((HRESULT)0x80004003L)
#define E_ABORT                 ((HRESULT)0x80004004L)
#define E_FAIL                  ((HRESULT)0x80004005L)
#define E_UNEXPECTED            ((HRESULT)0x8000FFFFL)
#define E_ACCESSDENIED          ((HRESULT)0x80070005L)
#define E_HANDLE                ((HRESULT)0x80070006L)
#define E_OUTOFMEMORY           ((HRESULT)0x8007000EL)
#define E_INVALIDARG            ((HRESULT)0x80070057L)

#define WINAPI __stdcall

#define STD_INPUT_HANDLE (DWORD)(0xfffffff6)
#define STD_OUTPUT_HANDLE (DWORD)(0xfffffff5)
#define STD_ERROR_HANDLE (DWORD)(0xfffffff4)

/* EOF */