/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : traynoty.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Tray Notification
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <explorer.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file traynoty.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _EXP_TRAY_NOTY_STATE {
    HWND       hTrayWnd;
    HPEN       hPenBorderDark;
    HPEN       hPenBorderLight;
    HPEN       hPenTopLight;
    SYSTEMTIME LastTime;
    CHAR       ClockText[16];
    ULONGLONG  LastTick64;
    BOOL       HasActiveAlert;
    ULONGLONG  AlertExpireTick;
} EXP_TRAY_NOTY_STATE, *PEXP_TRAY_NOTY_STATE;

static EXP_TRAY_NOTY_STATE gNotyState;

/* PRIVATE ****************************************************************/

static
VOID
ExpTrayNotyFormatClock(
    IN const SYSTEMTIME *pTime,
    OUT PCHAR pBuf
)
{
    INT  Hour12 = pTime->wHour % 12;
    BOOL IsPm   = (pTime->wHour >= 12);
    INT  Pos    = 0;

    if (Hour12 == 0)
    {
        Hour12 = 12;
    }

    if (Hour12 >= 10)
    {
        pBuf[Pos++] = (CHAR)('0' + (Hour12 / 10));
    }
    pBuf[Pos++] = (CHAR)('0' + (Hour12 % 10));
    pBuf[Pos++] = ':';
    pBuf[Pos++] = (CHAR)('0' + (pTime->wMinute / 10));
    pBuf[Pos++] = (CHAR)('0' + (pTime->wMinute % 10));
    pBuf[Pos++] = ' ';
    pBuf[Pos++] = IsPm ? 'P' : 'A';
    pBuf[Pos++] = 'M';
    pBuf[Pos]   = '\0';
}

static
VOID
ExpTrayNotyInvalidate(VOID)
{
    if (!gNotyState.hTrayWnd)
    {
        return;
    }

    RECT rc;
    GetClientRect(gNotyState.hTrayWnd, &rc);
    rc.left = rc.right - EXP_TRAY_WIDTH;
    rc.top  = 2;

    if (rc.right > rc.left)
    {
        InvalidateRect(gNotyState.hTrayWnd, &rc, FALSE);
    }
}

/* PUBLIC *****************************************************************/

VOID
ExpTrayNotyInit(IN HWND hTrayWnd)
{
    RtlZeroMemory(&gNotyState, sizeof(gNotyState));
    gNotyState.hTrayWnd        = hTrayWnd;
    gNotyState.hPenBorderDark  = CreatePen(PS_SOLID, 1, RGB(12, 89, 185));
    gNotyState.hPenBorderLight = CreatePen(PS_SOLID, 1, RGB(66, 166, 255));
    gNotyState.hPenTopLight    = CreatePen(PS_SOLID, 1, RGB(54, 154, 252));
    gNotyState.LastTick64      = GetTickCount64();

    GetLocalTime(&gNotyState.LastTime);
    ExpTrayNotyFormatClock(&gNotyState.LastTime, gNotyState.ClockText);
}

VOID
ExpTrayNotyCleanup(VOID)
{
    if (gNotyState.hPenBorderDark)  DeleteObject(gNotyState.hPenBorderDark);
    if (gNotyState.hPenBorderLight) DeleteObject(gNotyState.hPenBorderLight);
    if (gNotyState.hPenTopLight)    DeleteObject(gNotyState.hPenTopLight);

    RtlZeroMemory(&gNotyState, sizeof(gNotyState));
}

VOID
ExpTrayNotyOnTick(IN HWND hWnd)
{
    SYSTEMTIME Now;
    ULONGLONG  NowTick    = GetTickCount64();
    BOOL       NeedRedraw = FALSE;

    UNREFERENCED_PARAMETER(hWnd);

    // GetLocalTime(&Now);

    if (Now.wMinute != gNotyState.LastTime.wMinute ||
        Now.wHour   != gNotyState.LastTime.wHour)
    {
        gNotyState.LastTime = Now;
        ExpTrayNotyFormatClock(&Now, gNotyState.ClockText);
        NeedRedraw = TRUE;
    }

    if (gNotyState.HasActiveAlert && NowTick >= gNotyState.AlertExpireTick)
    {
        gNotyState.HasActiveAlert = FALSE;
        NeedRedraw = TRUE;
    }

    gNotyState.LastTick64 = NowTick;

    if (NeedRedraw)
    {
        ExpTrayNotyInvalidate();
    }
}

VOID
ExpTrayNotyPaint(
    IN HDC         hdc,
    IN const RECT *pTrayRc
)
{
    HPEN hOldPen;
    RECT ClockRc;

    if (!pTrayRc) return;

    /* Separator kiri & highlight atas ala Luna */
    hOldPen = (HPEN)SelectObject(hdc, gNotyState.hPenBorderDark);
    MoveToEx(hdc, pTrayRc->left, pTrayRc->top, NULL);
    LineTo(hdc, pTrayRc->left, pTrayRc->bottom);

    SelectObject(hdc, gNotyState.hPenBorderLight);
    MoveToEx(hdc, pTrayRc->left + 1, pTrayRc->top, NULL);
    LineTo(hdc, pTrayRc->left + 1, pTrayRc->bottom);

    SelectObject(hdc, gNotyState.hPenTopLight);
    MoveToEx(hdc, pTrayRc->left + 1, pTrayRc->top, NULL);
    LineTo(hdc, pTrayRc->right, pTrayRc->top);
    SelectObject(hdc, hOldPen);

    /* Teks jam RTC lokal */
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    ClockRc = *pTrayRc;
    ClockRc.left += 4;
    DrawTextA(hdc, gNotyState.ClockText, -1, &ClockRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

BOOL
ExpTrayNotyOnCopyData(
    IN HWND            hSenderWnd,
    IN PCOPYDATASTRUCT pCds
)
{
    UNREFERENCED_PARAMETER(hSenderWnd);

    if (!pCds || pCds->dwData != EXP_TRAY_NOTIFY_DATA || !pCds->lpData)
    {
        return FALSE;
    }

    /* TODO: Unpack NOTIFYICONDATAA dan simpan slot ikon setelah DrawIconEx siap */
    ExpTrayNotyInvalidate();
    return TRUE;
}

/* EOF */