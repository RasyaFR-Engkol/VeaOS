/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : userapi.h
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Public User-Mode Windowing & Messaging API (userapi.so)
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#pragma once

#include <procbind.h>
#include <psdk/msg.h>
#include <psdk/winuser.h>
#include <psdk/veapi3.h>
#include "userapi2.h"
#include "veapi.h"
#include "veapi2.h"
#include "veapisyscall.h"
#include <psdk/virtkey.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef USHORT ATOM;
typedef INT    BOOL, *PBOOL;
typedef struct _SECURITY_ATTRIBUTES
{
    DWORD nLength;
    PVOID lpSecurityDescriptor;
    BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *PSECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

typedef struct tagWNDCLASSA
{
    UINT      style;
    WNDPROC   lpfnWndProc;
    INT       cbClsExtra;
    INT       cbWndExtra;
    HINSTANCE hInstance;
    HICON     hIcon;
    HCURSOR   hCursor;
    HBRUSH    hbrBackground;
    PCSTR     lpszMenuName;
    PCSTR     lpszClassName;
} WNDCLASSA, *PWNDCLASSA, *LPWNDCLASSA;

typedef struct tagMSG
{
    HWND   hwnd;
    UINT   message;
    WPARAM wParam;
    LPARAM lParam;
    ULONG  time;
    POINT  pt;
} MSG, *PMSG, *LPMSG;

ATOM
WINAPI
RegisterClassA(
    IN CONST WNDCLASSA *lpWndClass
);

HWND
WINAPI
CreateWindowExA(
    IN ULONG     dwExStyle,
    IN PSTR     lpClassName,
    IN PSTR     lpWindowName,
    IN ULONG     dwStyle,
    IN INT       X,
    IN INT       Y,
    IN INT       nWidth,
    IN INT       nHeight,
    IN HWND      hWndParent,
    IN HMENU     hMenu,
    IN HINSTANCE hInstance,
    IN PVOID     lpParam
);

typedef struct tagCREATESTRUCTA {
    PVOID    lpCreateParams;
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
    DWORD     dwExStyle;
} CREATESTRUCTA, *LPCREATESTRUCTA;

typedef CREATESTRUCTA CREATESTRUCT, *LPCREATESTRUCT;

#define CreateWindowA(lpClassName, lpWindowName, dwStyle, x, y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam) \
    CreateWindowExA(0, lpClassName, lpWindowName, dwStyle, x, y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam)

BOOL
WINAPI
GetMessageA(
    OUT PMSG lpMsg,
    IN  HWND hWnd,
    IN  UINT wMsgFilterMin,
    IN  UINT wMsgFilterMax
);

BOOL
WINAPI
TranslateMessage(
    IN CONST MSG *lpMsg
);

LRESULT
WINAPI
DispatchMessageA(
    IN CONST MSG *lpMsg
);

HDC
WINAPI
BeginPaint(
    IN HWND hWnd,
    OUT LPPAINTSTRUCT lpPaint
);

BOOL
WINAPI
EndPaint(
    IN HWND hWnd,
    IN CONST PAINTSTRUCT *lpPaint
);

BOOL
WINAPI
InvalidateRect(
    IN HWND hWnd,
    IN CONST RECT *lpRect,
    IN BOOL bErase
);

INT
WINAPI
FillRect(
    IN HDC        hDC,
    IN CONST RECT *lprc,
    IN HBRUSH     hbr
);

LRESULT
WINAPI
DefWindowProcA(
    IN HWND hWnd,
    IN UINT Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

ATOM
WINAPI
RegisterClassA(
    IN CONST WNDCLASSA *lpWndClass
);

LRESULT
WINAPI
SendMessageA(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

BOOL
WINAPI
SetWindowTextA(
    IN HWND   hWnd,
    IN PSTR lpString
);

INT
WINAPI
GetWindowTextA(
    IN HWND  hWnd,
    IN PSTR lpString,
    IN INT   nMaxCount
);

HWND
WINAPI
SetFocus(
    IN HWND hWnd
);

HWND
WINAPI
GetFocus(VOID);

#define DefWindowProc DefWindowProcA

typedef struct _SIZE {
    LONG cx;
    LONG cy;
} SIZE, *PSIZE, *LPSIZE;

HFONT   WINAPI SelectFont(IN HDC hdc, IN HFONT hFont);
BOOL    WINAPI DeleteFont(IN HFONT hFont);
HGDIOBJ WINAPI SelectObject(IN HDC hdc, IN HGDIOBJ h);
BOOL    WINAPI DeleteObject(IN HGDIOBJ ho);
BOOL    WINAPI GetTextExtentPoint32A(IN HDC hdc, IN PSTR lpString, IN INT c, OUT LPSIZE psizl);

/* Font Weights (Win32 wingdi.h) */
#define FW_DONTCARE         0
#define FW_THIN             100
#define FW_EXTRALIGHT       200
#define FW_LIGHT            300
#define FW_NORMAL           400
#define FW_MEDIUM           500
#define FW_SEMIBOLD         600
#define FW_BOLD             700
#define FW_EXTRABOLD        800
#define FW_HEAVY            900

/* Character Sets & Quality */
#define ANSI_CHARSET            0
#define DEFAULT_CHARSET         1
#define OUT_DEFAULT_PRECIS      0
#define OUT_TT_PRECIS           4
#define CLIP_DEFAULT_PRECIS     0
#define DEFAULT_QUALITY         0
#define ANTIALIASED_QUALITY     4
#define CLEARTYPE_QUALITY       5
#define DEFAULT_PITCH           0
#define FF_DONTCARE             (0 << 4)
#define FF_SWISS                (2 << 4)

/* DrawText() Format Flags (Win32 winuser.h) */
#define DT_TOP                  0x00000000
#define DT_LEFT                 0x00000000
#define DT_CENTER               0x00000001
#define DT_RIGHT                0x00000002
#define DT_VCENTER              0x00000004
#define DT_BOTTOM               0x00000008
#define DT_WORDBREAK            0x00000010
#define DT_SINGLELINE           0x00000020
#define DT_EXPANDTABS           0x00000040
#define DT_NOCLIP               0x00000100
#define DT_CALCRECT             0x00000400
#define DT_NOPREFIX             0x00000800

HFONT   WINAPI CreateFontIndirectA(IN CONST LOGFONTA *lplf);
HFONT   WINAPI CreateFontA(
    IN INT    cHeight,
    IN INT    cWidth,
    IN INT    cEscapement,
    IN INT    cOrientation,
    IN INT    cWeight,
    IN DWORD  bItalic,
    IN DWORD  bUnderline,
    IN DWORD  bStrikeOut,
    IN DWORD  iCharSet,
    IN DWORD  iOutPrecision,
    IN DWORD  iClipPrecision,
    IN DWORD  iQuality,
    IN DWORD  iPitchAndFamily,
    IN PSTR pszFaceName
);

ULONG   WINAPI SetTextColor(IN HDC hdc, IN ULONG color);
ULONG   WINAPI GetTextColor(IN HDC hdc);

INT     WINAPI DrawTextA(
    IN     HDC    hdc,
    IN     PSTR lpchText,
    IN     INT    cchText,
    IN OUT LPRECT lprc,
    IN     UINT   format
);

#define DrawText DrawTextA

VOID
WINAPI
PostQuitMessage(
    IN INT nExitCode
);

BOOL
WINAPI
DestroyWindow(
    IN HWND hWnd
);

BOOL
WINAPI
ShowWindow(
    IN HWND hWnd,
    IN INT  nCmdShow
);

HCURSOR WINAPI LoadCursorA(IN HINSTANCE hInstance, IN PSTR lpCursorName);
HCURSOR WINAPI SetCursor(IN HCURSOR hCursor);
HCURSOR WINAPI GetCursor(VOID);
HCURSOR WINAPI CreateCursor(
    IN HINSTANCE hInst,
    IN INT xHotSpot,
    IN INT yHotSpot,
    IN INT nWidth,
    IN INT nHeight,
    IN CONST VOID *pvANDPlane,
    IN CONST VOID *pvXORPlane
);
BOOL    WINAPI DestroyCursor(IN HCURSOR hCursor);
HICON   WINAPI CreateIcon(
    IN HINSTANCE hInstance,
    IN INT nWidth,
    IN INT nHeight,
    IN BYTE cPlanes,
    IN BYTE cBitsPixel,
    IN CONST BYTE *lpbANDbits,
    IN CONST BYTE *lpbXORbits
);
BOOL    WINAPI DestroyIcon(IN HICON hIcon);
BOOL    WINAPI DrawIcon(IN HDC hdc, IN INT X, IN INT Y, IN HICON hIcon);
BOOL    WINAPI DrawIconEx(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN HICON hIcon,
    IN INT cxWidth,
    IN INT cyWidth,
    IN UINT istepIfAniCur,
    IN HBRUSH hbrFlickerFreeDraw,
    IN UINT diFlags
);
BOOL    WINAPI GetCursorPos(OUT LPPOINT lpPoint);
BOOL    WINAPI SetCursorPos(IN INT X, IN INT Y);
INT     WINAPI ShowCursor(IN BOOL bShow);

HWND
WINAPI
WindowFromDC(
    IN HDC hDC
);

BOOL
WINAPI
DeleteDC(
    IN HDC hdc
);

INT
WINAPI
ReleaseDC(
    IN HWND hWnd,
    IN HDC  hDC
);

HDC
WINAPI
GetWindowDC(
    IN HWND hWnd
);

HDC
WINAPI
GetDC(
    IN HWND hWnd
);

HDC
WINAPI
GetDCEx(
    IN HWND  hWnd,
    IN HRGN  hrgnClip,
    IN DWORD flags
);

HDESK
WINAPI
CreateDesktopA(
    IN PSTR                  lpszDesktop,
    IN PSTR                  lpszDevice,
    IN PVOID                 pDevmode,
    IN DWORD                 dwFlags,
    IN ACCESS_MASK           dwDesiredAccess,
    IN LPSECURITY_ATTRIBUTES lpsa
);

HDESK
WINAPI
OpenDesktopA(
    IN PSTR        lpszDesktop,
    IN DWORD       dwFlags,
    IN BOOL        fInherit,
    IN ACCESS_MASK dwDesiredAccess
);

BOOL
WINAPI
SetThreadDesktop(
    IN HDESK hDesktop
);

BOOL
WINAPI
SwitchDesktop(
    IN HDESK hDesktop
);

BOOL
WINAPI
CloseDesktop(
    IN HDESK hDesktop
);

BOOL
WINAPI
PostMessageA(
    IN HWND hWnd,
    IN UINT msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

BOOL WINAPI SetLogonNotifyWindow(IN HWND hWnd);

#define GW_HWNDFIRST        0
#define GW_HWNDLAST         1
#define GW_HWNDNEXT         2
#define GW_HWNDPREV         3
#define GW_OWNER            4
#define GW_CHILD            5
#define GW_ENABLEDPOPUP     6

#define MAX_ENUM_WINDOWS    4096

typedef BOOLEAN (CALLBACK *WNDENUMPROC)(HWND hwnd, LPARAM lParam);

BOOLEAN WINAPI EnumWindows(IN WNDENUMPROC lpEnumFunc, IN LPARAM lParam);
BOOLEAN WINAPI EnumChildWindows(IN HWND hWndParent, IN WNDENUMPROC lpEnumFunc, IN LPARAM lParam);
HWND    WINAPI GetWindow(IN HWND hWnd, IN UINT uCmd);
HWND    WINAPI GetTopWindow(IN HWND hWnd);
HWND    WINAPI GetNextWindow(IN HWND hWnd, IN UINT wCmd);
HWND    WINAPI FindWindowA(IN CONST CHAR *lpClassName, IN CONST CHAR *lpWindowName);
HWND    WINAPI FindWindowExA(IN HWND hWndParent, IN HWND hWndChildAfter, IN CONST CHAR *lpszClass, IN CONST CHAR *lpszWindow);
HWND    WINAPI GetForegroundWindow(VOID);
BOOLEAN WINAPI SetForegroundWindow(IN HWND hWnd);
INT     WINAPI GetWindowTextA(IN HWND hWnd, OUT PCHAR lpString, IN INT nMaxCount);
INT     WINAPI GetWindowTextLengthA(IN HWND hWnd);
BOOLEAN WINAPI IsWindow(IN HWND hWnd);
BOOLEAN WINAPI IsWindowVisible(IN HWND hWnd);
BOOLEAN WINAPI GetWindowRect(IN HWND hWnd, OUT PRECT lpRect);
BOOLEAN WINAPI GetClientRect(IN HWND hWnd, OUT PRECT lpRect);
BOOLEAN WINAPI ClientToScreen(IN HWND hWnd, IN OUT PPOINT lpPoint);
BOOLEAN WINAPI ScreenToClient(IN HWND hWnd, IN OUT PPOINT lpPoint);
INT     WINAPI MapWindowPoints(IN HWND hWndFrom, IN HWND hWndTo, IN OUT PPOINT lpPoints, IN UINT cPoints);
HWND    WINAPI WindowFromPoint(IN POINT Point);

typedef INT_PTR (WINAPI *FARPROC)();
typedef INT_PTR (WINAPI *NEARPROC)();
typedef INT_PTR (WINAPI *PROC)();

FARPROC
VEAPI
GetProcAddress(
    IN HMODULE hModule,
    IN PCSTR   lpProcName
);

HRSRC   VEAPI FindResourceExA(IN HMODULE hModule, IN CONST CHAR *lpType, IN CONST CHAR *lpName, IN USHORT wLanguage);
HRSRC   VEAPI FindResourceA(IN HMODULE hModule, IN CONST CHAR *lpName, IN CONST CHAR *lpType);
HGLOBAL VEAPI LoadResource(IN HMODULE hModule, IN HRSRC hResInfo);
PVOID   VEAPI LockResource(IN HGLOBAL hResData);
ULONG   VEAPI SizeofResource(IN HMODULE hModule, IN HRSRC hResInfo);
INT     VEAPI LoadStringA(IN HINSTANCE hInstance, IN UINT uID, OUT PSTR lpBuffer, IN INT cchBufferMax);

INT WINAPI GetSystemMetrics(INT nIndex);
LONG WINAPI GetWindowLongA(HWND hWnd, INT nIndex);
LONG WINAPI SetWindowLongA(HWND hWnd, INT nIndex, LONG dwNewLong);
BOOL WINAPI SetWindowPos(
    HWND hWnd,
    HWND hWndInsertAfter,
    INT  X,
    INT  Y,
    INT  cx,
    INT  cy,
    UINT uFlags
);

INT
WINAPI
FrameRect(
    IN HDC        hdc,
    IN CONST RECT *lprc,
    IN HBRUSH     hbr
);

BOOL
WINAPI
DrawFocusRect(
    IN HDC hdc,
    IN CONST RECT *lprc
);

BOOL
WINAPI
Rectangle(
    IN HDC hdc,
    IN INT nLeftRect,
    IN INT nTopRect,
    IN INT nRightRect,
    IN INT nBottomRect
);

BOOL
WINAPI
LineTo(
    IN HDC hdc,
    IN INT nXEnd,
    IN INT nYEnd
);

BOOL
WINAPI
MoveToEx(
    IN  HDC     hdc,
    IN  INT     X,
    IN  INT     Y,
    OUT LPPOINT lpPoint
);

HGDIOBJ
WINAPI
GetStockObject(
    IN INT fnObject
);

HPEN
WINAPI
CreatePen(
    IN INT   fnPenStyle,
    IN INT   nWidth,
    IN ULONG crColor
);

HBRUSH
WINAPI
CreateSolidBrush(
    IN ULONG crColor
);

DWORD
WINAPI
SetClassLongA(
    IN HWND hWnd,
    IN INT  nIndex,
    IN LONG dwNewLong
);

DWORD
WINAPI
GetClassLongA(
    IN HWND hWnd,
    IN INT  nIndex
);

BOOL WINAPI RemoveFontMemResourceEx(HANDLE h);
HANDLE WINAPI AddFontMemResourceEx(PVOID pFileView, DWORD cjSize, PVOID pvResrved, DWORD *pNumFonts);
BOOL WINAPI RemoveFontResourceExA(PSTR name, DWORD fl, PVOID res);
int WINAPI AddFontResourceExA(PSTR name, DWORD fl, PVOID res);

#define SetWindowText SetWindowTextA

UINT_PTR
WINAPI
SetTimer(
    IN HWND hWnd,
    IN UINT_PTR nIDEvent,
    IN UINT uElapse,
    IN TIMERPROC lpTimerFunc
);

BOOL
WINAPI
KillTimer(
    IN HWND hWnd,
    IN UINT_PTR uIDEvent
);

HWND
WINAPI
SetCapture(
    IN HWND hWnd
);

HWND
WINAPI
GetCapture(VOID);

BOOL
WINAPI
ReleaseCapture(VOID);

BOOL
WINAPI
SetWindowPos(
    IN HWND hWnd,
    IN HWND hWndInsertAfter,
    IN INT  X,
    IN INT  Y,
    IN INT  cx,
    IN INT  cy,
    IN UINT uFlags
);

BOOL
WINAPI
MoveWindow(
    IN HWND hWnd,
    IN INT  X,
    IN INT  Y,
    IN INT  nWidth,
    IN INT  nHeight,
    IN BOOL bRepaint
);

BOOL WINAPI SetTaskmanWindow(IN HWND hWnd);
BOOL WINAPI RegisterShellHookWindow(IN HWND hWnd);
BOOL WINAPI DeregisterShellHookWindow(IN HWND hWnd);

/* MessageBox Flags (Buttons) */
#define MB_OK                       0x00000000L
#define MB_OKCANCEL                 0x00000001L
#define MB_ABORTRETRYIGNORE         0x00000002L
#define MB_YESNOCANCEL              0x00000003L
#define MB_YESNO                    0x00000004L
#define MB_RETRYCANCEL              0x00000005L
#define MB_TYPEMASK                 0x0000000FL
#define MB_ICONMASK                 0x000000F0L
#define MB_DEFMASK                  0x00000F00L
#define MB_MODEMASK                 0x00003000L
#define MB_MISCMASK                 0x0000C000L

#define MB_DEFBUTTON1           0x00000000L
#define MB_DEFBUTTON2           0x00000100L
#define MB_DEFBUTTON3           0x00000200L
#define MB_DEFBUTTON4           0x00000300L

/* MessageBox Flags (Icons) */
#define MB_ICONHAND                 0x00000010L
#define MB_ICONQUESTION             0x00000020L
#define MB_ICONEXCLAMATION          0x00000030L
#define MB_ICONASTERISK             0x00000040L
#define MB_ICONERROR                MB_ICONHAND
#define MB_ICONSTOP                 MB_ICONHAND
#define MB_ICONWARNING              MB_ICONEXCLAMATION
#define MB_ICONINFORMATION          MB_ICONASTERISK
#define MB_ICONMASK                 0x000000F0L

/* MessageBox Return Values / Dialog Control IDs */
#define IDOK                        1
#define IDCANCEL                    2
#define IDABORT                     3
#define IDRETRY                     4
#define IDIGNORE                    5
#define IDYES                       6
#define IDNO                        7

INT
MessageBoxA(
    HWND hWnd,
    PSTR lpText,
    PSTR lpCaption,
    UINT uType
);

BOOL
WINAPI
EnableWindow(
    IN HWND hWnd,
    IN BOOLEAN bEnable
);

BOOL
WINAPI
UpdateWindow(IN HWND hWnd);

HMODULE
VEAPI
LoadLibraryA(
    IN PCSTR lpLibFileName
);

ATOM
VEAPI
RegisterClassExA(
    IN CONST WNDCLASSEXA *lpwcx
);

BOOL
VEAPI
SystemParametersInfoA(
    IN     UINT  uiAction,
    IN     UINT  uiParam,
    IN OUT PVOID pvParam,
    IN     UINT  fWinIni
);

HANDLE
WINAPI
LoadImageA(
    IN HINSTANCE hInst,
    IN PSTR    name,
    IN UINT      type,
    IN INT       cx,
    IN INT       cy,
    IN UINT      fuLoad
);

HICON
WINAPI
LoadIconA(
    IN HINSTANCE hInstance,
    IN PSTR      lpIconName
);

HICON
WINAPI
ExtractIconA(
    IN HINSTANCE hInst,
    IN PCSTR     lpExeFileName,
    IN UINT      nIconIndex
);

SHORT WINAPI GetAsyncKeyState(INT vKey);
SHORT WINAPI GetKeyState(INT nVirtKey);

BOOL
MapDialogRect(
    IN     HWND   hDlg,
    IN OUT LPRECT lpRect
);

BOOL
EndDialog(
    HWND    hDlg,
    INT_PTR nResult
);

INT
GetDlgCtrlID(
    IN HWND hWnd
);

HWND
GetDlgItem(
    IN HWND hDlg,
    IN INT  nIDDlgItem
);

LRESULT
SendDlgItemMessageA(
    IN HWND   hDlg,
    IN INT    nIDDlgItem,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

BOOL
SetDlgItemTextA(
    IN HWND  hDlg,
    IN INT   nIDDlgItem,
    IN PCSTR lpString
);

UINT
GetDlgItemTextA(
    IN  HWND hDlg,
    IN  INT  nIDDlgItem,
    OUT PSTR lpString,
    IN  INT  cchMax
);

BOOL
SetDlgItemInt(
    IN HWND hDlg,
    IN INT  nIDDlgItem,
    IN UINT uValue,
    IN BOOL bSigned
);

UINT
GetDlgItemInt(
    IN  HWND  hDlg,
    IN  INT   nIDDlgItem,
    OUT PBOOL lpTranslated,
    IN  BOOL  bSigned
);

BOOL
IsDialogMessageA(
    IN HWND  hDlg,
    IN LPMSG lpMsg
);

HWND
CreateDialogIndirectParamA(
    IN HINSTANCE      hInstance,
    IN LPCDLGTEMPLATE lpTemplate,
    IN HWND           hWndParent,
    IN DLGPROC        lpDialogFunc,
    IN LPARAM         dwInitParam
);

INT_PTR
DialogBoxIndirectParamA(
    IN HINSTANCE      hInstance,
    IN LPCDLGTEMPLATE hDialogTemplate,
    IN HWND           hWndParent,
    IN DLGPROC        lpDialogFunc,
    IN LPARAM         dwInitParam
);

BOOL
IsChild(
    IN HWND hWndParent,
    IN HWND hWnd
);

BOOL
CheckDlgButton(
    IN HWND hDlg,
    IN INT  nIDButton,
    IN UINT uCheck
);

UINT
IsDlgButtonChecked(
    IN HWND hDlg,
    IN INT  nIDButton
);

BOOL
WINAPI
TrackPopupMenu(
    IN HMENU       hMenu,
    IN UINT        uFlags,
    IN INT         x,
    IN INT         y,
    IN INT         nReserved,
    IN HWND        hWnd,
    IN const RECT *prcRect
);

BOOL
WINAPI
SetMenu(
    IN HWND  hWnd,
    IN HMENU hMenu
);

INT
WINAPI
GetMenuItemCount(
    IN HMENU hMenu
);

DWORD
WINAPI
CheckMenuItem(
    IN HMENU hMenu,
    IN UINT  uIDCheckItem,
    IN UINT  uCheck
);

BOOL
WINAPI
EnableMenuItem(
    IN HMENU hMenu,
    IN UINT  uIDEnableItem,
    IN UINT  uEnable
);

BOOL
WINAPI
InsertMenuA(
    IN HMENU    hMenu,
    IN UINT     uPosition,
    IN UINT     uFlags,
    IN UINT_PTR uIDNewItem,
    IN PSTR   lpNewItem
);

BOOL
WINAPI
AppendMenuA(
    IN HMENU    hMenu,
    IN UINT     uFlags,
    IN UINT_PTR uIDNewItem,
    IN PSTR   lpNewItem
);

BOOL
WINAPI
DestroyMenu(
    IN HMENU hMenu
);


HMENU
WINAPI
CreatePopupMenu(VOID);

HMENU
WINAPI
CreateMenu(VOID);

HMENU
WINAPI
GetMenu(
    IN HWND hWnd
);

INT
WINAPI
SetScrollInfo(
    IN HWND          hWnd,
    IN INT           fnBar,
    IN LPCSCROLLINFO lpsi,
    IN BOOL          fRedraw
);

BOOL
WINAPI
GetScrollInfo(
    IN     HWND         hWnd,
    IN     INT          fnBar,
    IN OUT LPSCROLLINFO lpsi
);

INT
WINAPI
SetScrollPos(
    IN HWND hWnd,
    IN INT  nBar,
    IN INT  nPos,
    IN BOOL bRedraw
);

INT
WINAPI
GetScrollPos(
    IN HWND hWnd,
    IN INT  nBar
);

BOOL
WINAPI
SetScrollRange(
    IN HWND hWnd,
    IN INT  nBar,
    IN INT  nMinPos,
    IN INT  nMaxPos,
    IN BOOL bRedraw
);

BOOL
WINAPI
GetScrollRange(
    IN  HWND  hWnd,
    IN  INT   nBar,
    OUT PINT lpMinPos,
    OUT PINT lpMaxPos
);

BOOL
WINAPI
EnableScrollBar(
    IN HWND hWnd,
    IN UINT wSBflags,
    IN UINT wArrows
);

HWND
WINAPI
GetParent(
    IN HWND hWnd
);

BOOL
WINAPI
ShowScrollBar(
    IN HWND hWnd,
    IN INT wBar,
    IN BOOL bShow
);

BOOL
WINAPI
IsClipboardFormatAvailable(
    IN UINT uFormat
);

HANDLE
WINAPI
GetClipboardData(
    IN UINT uFormat
);

HANDLE
WINAPI
SetClipboardData(
    IN UINT   uFormat,
    IN HANDLE hMem
);

BOOL
WINAPI
EmptyClipboard(
    VOID
);

BOOL
WINAPI
CloseClipboard(
    VOID
);

BOOL
WINAPI
OpenClipboard(
    IN HWND hWndNewOwner
);

#ifdef __cplusplus
}
#endif