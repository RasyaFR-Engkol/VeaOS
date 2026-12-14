/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : taskswnd.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Task Switcher
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <explorer.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file taskswnd.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _EXP_TASK_ITEM {
    HWND hWnd;
    CHAR Title[64];
} EXP_TASK_ITEM, *PEXP_TASK_ITEM;

typedef struct _EXP_TASK_STATE {
    HWND          hTrayWnd;
    HWND          hActiveWnd;
    INT           Count;
    EXP_TASK_ITEM Items[EXP_MAX_TASKBAR_ITEMS];
    HBRUSH        hBrushNormal;
    HBRUSH        hBrushActive;
    HPEN          hPenLight;
    HPEN          hPenDark;
} EXP_TASK_STATE, *PEXP_TASK_STATE;

static EXP_TASK_STATE gTaskState;

/* PRIVATE ****************************************************************/

static VOID
ExpTaskInvalidateArea(
    VOID
)
{
    if (!gTaskState.hTrayWnd)
    {
        return;
    }

    RECT rc;
    GetClientRect(gTaskState.hTrayWnd, &rc);
    rc.left  = EXP_TASK_AREA_LEFT;
    rc.right = rc.right - EXP_TRAY_WIDTH;

    if (rc.right > rc.left)
    {
        InvalidateRect(gTaskState.hTrayWnd, &rc, FALSE);
    }
}

static INT
ExpTaskFindIndex(
    IN HWND hWnd
)
{
    for (INT i = 0; i < gTaskState.Count; i++)
    {
        if (gTaskState.Items[i].hWnd == hWnd)
        {
            return i;
        }
    }
    return -1;
}

static BOOL
ExpTaskGetButtonRect(
    IN  INT         Index,
    IN  const RECT *pBarRect,
    OUT RECT       *pBtnRect
)
{
    if (!pBarRect || !pBtnRect || gTaskState.Count <= 0 ||
        Index < 0 || Index >= gTaskState.Count)
    {
        return FALSE;
    }

    INT AreaLeft  = EXP_TASK_AREA_LEFT;
    INT AreaRight = pBarRect->right - EXP_TRAY_WIDTH;
    INT AvailW    = AreaRight - AreaLeft;
    if (AvailW <= 20)
    {
        return FALSE;
    }

    INT TotalGaps = (gTaskState.Count - 1) * EXP_TASK_BTN_GAP;
    INT BtnW      = (AvailW - TotalGaps) / gTaskState.Count;
    if (BtnW > EXP_TASK_BTN_MAX_WIDTH)
    {
        BtnW = EXP_TASK_BTN_MAX_WIDTH;
    }
    if (BtnW < 24)
    {
        BtnW = 24;
    }

    pBtnRect->left   = AreaLeft + Index * (BtnW + EXP_TASK_BTN_GAP);
    pBtnRect->right  = pBtnRect->left + BtnW;
    pBtnRect->top    = pBarRect->top + 4;
    pBtnRect->bottom = pBarRect->bottom - 3;

    return (pBtnRect->left < AreaRight);
}

static VOID
ExpTaskAddOrUpdate(
    IN HWND hWnd
)
{
    if (!hWnd || hWnd == gTaskState.hTrayWnd)
    {
        return;
    }

    INT Idx = ExpTaskFindIndex(hWnd);
    if (Idx < 0)
    {
        if (gTaskState.Count >= EXP_MAX_TASKBAR_ITEMS)
        {
            return;
        }
        Idx = gTaskState.Count++;
        gTaskState.Items[Idx].hWnd = hWnd;
    }

    RtlZeroMemory(gTaskState.Items[Idx].Title, sizeof(gTaskState.Items[Idx].Title));
    if (GetWindowTextA(hWnd, gTaskState.Items[Idx].Title,
                       sizeof(gTaskState.Items[Idx].Title)) == 0)
    {
        RtlCopyMemory(gTaskState.Items[Idx].Title, "Application", sizeof("Application"));
    }

    ExpTaskInvalidateArea();
}

static VOID
ExpTaskRemove(
    IN HWND hWnd
)
{
    INT Idx = ExpTaskFindIndex(hWnd);
    if (Idx < 0)
    {
        return;
    }

    for (INT i = Idx; i < gTaskState.Count - 1; i++)
    {
        gTaskState.Items[i] = gTaskState.Items[i + 1];
    }
    gTaskState.Count--;

    if (gTaskState.hActiveWnd == hWnd)
    {
        gTaskState.hActiveWnd = NULL;
    }

    ExpTaskInvalidateArea();
}

static
BOOLEAN
CALLBACK
ExpTaskEnumWindowsProc(
    IN HWND   hWnd,
    IN LPARAM lParam
)
{
    UNREFERENCED_PARAMETER(lParam);

    LONG Style   = GetWindowLongA(hWnd, GWL_STYLE);
    LONG ExStyle = GetWindowLongA(hWnd, GWL_EXSTYLE);

    if (hWnd == gTaskState.hTrayWnd || (Style & WS_CHILD) || !(Style & WS_VISIBLE))
    {
        return TRUE;
    }

    if (!(ExStyle & WS_EX_APPWINDOW))
    {
        if ((ExStyle & WS_EX_TOOLWINDOW) || GetWindow(hWnd, GW_OWNER) != NULL)
        {
            return TRUE;
        }
    }

    ExpTaskAddOrUpdate(hWnd);
    return TRUE;
}

static VOID
ExpTaskHandleButtonClick(
    IN INT Idx
)
{
    if (Idx < 0 || Idx >= gTaskState.Count)
    {
        return;
    }

    HWND hTarget = gTaskState.Items[Idx].hWnd;
    LONG Style   = GetWindowLongA(hTarget, GWL_STYLE);

    if (Style & WS_MINIMIZE)
    {
        ShowWindow(hTarget, SW_RESTORE);
        SetForegroundWindow(hTarget);
        gTaskState.hActiveWnd = hTarget;
    }
    else if (gTaskState.hActiveWnd != hTarget)
    {
        SetForegroundWindow(hTarget);
        gTaskState.hActiveWnd = hTarget;
    }
    else
    {
        ShowWindow(hTarget, SW_MINIMIZE);
        gTaskState.hActiveWnd = NULL;
    }

    ExpTaskInvalidateArea();
}

/* PUBLIC *****************************************************************/

VOID
WINAPI
ExpTaskInit(IN HWND hTrayWnd)
{
    RtlZeroMemory(&gTaskState, sizeof(gTaskState));
    gTaskState.hTrayWnd     = hTrayWnd;
    gTaskState.hBrushNormal = CreateSolidBrush(RGB(60, 132, 243));
    gTaskState.hBrushActive = CreateSolidBrush(RGB(25, 82, 185));
    gTaskState.hPenLight    = CreatePen(PS_SOLID, 1, RGB(114, 174, 255));
    gTaskState.hPenDark     = CreatePen(PS_SOLID, 1, RGB(20, 62, 148));

    EnumWindows(ExpTaskEnumWindowsProc, 0);
    gTaskState.hActiveWnd = GetForegroundWindow();
}

VOID
ExpTaskCleanup(
    VOID
)
{
    if (gTaskState.hBrushNormal) DeleteObject(gTaskState.hBrushNormal);
    if (gTaskState.hBrushActive) DeleteObject(gTaskState.hBrushActive);
    if (gTaskState.hPenLight)    DeleteObject(gTaskState.hPenLight);
    if (gTaskState.hPenDark)     DeleteObject(gTaskState.hPenDark);

    RtlZeroMemory(&gTaskState, sizeof(gTaskState));
}

VOID
ExpTaskOnShellHook(
    IN WPARAM wParam,
    IN HWND   hTargetWnd
)
{
    switch (wParam)
    {
        case HSHELL_WINDOWCREATED:
        case HSHELL_REDRAW:
            ExpTaskAddOrUpdate(hTargetWnd);
            break;

        case HSHELL_WINDOWDESTROYED:
            ExpTaskRemove(hTargetWnd);
            break;

        case HSHELL_WINDOWACTIVATED:
            if (hTargetWnd != NULL && hTargetWnd != gTaskState.hTrayWnd)
            {
                gTaskState.hActiveWnd = hTargetWnd;
                if (ExpTaskFindIndex(hTargetWnd) >= 0)
                {
                    /* Activation follows window setup; refresh its cached caption. */
                    ExpTaskAddOrUpdate(hTargetWnd);
                }
            }
            else if (gTaskState.hActiveWnd != NULL &&
                     (GetWindowLongA(gTaskState.hActiveWnd, GWL_STYLE) & WS_MINIMIZE))
            {
                gTaskState.hActiveWnd = NULL;
            }
            ExpTaskInvalidateArea();
            break;
    }
}

VOID
ExpTaskDrawButtons(
    IN HDC         hdc,
    IN const RECT *pBarRect
)
{
    if (gTaskState.Count <= 0)
    {
        return;
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    for (INT i = 0; i < gTaskState.Count; i++)
    {
        RECT BtnRc;
        if (!ExpTaskGetButtonRect(i, pBarRect, &BtnRc))
        {
            break;
        }

        BOOL IsActive = (gTaskState.Items[i].hWnd == gTaskState.hActiveWnd);

        /* 1. Isi background tombol */
        FillRect(hdc, &BtnRc, IsActive ? gTaskState.hBrushActive : gTaskState.hBrushNormal);

        /* 2. Bevel 3D ala Luna */
        HPEN hOldPen = (HPEN)SelectObject(hdc, IsActive ? gTaskState.hPenDark : gTaskState.hPenLight);
        MoveToEx(hdc, BtnRc.left, BtnRc.bottom - 1, NULL);
        LineTo(hdc, BtnRc.left, BtnRc.top);
        LineTo(hdc, BtnRc.right - 1, BtnRc.top);

        SelectObject(hdc, IsActive ? gTaskState.hPenLight : gTaskState.hPenDark);
        MoveToEx(hdc, BtnRc.right - 1, BtnRc.top, NULL);
        LineTo(hdc, BtnRc.right - 1, BtnRc.bottom - 1);
        LineTo(hdc, BtnRc.left, BtnRc.bottom - 1);
        SelectObject(hdc, hOldPen);

        /* 3. Potong teks judul sesuai lebar tombol */
        CHAR DisplayTitle[64];
        INT MaxChars = (BtnRc.right - BtnRc.left - 14) / 8;
        if (MaxChars < 1) MaxChars = 1;
        if (MaxChars > (INT)sizeof(DisplayTitle) - 1) MaxChars = (INT)sizeof(DisplayTitle) - 1;

        INT Len = 0;
        while (gTaskState.Items[i].Title[Len] != '\0' && Len < MaxChars)
        {
            DisplayTitle[Len] = gTaskState.Items[i].Title[Len];
            Len++;
        }
        DisplayTitle[Len] = '\0';

        RECT TextRc = BtnRc;
        TextRc.left += IsActive ? 9 : 8;
        TextRc.top  += IsActive ? 1 : 0;
        DrawTextA(hdc, DisplayTitle, -1, &TextRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

VOID
ExpTaskOnClick(
    IN HWND  hTrayWnd,
    IN POINT pt
)
{
    RECT rc;
    GetClientRect(hTrayWnd, &rc);

    for (INT i = 0; i < gTaskState.Count; i++)
    {
        RECT BtnRc;
        if (ExpTaskGetButtonRect(i, &rc, &BtnRc) && PtInRect(&BtnRc, pt))
        {
            ExpTaskHandleButtonClick(i);
            break;
        }
    }
}

/* EOF */