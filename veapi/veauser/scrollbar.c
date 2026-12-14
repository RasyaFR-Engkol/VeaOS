/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : scrollbar.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Scrollbar implementation and handling
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 13-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file scrollbar.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
BOOLEAN
WndCopyScrollInfoFromCaller(
    OUT LPSCROLLINFO  Dest,
    IN  LPCSCROLLINFO Src
)
{
    if (!Dest || !Src)
    {
        return FALSE;
    }

    if (KeGetPreviousMode() == UserMode)
    {
        ULONG_PTR Start = (ULONG_PTR)Src;
        ULONG_PTR High  = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;
        if (Start >= High || sizeof(SCROLLINFO) > High - Start)
        {
            return FALSE;
        }

        _VEA_TRY
        {
            RtlCopyMemory(Dest, (PVOID)Src, sizeof(SCROLLINFO));
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(Dest, (PVOID)Src, sizeof(SCROLLINFO));
    }

    return (Dest->cbSize == sizeof(SCROLLINFO));
}

static
BOOLEAN
WndCopyScrollInfoToCaller(
    OUT LPSCROLLINFO  Dest,
    IN  LPCSCROLLINFO Src
)
{
    if (!Dest || !Src)
    {
        return FALSE;
    }

    if (KeGetPreviousMode() == UserMode)
    {
        ULONG_PTR Start = (ULONG_PTR)Dest;
        ULONG_PTR High  = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;
        if (Start >= High || sizeof(SCROLLINFO) > High - Start)
        {
            return FALSE;
        }

        _VEA_TRY
        {
            RtlCopyMemory(Dest, (PVOID)Src, sizeof(SCROLLINFO));
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(Dest, (PVOID)Src, sizeof(SCROLLINFO));
    }

    return TRUE;
}

/* PUBLIC *****************************************************************/

PWND_SB_INFO
VEAPI
WndEnsureScrollBarInfo(
    IN PWND_OBJECT Wnd
)
{
    if (!Wnd)
    {
        return NULL;
    }

    if (Wnd->pSBInfo != NULL)
    {
        return Wnd->pSBInfo;
    }

    PWND_SB_INFO Info = (PWND_SB_INFO)GDI_POOL_ALLOC(sizeof(WND_SB_INFO));
    if (!Info)
    {
        return NULL;
    }

    RtlZeroMemory(Info, sizeof(WND_SB_INFO));

    /* Standar Win32: default range 0..100 saat WS_VSCROLL/WS_HSCROLL dipasang di awal */
    Info->Vert.Max     = 100;
    Info->Vert.Visible = ((Wnd->Style & WS_VSCROLL) != 0);

    Info->Horz.Max     = 100;
    Info->Horz.Visible = ((Wnd->Style & WS_HSCROLL) != 0);

    KIRQL OldIrql;
    KsAcquireSpinLock(&gWindowListLock, &OldIrql);
    if (Wnd->pSBInfo == NULL)
    {
        Wnd->pSBInfo = Info;
        Info = NULL;
    }
    KsReleaseSpinLock(&gWindowListLock, OldIrql);

    if (Info != NULL)
    {
        GDI_POOL_FREE(Info);
    }

    return Wnd->pSBInfo;
}

INT
VEAPI
VeaUserSetScrollInfo(
    IN HWND          hWnd,
    IN INT           fnBar,
    IN LPCSCROLLINFO lpsi,
    IN BOOLEAN       fRedraw
)
{
    if (fnBar != SB_VERT && fnBar != SB_HORZ)
    {
        return 0;
    }

    SCROLLINFO LocalSi;
    if (!WndCopyScrollInfoFromCaller(&LocalSi, lpsi))
    {
        return 0;
    }

    PWND_OBJECT Wnd = WndLookupHandle(hWnd);
    if (!Wnd)
    {
        return 0;
    }

    if (Wnd->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        WndDereference(Wnd);
        return 0;
    }

    PWND_SB_INFO SbInfo = WndEnsureScrollBarInfo(Wnd);
    if (!SbInfo)
    {
        WndDereference(Wnd);
        return 0;
    }

    KIRQL OldIrql;
    KsAcquireSpinLock(&gWindowListLock, &OldIrql);

    PWND_SB_DATA Data = (fnBar == SB_VERT) ? &SbInfo->Vert : &SbInfo->Horz;
    ULONG StyleBit    = (fnBar == SB_VERT) ? WS_VSCROLL : WS_HSCROLL;
    BOOLEAN WasVis    = Data->Visible;

    if (LocalSi.fMask & SIF_RANGE)
    {
        Data->Min = LocalSi.nMin;
        Data->Max = (LocalSi.nMax >= LocalSi.nMin) ? LocalSi.nMax : LocalSi.nMin;
    }

    if (LocalSi.fMask & SIF_PAGE)
    {
        UINT MaxRange = (Data->Max >= Data->Min) ? (UINT)(Data->Max - Data->Min + 1) : 0;
        Data->Page = (LocalSi.nPage <= MaxRange) ? LocalSi.nPage : MaxRange;
    }

    if (LocalSi.fMask & SIF_POS)
    {
        Data->Pos = LocalSi.nPos;
    }

    /* Clamp nPos sesuai aturan resmi Win32: [nMin, nMax - max(nPage - 1, 0)] */
    INT MaxScrollPos = Data->Max;
    if (Data->Page > 1)
    {
        MaxScrollPos -= (INT)(Data->Page - 1);
    }
    if (MaxScrollPos < Data->Min)
    {
        MaxScrollPos = Data->Min;
    }

    if (Data->Pos < Data->Min)      Data->Pos = Data->Min;
    if (Data->Pos > MaxScrollPos)   Data->Pos = MaxScrollPos;
    Data->TrackPos = Data->Pos;

    /* Atur visibilitas otomatis jika range/page berubah */
    if (LocalSi.fMask & (SIF_RANGE | SIF_PAGE))
    {
        BOOLEAN NeedScroll = (Data->Max > Data->Min) &&
                             (Data->Page <= (UINT)(Data->Max - Data->Min));

        if (!NeedScroll && !(LocalSi.fMask & SIF_DISABLENOSCROLL))
        {
            Data->Visible = FALSE;
            Wnd->Style &= ~StyleBit;
        }
        else
        {
            Data->Visible = TRUE;
            Wnd->Style |= StyleBit;
            if (!NeedScroll)
            {
                Data->Flags |= ESB_DISABLE_BOTH;
            }
            else
            {
                Data->Flags &= ~ESB_DISABLE_BOTH;
            }
        }
    }
    else if (!Data->Visible)
    {
        Data->Visible = TRUE;
        Wnd->Style |= StyleBit;
    }

    INT ResultPos      = Data->Pos;
    BOOLEAN VisChanged = (WasVis != Data->Visible);

    if (fRedraw || VisChanged)
    {
        Wnd->NeedsPaint   = TRUE;
        Wnd->NeedsNcPaint = TRUE;
    }

    KsReleaseSpinLock(&gWindowListLock, OldIrql);

    /* Kalau scrollbar muncul/hilang, ukuran client area berubah -> kirim WM_SIZE baru */
    if (VisChanged)
    {
        WPARAM SizeType = SIZE_RESTORED;
        if (Wnd->Style & WS_MAXIMIZE)      SizeType = SIZE_MAXIMIZED;
        else if (Wnd->Style & WS_MINIMIZE) SizeType = SIZE_MINIMIZED;
        WndPostSizeAndMove(Wnd, SizeType);
    }

    if ((fRedraw || VisChanged) && (Wnd->Style & WS_VISIBLE))
    {
        MsgNotifyPaint(Wnd->OwnerThread);
    }

    WndDereference(Wnd);
    return ResultPos;
}

BOOLEAN
VEAPI
VeaUserGetScrollInfo(
    IN     HWND         hWnd,
    IN     INT          fnBar,
    IN OUT LPSCROLLINFO lpsi
)
{
    if (fnBar != SB_VERT && fnBar != SB_HORZ)
    {
        return FALSE;
    }

    SCROLLINFO LocalSi;
    if (!WndCopyScrollInfoFromCaller(&LocalSi, lpsi))
    {
        return FALSE;
    }

    PWND_OBJECT Wnd = WndLookupHandle(hWnd);
    if (!Wnd)
    {
        return FALSE;
    }

    KIRQL OldIrql;
    KsAcquireSpinLock(&gWindowListLock, &OldIrql);

    if (Wnd->pSBInfo != NULL)
    {
        PWND_SB_DATA Data = (fnBar == SB_VERT) ? &Wnd->pSBInfo->Vert : &Wnd->pSBInfo->Horz;
        if (LocalSi.fMask & SIF_RANGE)
        {
            LocalSi.nMin = Data->Min;
            LocalSi.nMax = Data->Max;
        }
        if (LocalSi.fMask & SIF_PAGE)
        {
            LocalSi.nPage = Data->Page;
        }
        if (LocalSi.fMask & SIF_POS)
        {
            LocalSi.nPos = Data->Pos;
        }
        if (LocalSi.fMask & SIF_TRACKPOS)
        {
            LocalSi.nTrackPos = Data->TrackPos;
        }
    }
    else
    {
        if (LocalSi.fMask & SIF_RANGE)    { LocalSi.nMin = 0; LocalSi.nMax = 100; }
        if (LocalSi.fMask & SIF_PAGE)     { LocalSi.nPage = 0; }
        if (LocalSi.fMask & SIF_POS)      { LocalSi.nPos = 0; }
        if (LocalSi.fMask & SIF_TRACKPOS) { LocalSi.nTrackPos = 0; }
    }

    KsReleaseSpinLock(&gWindowListLock, OldIrql);
    WndDereference(Wnd);

    return WndCopyScrollInfoToCaller(lpsi, &LocalSi);
}

BOOLEAN
VEAPI
VeaUserShowScrollBar(
    IN HWND    hWnd,
    IN INT     wBar,
    IN BOOLEAN bShow
)
{
    if (wBar != SB_VERT && wBar != SB_HORZ && wBar != SB_BOTH)
    {
        return FALSE;
    }

    PWND_OBJECT Wnd = WndLookupHandle(hWnd);
    if (!Wnd)
    {
        return FALSE;
    }

    if (Wnd->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        WndDereference(Wnd);
        return FALSE;
    }

    PWND_SB_INFO SbInfo = WndEnsureScrollBarInfo(Wnd);
    if (!SbInfo)
    {
        WndDereference(Wnd);
        return FALSE;
    }

    KIRQL OldIrql;
    KsAcquireSpinLock(&gWindowListLock, &OldIrql);

    BOOLEAN Changed = FALSE;
    if (wBar == SB_VERT || wBar == SB_BOTH)
    {
        if (SbInfo->Vert.Visible != bShow)
        {
            SbInfo->Vert.Visible = bShow;
            Changed = TRUE;
        }
        if (bShow) Wnd->Style |= WS_VSCROLL;
        else       Wnd->Style &= ~WS_VSCROLL;
    }

    if (wBar == SB_HORZ || wBar == SB_BOTH)
    {
        if (SbInfo->Horz.Visible != bShow)
        {
            SbInfo->Horz.Visible = bShow;
            Changed = TRUE;
        }
        if (bShow) Wnd->Style |= WS_HSCROLL;
        else       Wnd->Style &= ~WS_HSCROLL;
    }

    if (Changed)
    {
        Wnd->NeedsPaint   = TRUE;
        Wnd->NeedsNcPaint = TRUE;
    }

    KsReleaseSpinLock(&gWindowListLock, OldIrql);

    if (Changed)
    {
        WPARAM SizeType = SIZE_RESTORED;
        if (Wnd->Style & WS_MAXIMIZE)      SizeType = SIZE_MAXIMIZED;
        else if (Wnd->Style & WS_MINIMIZE) SizeType = SIZE_MINIMIZED;
        WndPostSizeAndMove(Wnd, SizeType);

        if (Wnd->Style & WS_VISIBLE)
        {
            MsgNotifyPaint(Wnd->OwnerThread);
        }
    }

    WndDereference(Wnd);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserEnableScrollBar(
    IN HWND hWnd,
    IN UINT wSBflags,
    IN UINT wArrows
)
{
    if (wSBflags != SB_VERT && wSBflags != SB_HORZ && wSBflags != SB_BOTH)
    {
        return FALSE;
    }

    PWND_OBJECT Wnd = WndLookupHandle(hWnd);
    if (!Wnd)
    {
        return FALSE;
    }

    if (Wnd->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        WndDereference(Wnd);
        return FALSE;
    }

    PWND_SB_INFO SbInfo = WndEnsureScrollBarInfo(Wnd);
    if (!SbInfo)
    {
        WndDereference(Wnd);
        return FALSE;
    }

    KIRQL OldIrql;
    KsAcquireSpinLock(&gWindowListLock, &OldIrql);

    if (wSBflags == SB_VERT || wSBflags == SB_BOTH)
    {
        SbInfo->Vert.Flags = wArrows;
    }
    if (wSBflags == SB_HORZ || wSBflags == SB_BOTH)
    {
        SbInfo->Horz.Flags = wArrows;
    }

    Wnd->NeedsPaint    = TRUE;
    Wnd->NeedsNcPaint  = TRUE;

    KsReleaseSpinLock(&gWindowListLock, OldIrql);

    if (Wnd->Style & WS_VISIBLE)
    {
        MsgNotifyPaint(Wnd->OwnerThread);
    }

    WndDereference(Wnd);
    return TRUE;
}

/* EOF */