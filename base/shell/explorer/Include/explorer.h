#pragma once

#include <userapi.h>
#include <gdiapi.h>
#include <kernelapi.h>

// EXP Taskbar Size
#define EXP_TASKBAR_HEIGHT      30
#define EXP_TRAY_WIDTH          80
#define EXP_TASK_AREA_LEFT      76

// EXP Taskbar Const
#define EXP_IDT_SHELL_TICK      1
#define EXP_IDC_START_BUTTON    1001

// EXP Tray Const
#define EXP_MAX_TASKBAR_ITEMS   32
#define EXP_TASK_BTN_MAX_WIDTH  160
#define EXP_TASK_BTN_GAP        4

HWND
WINAPI
ExpCreateTrayWindow(
    IN HINSTANCE hInstance
);

VOID
WINAPI
ExpTaskInit(
    IN HWND hTrayWnd
);

VOID
ExpTaskCleanup(
    VOID
);

VOID
ExpTaskOnShellHook(
    IN WPARAM wParam,
    IN HWND   hTargetWnd
);

VOID
ExpTaskDrawButtons(
    IN HDC         hdc,
    IN const RECT *pBarRect
);

VOID
ExpTaskOnClick(
    IN HWND  hTrayWnd,
    IN POINT pt
);

VOID ExpTrayNotyInit(IN HWND hTrayWnd);
VOID ExpTrayNotyCleanup(VOID);
VOID ExpTrayNotyOnTick(IN HWND hWnd);
VOID ExpTrayNotyPaint(IN HDC hdc, IN const RECT *pTrayRc);
BOOL ExpTrayNotyOnCopyData(IN HWND hSenderWnd, IN PCOPYDATASTRUCT pCds);

HWND
VEAPI
ExpInitProgman(VOID);

VOID
ExpStartMenuHide(
    VOID
);

BOOL
ExpStartMenuInit(
    IN HINSTANCE hInstance,
    IN HWND      hTrayWnd
);

VOID
ExpStartMenuToggle(
    IN HWND hTrayWnd
);

VOID
ExpStartMenuCleanup(
    VOID
);

#define PROGMAN_CLASS_NAME "Progman"

#define EXP_TRAY_NOTIFY_DATA    1

#define EXP_MAX_START_ITEMS     16
#define EXP_START_ITEM_HEIGHT   28

typedef struct _EXP_START_ITEM {
    CHAR DisplayName[64];
    CHAR TargetPath[MAX_PATH];
    CHAR WorkingDir[MAX_PATH];
    CHAR Arguments[192];
} EXP_START_ITEM, *PEXP_START_ITEM;

HWND
VEAPI
ExpCreateBrowserWindow(
    IN HINSTANCE hInstance,
    IN PCSTR     pszInitialPath
);

/* EOF */