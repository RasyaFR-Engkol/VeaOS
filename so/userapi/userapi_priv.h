#pragma once

#include <ndk/pttypes.h>
#include <procbind.h>
#include <veastatus.h>
#include <psdk/virtkey.h>
#include <psdk/winuser.h>
#include <psdk/resource.h>
#include <psdk/msg.h>
#include <psdk/veaso.h>
#include <userapi.h>
#include <rtl.h>

/* Deklarasi WndProc kontrol bawaan (diimplementasikan di controls.c) */
LRESULT CALLBACK StaticWndProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK EditWndProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK ButtonWndProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

/* Dipanggil saat startup userapi.so sebelum WinMain berjalan */
VOID UserapiRegisterSystemControls(VOID);
VOID
VEAPI
UserapiInitDefaultCursor(VOID);

#define USER_CURSOR_MAGIC   0x52554356
#define MAX_USER_CURSORS    64
#define MAX_CURSOR_DIM      64

typedef struct _USER_CURSOR_OBJECT {
    ULONG   Magic;
    BOOLEAN Used;
    BOOLEAN SystemCursor;
    ULONG   Width;
    ULONG   Height;
    LONG    HotX;
    LONG    HotY;
    ULONG   Pixels[MAX_CURSOR_DIM * MAX_CURSOR_DIM];
} USER_CURSOR_OBJECT, *PUSER_CURSOR_OBJECT;

#define CTRL_ALLOC(_Size) RtlAllocateHeap(NtCurrentPeb()->ProcessHeap, 0, (_Size))
#define CTRL_FREE(_Ptr)   RtlFreeHeap(NtCurrentPeb()->ProcessHeap, 0, (_Ptr))

#define MAX_CTRL_STATES 64
#define MAX_CTRL_TEXT   128

#define BTN_HOVER_TIMER_ID      0x7F01
#define BTN_HOVER_CHECK_MS      50

typedef struct _CTRL_STATE {
    LIST_ENTRY ListEntry;
    HWND       hWnd;
    HWND       hParent;
    USHORT     CtrlId;
    ULONG      Style;
    BOOLEAN    IsPressed;
    BOOLEAN    IsFocused;
    BOOLEAN    IsHovered;
    ULONG      TextLen;
    ULONG      TextCapacity;
    PSTR       Text;
    BOOLEAN    CaretVisible;
    ULONG      CaretPos;
    INT        ScrollX;
    ULONG      SelAnchor;
    BOOLEAN    IsSelecting;
    BOOLEAN    IsShiftDown;
    HANDLE     hImage;
    ULONG      ImageType;
    ULONG      CheckState;
} CTRL_STATE, *PCTRL_STATE;

#define EDIT_CARET_TIMER_ID   1
#define EDIT_CARET_BLINK_MS   500
#define EDIT_PAD_X  6

CONST RESOURCE_DATA_ENTRY *
VEAPI
UserFindResourceEx(
    IN HMODULE     hModule,
    IN CONST CHAR *lpType,
    IN CONST CHAR *lpName,
    IN USHORT      wLanguage
);

CONST RESOURCE_DATA_ENTRY *
VEAPI
UserFindResourceByIndex(
    IN HMODULE     hModule,
    IN CONST CHAR *lpType,
    IN ULONG       Index,
    IN USHORT      wLanguage
);

CONST VOID *
VEAPI
UserLockResource(
    IN HMODULE                    hModule,
    IN CONST RESOURCE_DATA_ENTRY *pResData
);

ULONG
VEAPI
UserSizeofResource(
    IN HMODULE                    hModule,
    IN CONST RESOURCE_DATA_ENTRY *pResData
);

extern CONST UCHAR VeaResourceStart[];
extern HMODULE gUserApiModule;

VEASTATUS
VEAPI
LdrGetProcedureAddress(
    IN PVOID BaseAddress,
    IN PANSI_STRING Name OPTIONAL,
    IN ULONG Ordinal OPTIONAL,
    OUT PVOID *ProcedureAddress
);

#define IDB_DEFAULT_CURSOR  101
#define IDB_16X16_CURSOR    102
#define IDB_32X32_CURSOR    103

VOID
UserDefDoSizeMoveLoop(
    IN HWND   hWnd,
    IN WPARAM SysCmd,
    IN LPARAM lParam
);

VOID
UserDefTrackCaptionButton(
    IN HWND   hWnd,
    IN WPARAM HitCode
);

LRESULT
UserDefNcHitTest(
    IN HWND hWnd,
    IN LONG ScreenX,
    IN LONG ScreenY
);

VOID
CtrlFreeState(
    IN HWND hWnd
);

VOID
CtrlSetText(
    IN PCTRL_STATE St,
    IN CONST CHAR *NewText
);

PCTRL_STATE
CtrlCreateState(
    IN HWND   hWnd,
    IN LPARAM lParamCreate
);

PCTRL_STATE
CtrlFindState(
    IN HWND hWnd
);

BOOLEAN
CtrlEnsureCapacity(
    IN PCTRL_STATE St,
    IN ULONG       NeededBytes
);

LRESULT
CALLBACK
DefDlgProcA(
    HWND   hDlg,
    UINT   Msg,
    WPARAM wParam,
    LPARAM lParam
);

LRESULT
CALLBACK
MenuWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

VOID
WINAPI
UserDrawMenuBar(
    IN HWND hWnd,
    IN HDC  hdcWindow,
    IN INT  BarLeft,
    IN INT  BarTop,
    IN INT  BarRight
);

BOOL
WINAPI
UserHandleMenuBarClick(
    IN HWND  hWnd,
    IN POINT ScreenPt
);

/* Konstanta layout & warna klasik Windows 9x/2000 */
#define MENU_BORDER_PAD         3
#define MENU_ITEM_HEIGHT        20
#define MENU_SEP_HEIGHT         8
#define MENU_GUTTER_W           22   /* Area kiri buat checkmark / HICON */
#define MENU_ARROW_W            18   /* Area kanan buat panah submenu '>' */
#define MENU_MIN_WIDTH          120
#define MENUBAR_HEIGHT      20
#define MENUBAR_ITEM_PAD_X  8

LRESULT
CALLBACK
ScrollBarWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

VOID
UserDefTrackScrollBar(
    IN HWND  hWnd,
    IN INT   HitTest,
    IN POINT ClickPt
);

LRESULT
CALLBACK
ListBoxWndProc(
    IN HWND hWnd,
    IN UINT msg,
    IN WPARAM wParam,
    IN LPARAM lParam
);

VOID
UserDefDrawScrollBar(
    IN HWND hWnd,
    IN HDC  hdcWin,
    IN INT  nBar
);

#define VEA_BORDER_GRAB         4
#define VEA_TITLE_HEIGHT        28
#define VEA_CAP_BTN_SIZE        18
#define VEA_CAP_BTN_GAP         2

/* EOF */