/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : scrollbar.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Scroll bar on userapi
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include <userapi_priv.h>
#include "gdiapi.h"
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 12-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file scrollbar.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define SB_TIMER_REPEAT     1
#define SB_MIN_THUMB_PX     12

#define SB_PART_NONE        0
#define SB_PART_LINE_UP     1
#define SB_PART_PAGE_UP     2
#define SB_PART_THUMB       3
#define SB_PART_PAGE_DOWN   4
#define SB_PART_LINE_DOWN   5

#define CLR_SB_FACE         RGB(212, 208, 200)
#define CLR_SB_TRACK        RGB(234, 232, 227)
#define CLR_SB_TRACK_PRESS  RGB(128, 128, 128)
#define CLR_SB_LIGHT        RGB(255, 255, 255)
#define CLR_SB_SHADOW       RGB(128, 128, 128)
#define CLR_SB_DKSHADOW     RGB(64, 64, 64)
#define CLR_SB_ARROW        RGB(0, 0, 0)
#define CLR_SB_ARROW_DIS    RGB(128, 128, 128)

typedef struct _SCROLLBAR_STATE
{
    BOOL    IsVertical;
    INT     nMin;
    INT     nMax;
    UINT    nPage;
    INT     nPos;
    INT     nTrackPos;
    UINT    DisableFlags;

    /* State interaksi mouse */
    INT     PressedPart;
    INT     HotPart;
    INT     DragStartMouse;     /* Koordinat mouse saat mulai drag thumb */
    INT     DragStartPos;       /* nPos saat mulai drag thumb */
} SCROLLBAR_STATE, *PSCROLLBAR_STATE;

typedef struct _SB_GEOMETRY
{
    RECT    rcClient;
    RECT    rcBtnUp;            /* Tombol atas / kiri */
    RECT    rcBtnDown;          /* Tombol bawah / kanan */
    RECT    rcTrack;            /* Area lintasan di antara 2 tombol */
    RECT    rcThumb;            /* Kotak thumb yang bisa digeser */
    BOOL    ThumbVisible;
    INT     TrackLen;           /* Panjang lintasan dalam pixel */
    INT     ThumbLen;           /* Panjang thumb dalam pixel */
} SB_GEOMETRY, *PSB_GEOMETRY;

/* PRIVATE ****************************************************************/

static INT
SbpClampPos(
    IN PSCROLLBAR_STATE St,
    IN INT              Pos
)
{
    INT MaxEffective = St->nMax;
    if (St->nPage > 1)
    {
        MaxEffective = St->nMax - (INT)St->nPage + 1;
        if (MaxEffective < St->nMin)
        {
            MaxEffective = St->nMin;
        }
    }

    if (Pos < St->nMin) return St->nMin;
    if (Pos > MaxEffective) return MaxEffective;
    return Pos;
}

static VOID
SbpCalcGeometryRect(
    IN  const RECT       *prcBounds,
    IN  PSCROLLBAR_STATE  St,
    OUT PSB_GEOMETRY      Geo
)
{
    RtlZeroMemory(Geo, sizeof(SB_GEOMETRY));
    Geo->rcClient = *prcBounds;

    INT L = prcBounds->left;
    INT T = prcBounds->top;
    INT R = prcBounds->right;
    INT B = prcBounds->bottom;
    INT W = R - L;
    INT H = B - T;
    if (W <= 0 || H <= 0)
    {
        return;
    }

    if (St->IsVertical)
    {
        INT BtnH = (H >= W * 2) ? W : (H / 2);

        Geo->rcBtnUp   = (RECT){ L, T, R, T + BtnH };
        Geo->rcBtnDown = (RECT){ L, B - BtnH, R, B };
        Geo->rcTrack   = (RECT){ L, T + BtnH, R, B - BtnH };
        Geo->TrackLen  = Geo->rcTrack.bottom - Geo->rcTrack.top;
    }
    else
    {
        INT BtnW = (W >= H * 2) ? H : (W / 2);

        Geo->rcBtnUp   = (RECT){ L, T, L + BtnW, B };
        Geo->rcBtnDown = (RECT){ R - BtnW, T, R, B };
        Geo->rcTrack   = (RECT){ L + BtnW, T, R - BtnW, B };
        Geo->TrackLen  = Geo->rcTrack.right - Geo->rcTrack.left;
    }

    INT Span = St->nMax - St->nMin + 1;
    BOOL DisabledAll = ((St->DisableFlags & ESB_DISABLE_BOTH) == ESB_DISABLE_BOTH);

    if (Geo->TrackLen < SB_MIN_THUMB_PX || Span <= 1 || DisabledAll ||
        (St->nPage > 0 && (INT)St->nPage >= Span))
    {
        Geo->ThumbVisible = FALSE;
        return;
    }

    Geo->ThumbVisible = TRUE;

    if (St->nPage > 0)
    {
        Geo->ThumbLen = (Geo->TrackLen * (INT)St->nPage) / Span;
    }
    else
    {
        Geo->ThumbLen = St->IsVertical ? W : H;
    }

    if (Geo->ThumbLen < SB_MIN_THUMB_PX) Geo->ThumbLen = SB_MIN_THUMB_PX;
    if (Geo->ThumbLen > Geo->TrackLen)  Geo->ThumbLen = Geo->TrackLen;

    INT MaxPos = Span - ((St->nPage > 0) ? (INT)St->nPage : 1);
    if (MaxPos < 1) MaxPos = 1;

    INT ActivePos = (St->PressedPart == SB_PART_THUMB) ? St->nTrackPos : St->nPos;
    INT RelPos    = ActivePos - St->nMin;
    if (RelPos < 0) RelPos = 0;
    if (RelPos > MaxPos) RelPos = MaxPos;

    INT MovablePx = Geo->TrackLen - Geo->ThumbLen;
    INT ThumbOff  = (MovablePx > 0) ? ((RelPos * MovablePx) / MaxPos) : 0;

    if (St->IsVertical)
    {
        Geo->rcThumb.left   = L;
        Geo->rcThumb.top    = Geo->rcTrack.top + ThumbOff;
        Geo->rcThumb.right  = R;
        Geo->rcThumb.bottom = Geo->rcThumb.top + Geo->ThumbLen;
    }
    else
    {
        Geo->rcThumb.left   = Geo->rcTrack.left + ThumbOff;
        Geo->rcThumb.top    = T;
        Geo->rcThumb.right  = Geo->rcThumb.left + Geo->ThumbLen;
        Geo->rcThumb.bottom = B;
    }
}

static VOID
SbpCalcGeometry(
    IN  HWND             hWnd,
    IN  PSCROLLBAR_STATE St,
    OUT PSB_GEOMETRY     Geo
)
{
    RECT rcClient;
    GetClientRect(hWnd, &rcClient);
    SbpCalcGeometryRect(&rcClient, St, Geo);
}

static INT
SbpHitTest(
    IN PSB_GEOMETRY Geo,
    IN POINT        pt
)
{
    if (!PtInRect(&Geo->rcClient, pt))
    {
        return SB_PART_NONE;
    }
    if (PtInRect(&Geo->rcBtnUp, pt))
    {
        return SB_PART_LINE_UP;
    }
    if (PtInRect(&Geo->rcBtnDown, pt))
    {
        return SB_PART_LINE_DOWN;
    }
    if (Geo->ThumbVisible)
    {
        if (PtInRect(&Geo->rcThumb, pt))
        {
            return SB_PART_THUMB;
        }
        if (pt.y < Geo->rcThumb.top || pt.x < Geo->rcThumb.left)
        {
            return SB_PART_PAGE_UP;
        }
        return SB_PART_PAGE_DOWN;
    }
    return SB_PART_NONE;
}

static VOID
SbpDraw3DBox(
    IN HDC         hdc,
    IN const RECT *rc,
    IN BOOL        Sunken
)
{
    HBRUSH hFace = CreateSolidBrush(CLR_SB_FACE);
    FillRect(hdc, rc, hFace);
    DeleteObject(hFace);

    if (Sunken)
    {
        HPEN hShadow = CreatePen(PS_SOLID, 1, CLR_SB_SHADOW);
        HPEN hOld    = (HPEN)SelectObject(hdc, hShadow);
        MoveToEx(hdc, rc->left, rc->bottom - 1, NULL);
        LineTo(hdc, rc->left, rc->top);
        LineTo(hdc, rc->right - 1, rc->top);
        LineTo(hdc, rc->right - 1, rc->bottom - 1);
        LineTo(hdc, rc->left, rc->bottom - 1);
        SelectObject(hdc, hOld);
        DeleteObject(hShadow);
        return;
    }

    HPEN hLight  = CreatePen(PS_SOLID, 1, CLR_SB_LIGHT);
    HPEN hShadow = CreatePen(PS_SOLID, 1, CLR_SB_SHADOW);
    HPEN hDark   = CreatePen(PS_SOLID, 1, CLR_SB_DKSHADOW);
    HPEN hOld    = (HPEN)SelectObject(hdc, hLight);

    /* Top-left putih */
    MoveToEx(hdc, rc->left, rc->bottom - 1, NULL);
    LineTo(hdc, rc->left, rc->top);
    LineTo(hdc, rc->right - 1, rc->top);

    /* Bottom-right dark */
    SelectObject(hdc, hDark);
    MoveToEx(hdc, rc->right - 1, rc->top, NULL);
    LineTo(hdc, rc->right - 1, rc->bottom - 1);
    LineTo(hdc, rc->left, rc->bottom - 1);

    /* Inner bottom-right shadow */
    SelectObject(hdc, hShadow);
    MoveToEx(hdc, rc->right - 2, rc->top + 1, NULL);
    LineTo(hdc, rc->right - 2, rc->bottom - 2);
    LineTo(hdc, rc->left + 1, rc->bottom - 2);

    SelectObject(hdc, hOld);
    DeleteObject(hLight);
    DeleteObject(hShadow);
    DeleteObject(hDark);
}

static VOID
SbpDrawArrow(
    IN HDC         hdc,
    IN const RECT *rc,
    IN BOOL        IsVertical,
    IN BOOL        IsUpOrLeft,
    IN BOOL        Pressed,
    IN BOOL        Disabled
)
{
    SbpDraw3DBox(hdc, rc, Pressed);

    INT cx  = (rc->left + rc->right) / 2 + (Pressed ? 1 : 0);
    INT cy  = (rc->top + rc->bottom) / 2 + (Pressed ? 1 : 0);
    INT sz  = 3;

    HPEN hPen = CreatePen(PS_SOLID, 1, Disabled ? CLR_SB_ARROW_DIS : CLR_SB_ARROW);
    HPEN hOld = (HPEN)SelectObject(hdc, hPen);

    /* Gambar segitiga kecil dengan garis horizontal/vertikal bertingkat */
    for (INT i = 0; i <= sz; i++)
    {
        if (IsVertical)
        {
            INT y = IsUpOrLeft ? (cy - (sz / 2) + i) : (cy + (sz / 2) - i);
            MoveToEx(hdc, cx - i, y, NULL);
            LineTo(hdc, cx + i + 1, y);
        }
        else
        {
            INT x = IsUpOrLeft ? (cx - (sz / 2) + i) : (cx + (sz / 2) - i);
            MoveToEx(hdc, x, cy - i, NULL);
            LineTo(hdc, x, cy + i + 1);
        }
    }

    SelectObject(hdc, hOld);
    DeleteObject(hPen);
}

static VOID
SbpNotifyParent(
    IN HWND hWnd,
    IN BOOL IsVertical,
    IN UINT Code,
    IN INT  Pos
)
{
    HWND hParent = GetParent(hWnd);
    if (!hParent)
    {
        return;
    }

    UINT Msg = IsVertical ? WM_VSCROLL : WM_HSCROLL;
    SendMessageA(hParent, Msg, MAKEWPARAM(Code, (WORD)Pos), (LPARAM)hWnd);
}

static VOID
SbpStepPart(
    IN HWND             hWnd,
    IN PSCROLLBAR_STATE St,
    IN INT              Part
)
{
    UINT Code = 0;
    switch (Part)
    {
        case SB_PART_LINE_UP:   Code = SB_LINEUP;   break;
        case SB_PART_LINE_DOWN: Code = SB_LINEDOWN; break;
        case SB_PART_PAGE_UP:   Code = SB_PAGEUP;   break;
        case SB_PART_PAGE_DOWN: Code = SB_PAGEDOWN; break;
        default: return;
    }
    SbpNotifyParent(hWnd, St->IsVertical, Code, 0);
}

static VOID
SbpRenderScrollBar(
    IN HDC              hdc,
    IN const RECT      *prcBounds,
    IN PSCROLLBAR_STATE St
)
{
    SB_GEOMETRY Geo;
    SbpCalcGeometryRect(prcBounds, St, &Geo);

    /* 1. Gambar Track */
    HBRUSH hTrk = CreateSolidBrush(CLR_SB_TRACK);
    FillRect(hdc, &Geo.rcTrack, hTrk);
    DeleteObject(hTrk);

    /* Highlight gelap di bagian track yang sedang ditekan */
    if (Geo.ThumbVisible &&
        (St->PressedPart == SB_PART_PAGE_UP || St->PressedPart == SB_PART_PAGE_DOWN))
    {
        RECT rcPress = Geo.rcTrack;
        if (St->PressedPart == SB_PART_PAGE_UP)
        {
            if (St->IsVertical) rcPress.bottom = Geo.rcThumb.top;
            else                rcPress.right  = Geo.rcThumb.left;
        }
        else
        {
            if (St->IsVertical) rcPress.top  = Geo.rcThumb.bottom;
            else                rcPress.left = Geo.rcThumb.right;
        }
        HBRUSH hDarkTrk = CreateSolidBrush(CLR_SB_TRACK_PRESS);
        FillRect(hdc, &rcPress, hDarkTrk);
        DeleteObject(hDarkTrk);
    }

    /* 2. Gambar 2 Tombol Panah */
    BOOL DisUp   = ((St->DisableFlags & ESB_DISABLE_UP) != 0);
    BOOL DisDown = ((St->DisableFlags & ESB_DISABLE_DOWN) != 0);

    SbpDrawArrow(hdc, &Geo.rcBtnUp, St->IsVertical, TRUE,
                 (St->PressedPart == SB_PART_LINE_UP) && !DisUp, DisUp);
    SbpDrawArrow(hdc, &Geo.rcBtnDown, St->IsVertical, FALSE,
                 (St->PressedPart == SB_PART_LINE_DOWN) && !DisDown, DisDown);

    /* 3. Gambar Thumb */
    if (Geo.ThumbVisible)
    {
        SbpDraw3DBox(hdc, &Geo.rcThumb, FALSE);
    }
}

LRESULT
CALLBACK
ScrollBarWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    PSCROLLBAR_STATE St = (PSCROLLBAR_STATE)GetWindowLongA(hWnd, GWL_USERDATA);

    switch (Msg)
    {
        case WM_NCCREATE:
        {
            LPCREATESTRUCTA cs = (LPCREATESTRUCTA)lParam;
            PSCROLLBAR_STATE NewSt = (PSCROLLBAR_STATE)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(SCROLLBAR_STATE));
            if (!NewSt)
            {
                return FALSE;
            }
            NewSt->IsVertical = ((cs->style & SBS_VERT) != 0);
            NewSt->nMin       = 0;
            NewSt->nMax       = 100;
            NewSt->nPage      = 0;
            NewSt->nPos       = 0;
            NewSt->nTrackPos  = 0;
            SetWindowLongA(hWnd, GWL_USERDATA, (LONG)(ULONG_PTR)NewSt);
            return TRUE;
        }

        case WM_NCDESTROY:
        {
            if (St)
            {
                HeapFree(GetProcessHeap(), 0, St);
                SetWindowLongA(hWnd, GWL_USERDATA, 0);
            }
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);

            if (St)
            {
                RECT rcClient;
                GetClientRect(hWnd, &rcClient);
                SbpRenderScrollBar(hdc, &rcClient, St);
            }

            EndPaint(hWnd, &ps);
            return 0;
        }

        case WM_LBUTTONDOWN:
        {
            if (!St) return 0;

            POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
            SB_GEOMETRY Geo;
            SbpCalcGeometry(hWnd, St, &Geo);

            INT Part = SbpHitTest(&Geo, pt);
            if (Part == SB_PART_NONE)
            {
                return 0;
            }

            if ((Part == SB_PART_LINE_UP && (St->DisableFlags & ESB_DISABLE_UP)) ||
                (Part == SB_PART_LINE_DOWN && (St->DisableFlags & ESB_DISABLE_DOWN)))
            {
                return 0;
            }

            SetCapture(hWnd);
            St->PressedPart = Part;
            InvalidateRect(hWnd, NULL, FALSE);

            if (Part == SB_PART_THUMB)
            {
                St->DragStartMouse = St->IsVertical ? pt.y : pt.x;
                St->DragStartPos   = St->nPos;
                St->nTrackPos      = St->nPos;
            }
            else
            {
                SbpStepPart(hWnd, St, Part);
                SetTimer(hWnd, SB_TIMER_REPEAT, 120, NULL);
            }
            return 0;
        }

        case WM_MOUSEMOVE:
        {
            if (!St || St->PressedPart != SB_PART_THUMB)
            {
                return 0;
            }

            POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
            SB_GEOMETRY Geo;
            SbpCalcGeometry(hWnd, St, &Geo);

            INT MovablePx = Geo.TrackLen - Geo.ThumbLen;
            if (MovablePx > 0)
            {
                INT CurMouse = St->IsVertical ? pt.y : pt.x;
                INT DeltaPx  = CurMouse - St->DragStartMouse;

                INT Span   = St->nMax - St->nMin + 1;
                INT MaxPos = Span - ((St->nPage > 0) ? (INT)St->nPage : 1);
                if (MaxPos < 1) MaxPos = 1;

                INT NewTrack = St->DragStartPos + ((DeltaPx * MaxPos) / MovablePx);
                NewTrack = SbpClampPos(St, NewTrack);

                if (NewTrack != St->nTrackPos)
                {
                    St->nTrackPos = NewTrack;
                    InvalidateRect(hWnd, NULL, FALSE);
                    SbpNotifyParent(hWnd, St->IsVertical, SB_THUMBTRACK, NewTrack);
                }
            }
            return 0;
        }

        case WM_LBUTTONUP:
        case WM_CANCELMODE:
        {
            if (!St || St->PressedPart == SB_PART_NONE)
            {
                return 0;
            }

            INT WasPart = St->PressedPart;
            St->PressedPart = SB_PART_NONE;

            KillTimer(hWnd, SB_TIMER_REPEAT);
            ReleaseCapture();
            InvalidateRect(hWnd, NULL, FALSE);

            if (WasPart == SB_PART_THUMB && Msg == WM_LBUTTONUP)
            {
                St->nPos = St->nTrackPos;
                SbpNotifyParent(hWnd, St->IsVertical, SB_THUMBPOSITION, St->nPos);
            }
            SbpNotifyParent(hWnd, St->IsVertical, SB_ENDSCROLL, 0);
            return 0;
        }

        case WM_TIMER:
        {
            if (St && wParam == SB_TIMER_REPEAT &&
                St->PressedPart != SB_PART_NONE && St->PressedPart != SB_PART_THUMB)
            {
                SbpStepPart(hWnd, St, St->PressedPart);
            }
            return 0;
        }

        case SBM_SETSCROLLINFO:
        {
            LPCSCROLLINFO lpsi = (LPCSCROLLINFO)lParam;
            if (!St || !lpsi || lpsi->cbSize < sizeof(SCROLLINFO))
            {
                return St ? St->nPos : 0;
            }

            if (lpsi->fMask & SIF_RANGE)
            {
                St->nMin = lpsi->nMin;
                St->nMax = lpsi->nMax;
            }
            if (lpsi->fMask & SIF_PAGE)
            {
                St->nPage = lpsi->nPage;
            }
            if (lpsi->fMask & SIF_POS)
            {
                St->nPos      = SbpClampPos(St, lpsi->nPos);
                St->nTrackPos = St->nPos;
            }

            if (wParam) /* fRedraw */
            {
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return St->nPos;
        }

        case SBM_GETSCROLLINFO:
        {
            LPSCROLLINFO lpsi = (LPSCROLLINFO)lParam;
            if (!St || !lpsi || lpsi->cbSize < sizeof(SCROLLINFO))
            {
                return FALSE;
            }

            if (lpsi->fMask & SIF_RANGE)
            {
                lpsi->nMin = St->nMin;
                lpsi->nMax = St->nMax;
            }
            if (lpsi->fMask & SIF_PAGE)
            {
                lpsi->nPage = St->nPage;
            }
            if (lpsi->fMask & SIF_POS)
            {
                lpsi->nPos = St->nPos;
            }
            if (lpsi->fMask & SIF_TRACKPOS)
            {
                lpsi->nTrackPos = St->nTrackPos;
            }
            return TRUE;
        }

        case SBM_SETPOS:
        {
            if (!St) return 0;
            INT OldPos    = St->nPos;
            St->nPos      = SbpClampPos(St, (INT)wParam);
            St->nTrackPos = St->nPos;
            if (lParam) InvalidateRect(hWnd, NULL, FALSE);
            return OldPos;
        }

        case SBM_GETPOS:
            return St ? St->nPos : 0;

        case SBM_SETRANGE:
        case SBM_SETRANGEREDRAW:
        {
            if (!St) return 0;
            INT OldPos = St->nPos;
            St->nMin   = (INT)wParam;
            St->nMax   = (INT)lParam;
            St->nPos   = SbpClampPos(St, St->nPos);
            if (Msg == SBM_SETRANGEREDRAW)
            {
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return OldPos;
        }

        case SBM_GETRANGE:
        {
            if (!St) return 0;
            if (wParam) *(PINT)wParam = St->nMin;
            if (lParam) *(PINT)lParam = St->nMax;
            return MAKELRESULT(St->nMin, St->nMax);
        }

        case SBM_ENABLE_ARROWS:
        {
            if (!St) return FALSE;
            if (St->DisableFlags == (UINT)wParam) return FALSE;
            St->DisableFlags = (UINT)wParam;
            InvalidateRect(hWnd, NULL, FALSE);
            return TRUE;
        }
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* PUBLIC *****************************************************************/

INT
WINAPI
SetScrollInfo(
    IN HWND          hWnd,
    IN INT           fnBar,
    IN LPCSCROLLINFO lpsi,
    IN BOOL          fRedraw
)
{
    if (fnBar == SB_CTL)
    {
        return (int)SendMessageA(hWnd, SBM_SETSCROLLINFO, (WPARAM)fRedraw, (LPARAM)lpsi);
    }
    return VeaUserSetScrollInfo(hWnd, fnBar, lpsi, (BOOLEAN)(fRedraw != 0));
}

BOOL
WINAPI
GetScrollInfo(
    IN     HWND         hWnd,
    IN     INT          fnBar,
    IN OUT LPSCROLLINFO lpsi
)
{
    if (fnBar == SB_CTL)
    {
        return (BOOL)SendMessageA(hWnd, SBM_GETSCROLLINFO, 0, (LPARAM)lpsi);
    }
    return VeaUserGetScrollInfo(hWnd, fnBar, lpsi);
}

BOOL
WINAPI
ShowScrollBar(
    IN HWND hWnd,
    IN INT wBar,
    IN BOOL bShow
)
{
    if (wBar == SB_CTL)
    {
        return ShowWindow(hWnd, bShow ? SW_SHOW : SW_HIDE);
    }
    return VeaUserShowScrollBar(hWnd, wBar, (BOOLEAN)(bShow != 0)) ? TRUE : FALSE;
}

INT
WINAPI
SetScrollPos(
    IN HWND hWnd,
    IN INT  nBar,
    IN INT  nPos,
    IN BOOL bRedraw
)
{
    if (nBar == SB_CTL)
    {
        return (INT)SendMessageA(hWnd, SBM_SETPOS, (WPARAM)nPos, (LPARAM)bRedraw);
    }

    /* SetScrollPos wajib me-return posisi LAMA, bukan posisi baru */
    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_POS;

    if (!GetScrollInfo(hWnd, nBar, &si))
    {
        return 0;
    }

    INT OldPos = si.nPos;
    si.nPos = nPos;
    SetScrollInfo(hWnd, nBar, &si, bRedraw);
    return OldPos;
}

INT
WINAPI
GetScrollPos(
    IN HWND hWnd,
    IN INT  nBar
)
{
    if (nBar == SB_CTL)
    {
        return (INT)SendMessageA(hWnd, SBM_GETPOS, 0, 0);
    }

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_POS;

    return GetScrollInfo(hWnd, nBar, &si) ? si.nPos : 0;
}

BOOL
WINAPI
SetScrollRange(
    IN HWND hWnd,
    IN INT  nBar,
    IN INT  nMinPos,
    IN INT  nMaxPos,
    IN BOOL bRedraw
)
{
    if (nBar == SB_CTL)
    {
        SendMessageA(hWnd, bRedraw ? SBM_SETRANGEREDRAW : SBM_SETRANGE, (WPARAM)nMinPos, (LPARAM)nMaxPos);
        return TRUE;
    }

    /* Cek validitas hWnd & nBar dulu lewat GetScrollInfo */
    SCROLLINFO checkSi;
    RtlZeroMemory(&checkSi, sizeof(checkSi));
    checkSi.cbSize = sizeof(SCROLLINFO);
    if (!GetScrollInfo(hWnd, nBar, &checkSi))
    {
        return FALSE;
    }

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_RANGE;
    si.nMin   = nMinPos;
    si.nMax   = nMaxPos;

    SetScrollInfo(hWnd, nBar, &si, bRedraw);
    return TRUE;
}

BOOL
WINAPI
GetScrollRange(
    IN  HWND hWnd,
    IN  INT  nBar,
    OUT PINT lpMinPos,
    OUT PINT lpMaxPos
)
{
    if (!lpMinPos || !lpMaxPos)
    {
        return FALSE;
    }

    if (nBar == SB_CTL)
    {
        SendMessageA(hWnd, SBM_GETRANGE, (WPARAM)lpMinPos, (LPARAM)lpMaxPos);
        return TRUE;
    }

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_RANGE;

    if (!GetScrollInfo(hWnd, nBar, &si))
    {
        return FALSE;
    }

    *lpMinPos = si.nMin;
    *lpMaxPos = si.nMax;
    return TRUE;
}

BOOL
WINAPI
EnableScrollBar(
    IN HWND hWnd,
    IN UINT wSBflags,
    IN UINT wArrows
)
{
    if (wSBflags == SB_CTL)
    {
        return (BOOL)SendMessageA(hWnd, SBM_ENABLE_ARROWS, (WPARAM)wArrows, 0);
    }
    return VeaUserEnableScrollBar(hWnd, wSBflags, wArrows) ? TRUE : FALSE;
}

VOID
UserDefDrawScrollBar(
    IN HWND hWnd,
    IN HDC  hdcWin,
    IN INT  nBar
)
{
    if (!hWnd || !hdcWin || (nBar != SB_VERT && nBar != SB_HORZ))
    {
        return;
    }

    RECT rcWin;
    if (!GetWindowRect(hWnd, &rcWin))
    {
        return;
    }

    LONG Style = GetWindowLongA(hWnd, GWL_STYLE);
    if ((nBar == SB_VERT && !(Style & WS_VSCROLL)) ||
        (nBar == SB_HORZ && !(Style & WS_HSCROLL)))
    {
        return;
    }

    BOOLEAN IsChild    = ((Style & WS_CHILD) != 0);
    BOOLEAN Borderless = ((Style & WS_POPUP) && ((Style & WS_CAPTION) != WS_CAPTION));

    LONG ClientL = 0;
    LONG ClientT = 0;
    LONG ClientR = rcWin.right - rcWin.left;
    LONG ClientB = rcWin.bottom - rcWin.top;

    if (!IsChild && !Borderless)
    {
        LONG TopInset = VEA_TITLE_HEIGHT;
        if (GetMenu(hWnd) != NULL)
        {
            TopInset += MENUBAR_HEIGHT;
        }

        ClientL += VEA_BORDER_GRAB;
        ClientT += TopInset;
        ClientR -= VEA_BORDER_GRAB;
        ClientB -= VEA_BORDER_GRAB;
    }

    LONG SbRight  = (Style & WS_VSCROLL) ? WND_SCROLLBAR_SIZE : 0;
    LONG SbBottom = (Style & WS_HSCROLL) ? WND_SCROLLBAR_SIZE : 0;
    ClientR -= SbRight;
    ClientB -= SbBottom;

    RECT rcBar;
    if (nBar == SB_VERT)
    {
        rcBar = (RECT){ ClientR, ClientT, ClientR + SbRight, ClientB };
    }
    else
    {
        rcBar = (RECT){ ClientL, ClientB, ClientR, ClientB + SbBottom };
    }

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_ALL;
    if (!GetScrollInfo(hWnd, nBar, &si))
    {
        si.nMin  = 0;
        si.nMax  = 100;
        si.nPage = 0;
        si.nPos  = 0;
    }

    SCROLLBAR_STATE St;
    RtlZeroMemory(&St, sizeof(St));
    St.IsVertical = (nBar == SB_VERT);
    St.nMin       = si.nMin;
    St.nMax       = si.nMax;
    St.nPage      = si.nPage;
    St.nPos       = si.nPos;
    St.nTrackPos  = si.nTrackPos;

    SbpRenderScrollBar(hdcWin, &rcBar, &St);

    /* Gambar kotak sudut mati jika kedua scrollbar aktif */
    if (SbRight > 0 && SbBottom > 0)
    {
        RECT rcCorner = { ClientR, ClientB, ClientR + SbRight, ClientB + SbBottom };
        HBRUSH hCorner = CreateSolidBrush(CLR_SB_FACE);
        FillRect(hdcWin, &rcCorner, hCorner);
        DeleteObject(hCorner);
    }
}

/* EOF */