/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : traywnd.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : TrayWindow
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <explorer.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file traywnd.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _EXP_TRAY_STATE {
    HWND   hWnd;
    HWND   hStartBtn;
    HBRUSH hBarBrush;
    HBRUSH hTrayBrush;
    HPEN   hTopPen1;
    HPEN   hTopPen2;
} EXP_TRAY_STATE, *PEXP_TRAY_STATE;

static EXP_TRAY_STATE gTrayState;

/* PRIVATE ****************************************************************/

static COLORREF
ExpLerpColor(
    IN COLORREF C1,
    IN COLORREF C2,
    IN INT      Step,
    IN INT      MaxStep
)
{
    if (MaxStep <= 0 || Step <= 0) return C1;
    if (Step >= MaxStep) return C2;

    INT R1 = GetRValue(C1), G1 = GetGValue(C1), B1 = GetBValue(C1);
    INT R2 = GetRValue(C2), G2 = GetGValue(C2), B2 = GetBValue(C2);

    INT R = R1 + ((R2 - R1) * Step) / MaxStep;
    INT G = G1 + ((G2 - G1) * Step) / MaxStep;
    INT B = B1 + ((B2 - B1) * Step) / MaxStep;

    return RGB(R, G, B);
}

static VOID
ExpTrayInitGdi(
    IN PEXP_TRAY_STATE State
)
{
    State->hBarBrush  = CreateSolidBrush(RGB(36, 93, 219));
    State->hTrayBrush = CreateSolidBrush(RGB(18, 126, 232));
    State->hTopPen1   = CreatePen(PS_SOLID, 1, RGB(62, 134, 247));
    State->hTopPen2   = CreatePen(PS_SOLID, 1, RGB(115, 175, 255));
}

static VOID
ExpTrayCleanupGdi(
    IN PEXP_TRAY_STATE State
)
{
    if (State->hBarBrush)  DeleteObject(State->hBarBrush);
    if (State->hTrayBrush) DeleteObject(State->hTrayBrush);
    if (State->hTopPen1)   DeleteObject(State->hTopPen1);
    if (State->hTopPen2)   DeleteObject(State->hTopPen2);

    State->hBarBrush  = NULL;
    State->hTrayBrush = NULL;
    State->hTopPen1   = NULL;
    State->hTopPen2   = NULL;
}

static VOID
ExpTrayOnDrawItem(
    IN PDRAWITEMSTRUCT pDis
)
{
    if (!pDis || pDis->CtlID != EXP_IDC_START_BUTTON)
    {
        return;
    }

    HDC  hdc       = pDis->hDC;
    RECT rc        = pDis->rcItem;
    BOOL IsPressed = (pDis->itemState & ODS_SELECTED) != 0;

    INT W = rc.right - rc.left;
    INT H = rc.bottom - rc.top;
    if (W <= 4 || H <= 4)
    {
        return;
    }

    /* 1. Isi background taskbar agar sudut rounded menyatu mulus */
    FillRect(hdc, &rc, gTrayState.hBarBrush);

    /* 2. Palet gradasi oranye (normal vs ditekan) */
    COLORREF ColTop    = IsPressed ? RGB(214, 96, 0)   : RGB(255, 176, 68);
    COLORREF ColMid    = IsPressed ? RGB(242, 118, 0)  : RGB(255, 122, 0);
    COLORREF ColBot    = IsPressed ? RGB(255, 152, 36) : RGB(242, 108, 0);
    COLORREF ColBorder = RGB(204, 88, 0);
    COLORREF ColHiLine = RGB(255, 206, 134);

    INT MidY = H / 2;

    /* 3. Gambar isi tombol per scanline dengan sudut rounded (radius 2px) */
    for (INT y = 0; y < H; y++)
    {
        INT InsetX = 0;
        if (y == 0 || y == H - 1)
        {
            InsetX = 2;
        }
        else if (y == 1 || y == H - 2)
        {
            InsetX = 1;
        }

        COLORREF RowCol = (y < MidY)
                        ? ExpLerpColor(ColTop, ColMid, y, MidY)
                        : ExpLerpColor(ColMid, ColBot, y - MidY, H - 1 - MidY);

        RECT RowRc;
        RowRc.left   = rc.left + InsetX;
        RowRc.top    = rc.top + y;
        RowRc.right  = rc.right - InsetX;
        RowRc.bottom = RowRc.top + 1;

        HBRUSH hRowBrush = CreateSolidBrush(RowCol);
        FillRect(hdc, &RowRc, hRowBrush);
        DeleteObject(hRowBrush);
    }

    /* 4. Border luar & garis highlight dalam atas */
    HBRUSH hBorderBrush = CreateSolidBrush(ColBorder);

    RECT EdgeTop = { rc.left + 2, rc.top, rc.right - 2, rc.top + 1 };
    RECT EdgeBot = { rc.left + 2, rc.bottom - 1, rc.right - 2, rc.bottom };
    RECT EdgeL   = { rc.left, rc.top + 2, rc.left + 1, rc.bottom - 2 };
    RECT EdgeR   = { rc.right - 1, rc.top + 2, rc.right, rc.bottom - 2 };

    FillRect(hdc, &EdgeTop, hBorderBrush);
    FillRect(hdc, &EdgeBot, hBorderBrush);
    FillRect(hdc, &EdgeL, hBorderBrush);
    FillRect(hdc, &EdgeR, hBorderBrush);

    /* Titik sudut 1px */
    SetPixel(hdc, rc.left + 1,  rc.top + 1,    ColBorder);
    SetPixel(hdc, rc.right - 2, rc.top + 1,    ColBorder);
    SetPixel(hdc, rc.left + 1,  rc.bottom - 2, ColBorder);
    SetPixel(hdc, rc.right - 2, rc.bottom - 2, ColBorder);

    DeleteObject(hBorderBrush);

    if (!IsPressed)
    {
        HBRUSH hHiBrush = CreateSolidBrush(ColHiLine);
        RECT HiRc = { rc.left + 2, rc.top + 1, rc.right - 2, rc.top + 2 };
        FillRect(hdc, &HiRc, hHiBrush);
        DeleteObject(hHiBrush);
    }

    /* 5. Teks "START" putih tebal di tengah */
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    RECT TextRc = rc;
    if (IsPressed)
    {
        TextRc.left += 1;
        TextRc.top  += 1;
    }

    DrawTextA(hdc, "START", -1, &TextRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* Faux-bold +1px agar huruf bitmap 8x16 terlihat tebal seperti desain */
    TextRc.left  += 1;
    TextRc.right += 1;
    DrawTextA(hdc, "START", -1, &TextRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static VOID
ExpTrayOnPaint(
    IN HWND hWnd
)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hWnd, &ps);
    if (!hdc) return;

    RECT rc;
    GetClientRect(hWnd, &rc);

    FillRect(hdc, &rc, gTrayState.hBarBrush);

    HPEN hOldPen = (HPEN)SelectObject(hdc, gTrayState.hTopPen1);
    MoveToEx(hdc, 0, 0, NULL);
    LineTo(hdc, rc.right, 0);

    SelectObject(hdc, gTrayState.hTopPen2);
    MoveToEx(hdc, 0, 1, NULL);
    LineTo(hdc, rc.right, 1);
    SelectObject(hdc, hOldPen);

    RECT TrayRc = rc;
    TrayRc.left = rc.right - EXP_TRAY_WIDTH;
    TrayRc.top  = 2;
    FillRect(hdc, &TrayRc, gTrayState.hTrayBrush);

    ExpTaskDrawButtons(hdc, &rc);
    ExpTrayNotyPaint(hdc, &TrayRc);

    EndPaint(hWnd, &ps);
}

static
LRESULT 
CALLBACK
ExpTrayWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
        {
            RtlZeroMemory(&gTrayState, sizeof(gTrayState));
            gTrayState.hWnd = hWnd;

            ExpTrayInitGdi(&gTrayState);

            SetTaskmanWindow(hWnd);
            RegisterShellHookWindow(hWnd);

            gTrayState.hStartBtn = CreateWindowExA(
                WS_EX_TOOLWINDOW,
                "BUTTON",
                "Start",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                4,
                3,
                64,
                EXP_TASKBAR_HEIGHT - 6,
                hWnd,
                (HMENU)(ULONG_PTR)EXP_IDC_START_BUTTON,
                NULL,
                NULL
            );

            SetTimer(hWnd, EXP_IDT_SHELL_TICK, 1000, NULL);

            ExpTaskInit(gTrayState.hWnd);
            ExpTrayNotyInit(gTrayState.hWnd);
            ExpStartMenuInit(GetModuleHandleA(NULL), gTrayState.hWnd);
            return 0;
        }

        case WM_DRAWITEM:
            ExpTrayOnDrawItem((PDRAWITEMSTRUCT)lParam);
            return TRUE;

        case WM_SHELLHOOKMESSAGE:
        {
            ExpTaskOnShellHook(wParam, (HWND)lParam);
            
            return 0;
        }

        case WM_COPYDATA:
        {
            return ExpTrayNotyOnCopyData((HWND)wParam, (PCOPYDATASTRUCT)lParam) ? TRUE : FALSE;
        }

        case WM_PAINT:
            ExpTrayOnPaint(hWnd);
            return 0;

        case WM_LBUTTONDOWN:
        {
            POINT pt;
            pt.x = (SHORT)LOWORD(lParam);
            pt.y = (SHORT)HIWORD(lParam);
            UNREFERENCED_PARAMETER(pt);

            ExpTaskOnClick(hWnd, pt);
            return 0;
        }

        case WM_COMMAND:
        {
            if (LOWORD(wParam) == EXP_IDC_START_BUTTON)
            {
                ExpStartMenuToggle(hWnd);
            }
            return 0;
        }

        case WM_TIMER:
        {
            if (wParam == EXP_IDT_SHELL_TICK)
            {
                ExpTrayNotyOnTick(hWnd);
            }
            return 0;
        }

        case WM_CLOSE:
            /* Standar shell: Alt+F4 tidak menutup taskbar */
            return 0;

        case WM_DESTROY:
            KillTimer(hWnd, EXP_IDT_SHELL_TICK);
            DeregisterShellHookWindow(hWnd);
            SetTaskmanWindow(NULL);
            ExpTaskCleanup();
            ExpTrayNotyCleanup();
            ExpTrayCleanupGdi(&gTrayState);
            ExpStartMenuCleanup();
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* PUBLIC *****************************************************************/

HWND
WINAPI
ExpCreateTrayWindow(
    IN HINSTANCE hInstance
)
{
    if (FindWindowExA(NULL, NULL, "Shell_TrayWnd", NULL) != NULL)
    {
        DPRINT("Existing Shell_TrayWnd found!");
        return NULL;
    }

    INT ScreenW = GetSystemMetrics(SM_CXSCREEN);
    INT ScreenH = GetSystemMetrics(SM_CYSCREEN);
    if (ScreenW <= 0) ScreenW = 800;
    if (ScreenH <= 0) ScreenH = 600;

    WNDCLASS wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.Style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = ExpTrayWndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszClassName = "Shell_TrayWnd";

    if (!RegisterClassA((const WNDCLASSA *)&wc))
    {
        return NULL;
    }

    HWND hTrayWnd = CreateWindowExA(
        0,
        "Shell_TrayWnd",
        "",
        WS_POPUP | WS_VISIBLE,
        0,
        ScreenH - EXP_TASKBAR_HEIGHT,
        ScreenW,
        EXP_TASKBAR_HEIGHT,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!hTrayWnd)
    {
        return NULL;
    }

    ShowWindow(hTrayWnd, SW_SHOW);
    return hTrayWnd;
}

/* EOF */