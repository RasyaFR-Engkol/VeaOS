/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : gdiengine.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : GDI Engine
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 21-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file gdiengine.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static LIST_ENTRY       gDcListHead;
static KSPIN_LOCK       gDcListLock;
static PGDI_DC_OBJECT   gScreenDc = NULL;
static NPAGED_LOOKASIDE_LIST gClipRectsLookaside;
static NPAGED_LOOKASIDE_LIST gSurfaceViewsLookaside;
static BOOLEAN               gGdiLookasideInitialized = FALSE;

/* PRIVATE ****************************************************************/



/* PUBLIC *****************************************************************/

VOID
VEAPI
GdipInitializeLookasideLists(VOID)
{
    if (gGdiLookasideInitialized)
    {
        return;
    }

    UlInitializeNPagedLookasideList(
        &gClipRectsLookaside,
        NULL,
        NULL,
        0,
        MAX_VISIBLE_CLIP_RECTS * sizeof(RECT),
        'ilcG',
        16
    );

    UlInitializeNPagedLookasideList(
        &gSurfaceViewsLookaside,
        NULL,
        NULL,
        0,
        sizeof(GDI_SURFACE_VIEW_BATCH),
        'wivG',
        8
    );

    gGdiLookasideInitialized = TRUE;
}

PRECT
VEAPI
GdipAllocClipRects(VOID)
{
    if (!gGdiLookasideInitialized)
    {
        GdipInitializeLookasideLists();
    }

    return (PRECT)UlAllocateFromNPagedLookasideList(&gClipRectsLookaside);
}

VOID
VEAPI
GdipFreeClipRects(
    IN PRECT Rects
)
{
    if (Rects != NULL)
    {
        UlFreeToNPagedLookasideList(&gClipRectsLookaside, Rects);
    }
}

ULONG
VEAPI
GdipAcquireSurfaceViews(
    IN  PGDI_DC_OBJECT           Dc,
    OUT PGDI_SURFACE_VIEW_BATCH *OutBatch
)
{
    if (!Dc || !OutBatch)
    {
        return 0;
    }

    *OutBatch = NULL;

    if (!gGdiLookasideInitialized)
    {
        GdipInitializeLookasideLists();
    }

    PGDI_SURFACE_VIEW_BATCH Batch =
        (PGDI_SURFACE_VIEW_BATCH)UlAllocateFromNPagedLookasideList(&gSurfaceViewsLookaside);
    if (!Batch)
    {
        return 0;
    }

    /* Jalur Memory DC: target gambar adalah buffer piksel HBITMAP terpilih */
    if (Dc->IsMemoryDc)
    {
        PGDI_BITMAP_OBJECT Bmp = GdipResolveDcBitmap(Dc);
        if (!Bmp || !Bmp->Pixels || Bmp->Width == 0 || Bmp->Height == 0)
        {
            UlFreeToNPagedLookasideList(&gSurfaceViewsLookaside, Batch);
            return 0;
        }

        RtlZeroMemory(&Batch->Views[0], sizeof(VEAGDI_SURFACE));
        Batch->Views[0].Width         = Bmp->Width;
        Batch->Views[0].Height        = Bmp->Height;
        Batch->Views[0].Pitch         = Bmp->Pitch;
        Batch->Views[0].BitsPerPixel  = Bmp->BitsPerPixel;
        Batch->Views[0].BytesPerPixel = 4;
        Batch->Views[0].Scan0         = Bmp->Pixels;
        Batch->Views[0].BufferSize    = Bmp->PixelBytes;
        Batch->Views[0].IsPrimary     = FALSE;
        Batch->Views[0].RedMask       = 0x00FF0000;
        Batch->Views[0].GreenMask     = 0x0000FF00;
        Batch->Views[0].BlueMask      = 0x000000FF;

        Batch->OriginsX[0] = 0;
        Batch->OriginsY[0] = 0;

        *OutBatch = Batch;
        return 1;
    }

    ULONG ViewCount = VeaGdiCreateSurfaceViews(
        Dc,
        Batch->Views,
        Batch->OriginsX,
        Batch->OriginsY,
        MAX_VISIBLE_CLIP_RECTS
    );
    if (ViewCount == 0)
    {
        UlFreeToNPagedLookasideList(&gSurfaceViewsLookaside, Batch);
        return 0;
    }

    *OutBatch = Batch;
    return ViewCount;
}

VOID
VEAPI
GdipReleaseSurfaceViews(
    IN PGDI_SURFACE_VIEW_BATCH Batch
)
{
    if (Batch != NULL)
    {
        UlFreeToNPagedLookasideList(&gSurfaceViewsLookaside, Batch);
    }
}

PGDI_DC_OBJECT
VEAPI
GdipAllocateDc(VOID)
{
    KIRQL OldIrql;
    PGDI_DC_OBJECT Dc = (PGDI_DC_OBJECT)GDI_POOL_ALLOC(sizeof(GDI_DC_OBJECT));
    if (!Dc)
    {
        return NULL;
    }

    RtlZeroMemory(Dc, sizeof(GDI_DC_OBJECT));

    HDC hDc = VpCreateHandle(Dc, VEA_TYPE_DC, 0);
    if (!hDc)
    {
        GDI_POOL_FREE(Dc);
        return NULL;
    }

    Dc->Magic  = GDI_DC_MAGIC;
    Dc->hDC    = hDc;
    Dc->pPdev  = gPrimaryPdev;
    Dc->hFont  = NULL;
    Dc->hBrush = (HBRUSH)VeaGdiGetStockObject(WHITE_BRUSH);
    Dc->hPen   = (HPEN)VeaGdiGetStockObject(BLACK_PEN);
    Dc->BkMode = OPAQUE;
    Dc->PenX   = 0;
    Dc->PenY   = 0;

    KsAcquireSpinLock(&gDcListLock, &OldIrql);
    InsertTailList(&gDcListHead, &Dc->ListEntry);
    KsReleaseSpinLock(&gDcListLock, OldIrql);

    return Dc;
}

BOOLEAN
VEAPI
GdipFreeDc(
    IN HDC hdc
)
{
    KIRQL OldIrql;
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

    /* Jangan hapus Screen DC global */
    if (!Dc || Dc == gScreenDc)
    {
        return FALSE;
    }

    /* Hapus handle secara atomik dulu untuk mencegah race double-free */
    if (!VpDestroyHandle(hdc, VEA_TYPE_DC, TRUE))
    {
        return FALSE;
    }

    KsAcquireSpinLock(&gDcListLock, &OldIrql);
    RemoveEntryList(&Dc->ListEntry);
    Dc->Magic = 0;
    KsReleaseSpinLock(&gDcListLock, OldIrql);

    GDI_POOL_FREE(Dc);
    return TRUE;
}

VOID
GdipInitializeDcManager(VOID)
{
    InitializeListHead(&gDcListHead);
    KsInitializeSpinlock(&gDcListLock);

    gScreenDc = GdipAllocateDc();
}

VOID
VEAPI
GdiAccumulateDirtyRect(
    IN PGDI_DC_OBJECT Dc,
    IN LONG           Left,
    IN LONG           Top,
    IN LONG           Right,
    IN LONG           Bottom
)
{
    if (!Dc || Left >= Right || Top >= Bottom)
    {
        return;
    }

    if (!Dc->HasDirty)
    {
        Dc->DirtyLeft   = Left;
        Dc->DirtyTop    = Top;
        Dc->DirtyRight  = Right;
        Dc->DirtyBottom = Bottom;
        Dc->HasDirty    = TRUE;
    }
    else
    {
        if (Left   < Dc->DirtyLeft)   Dc->DirtyLeft   = Left;
        if (Top    < Dc->DirtyTop)    Dc->DirtyTop    = Top;
        if (Right  > Dc->DirtyRight)  Dc->DirtyRight  = Right;
        if (Bottom > Dc->DirtyBottom) Dc->DirtyBottom = Bottom;
    }
}

PGDI_DC_OBJECT
VEAPI
VeaGdiGetDc(
    IN HDC hdc
)
{
    if (!hdc)
    {
        return NULL;
    }

    /* Compatibility for callers that still pass (HDC)1 for the screen DC. */
    if (hdc == (HDC)1 && gScreenDc && gScreenDc->Magic == GDI_DC_MAGIC)
    {
        return gScreenDc;
    }

    /* The screen DC is shared; other DC handles remain process-owned. */
    if (gScreenDc && hdc == gScreenDc->hDC &&
        gScreenDc->Magic == GDI_DC_MAGIC)
    {
        return gScreenDc;
    }

    PGDI_DC_OBJECT Dc = (PGDI_DC_OBJECT)VpLookupHandle(
        hdc,
        VEA_TYPE_DC,
        TRUE
    );
    if (!Dc || Dc->Magic != GDI_DC_MAGIC)
    {
        return NULL;
    }

    return Dc;
}

static
BOOLEAN
VeaGdiCopyFromCaller(
    OUT PVOID Destination,
    IN CONST VOID *Source,
    IN SIZE_T Size
)
{
    if (!Destination || !Source || Size == 0)
    {
        return FALSE;
    }

    if (KeGetPreviousMode() == UserMode)
    {
        ULONG_PTR Start = (ULONG_PTR)Source;
        ULONG_PTR Highest = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;

        if (Start >= Highest || Size > Highest - Start)
        {
            return FALSE;
        }
    }

    _VEA_TRY
    {
        RtlCopyMemory(Destination, (PVOID)Source, Size);
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    _VEA_END

    return TRUE;
}

ULONG
VeaGdiCreateSurfaceViews(
    IN  PGDI_DC_OBJECT  Dc,
    OUT PVEAGDI_SURFACE Views,
    OUT PLONG           ViewOriginsX,
    OUT PLONG           ViewOriginsY,
    IN  ULONG           MaxViews
)
{
    PVEAGDI_SURFACE Primary = EngGetTargetSurface();

    if (!Dc || !Views || !ViewOriginsX || !ViewOriginsY || MaxViews == 0 ||
        !Primary || !Primary->Scan0 || Primary->BytesPerPixel != sizeof(ULONG) ||
        Primary->Pitch < Primary->Width * sizeof(ULONG))
    {
        return 0;
    }

    RECT ClipRect;
    ClipRect.left   = Dc->ClipLeft;
    ClipRect.top    = Dc->ClipTop;
    ClipRect.right  = Dc->ClipRight;
    ClipRect.bottom = Dc->ClipBottom;

    if (Dc->hWnd == NULL)
    {
        if (ClipRect.left < 0) ClipRect.left = 0;
        if (ClipRect.top < 0)  ClipRect.top  = 0;
        if (ClipRect.right > (LONG)Primary->Width)   ClipRect.right  = (LONG)Primary->Width;
        if (ClipRect.bottom > (LONG)Primary->Height) ClipRect.bottom = (LONG)Primary->Height;

        if (ClipRect.left >= ClipRect.right || ClipRect.top >= ClipRect.bottom)
        {
            return 0;
        }

        LONG L = ClipRect.left;
        LONG T = ClipRect.top;
        LONG R = ClipRect.right;
        LONG B = ClipRect.bottom;

        Views[0] = *Primary;
        Views[0].Scan0      = (PUCHAR)Primary->Scan0 + (SIZE_T)T * Primary->Pitch + (SIZE_T)L * sizeof(ULONG);
        Views[0].Width      = (ULONG)(R - L);
        Views[0].Height     = (ULONG)(B - T);
        Views[0].BufferSize = (SIZE_T)(Views[0].Height - 1) * Views[0].Pitch +
                              (SIZE_T)Views[0].Width * sizeof(ULONG);
        ViewOriginsX[0] = L;
        ViewOriginsY[0] = T;
        return 1;
    }

    PWND_OBJECT Wnd = WndLookupHandle(Dc->hWnd);
    if (!Wnd)
    {
        return 0;
    }

    BOOLEAN Allowed = WndIsEffectivelyVisible(Wnd) &&
                      (GpActiveDesktop == NULL || Wnd->Desktop == GpActiveDesktop);
    if (!Allowed)
    {
        WndDereference(Wnd);
        return 0;
    }

    PRECT VisRects = GdipAllocClipRects();
    if (!VisRects)
    {
        WndDereference(Wnd);
        return 0;
    }

    ULONG Cap = (MaxViews < MAX_VISIBLE_CLIP_RECTS) ? MaxViews : MAX_VISIBLE_CLIP_RECTS;
    ULONG VisCount = WndComputeVisibleRects(Wnd, &ClipRect, VisRects, Cap);
    WndDereference(Wnd);

    for (ULONG i = 0; i < VisCount; i++)
    {
        LONG L = VisRects[i].left;
        LONG T = VisRects[i].top;
        LONG R = VisRects[i].right;
        LONG B = VisRects[i].bottom;

        Views[i] = *Primary;
        Views[i].Scan0      = (PUCHAR)Primary->Scan0 + (SIZE_T)T * Primary->Pitch + (SIZE_T)L * sizeof(ULONG);
        Views[i].Width      = (ULONG)(R - L);
        Views[i].Height     = (ULONG)(B - T);
        Views[i].BufferSize = (SIZE_T)(Views[i].Height - 1) * Views[i].Pitch +
                              (SIZE_T)Views[i].Width * sizeof(ULONG);
        ViewOriginsX[i] = L;
        ViewOriginsY[i] = T;
    }

    GdipFreeClipRects(VisRects);
    return VisCount;
}

BOOLEAN
VeaGdiCreateSurfaceView(
    IN PGDI_DC_OBJECT Dc,
    OUT PVEAGDI_SURFACE View,
    OUT PLONG ViewOriginX,
    OUT PLONG ViewOriginY
)
{
    PVEAGDI_SURFACE Primary = EngGetTargetSurface();
    LONGLONG Left;
    LONGLONG Top;
    LONGLONG Right;
    LONGLONG Bottom;

    if (!Dc || !View || !Primary->Scan0 || Primary->BytesPerPixel != sizeof(ULONG) ||
        Primary->Pitch < Primary->Width * sizeof(ULONG))
    {
        return FALSE;
    }

    /* Cegah window di desktop non-aktif / hidden menggambar ke layar aktif */
    if (Dc->hWnd != NULL)
    {
        PWND_OBJECT Wnd = WndLookupHandle(Dc->hWnd);
        if (!Wnd)
        {
            return FALSE;
        }

        BOOLEAN Allowed = WndIsEffectivelyVisible(Wnd) &&
                  (GpActiveDesktop == NULL || Wnd->Desktop == GpActiveDesktop);
        WndDereference(Wnd);

        if (!Allowed)
        {
            return FALSE;
        }
    }

    Left = Dc->ClipLeft > 0 ? Dc->ClipLeft : 0;
    Top = Dc->ClipTop > 0 ? Dc->ClipTop : 0;
    Right = Dc->ClipRight < (LONG)Primary->Width ? Dc->ClipRight : Primary->Width;
    Bottom = Dc->ClipBottom < (LONG)Primary->Height ? Dc->ClipBottom : Primary->Height;

    if (Left >= Right || Top >= Bottom)
    {
        return FALSE;
    }

    *View = *Primary;
    View->Scan0 = (PUCHAR)Primary->Scan0 + (SIZE_T)Top * Primary->Pitch + (SIZE_T)Left * sizeof(ULONG);
    View->Width = (ULONG)(Right - Left);
    View->Height = (ULONG)(Bottom - Top);
    View->BufferSize = (SIZE_T)(View->Height - 1) * View->Pitch +
                       (SIZE_T)View->Width * sizeof(ULONG);
    *ViewOriginX = (LONG)Left;
    *ViewOriginY = (LONG)Top;
    return TRUE;
}

static
BOOLEAN
VeaGdiMapPoint(
    IN  PGDI_DC_OBJECT  Dc,
    IN  PVEAGDI_SURFACE View,
    IN  LONG            ViewOriginX,
    IN  LONG            ViewOriginY,
    IN  INT             X,
    IN  INT             Y,
    OUT PLONG           ViewX,
    OUT PLONG           ViewY
)
{
    LONGLONG MappedX = (LONGLONG)Dc->OriginX + X - ViewOriginX;
    LONGLONG MappedY = (LONGLONG)Dc->OriginY + Y - ViewOriginY;

    if (MappedX < 0 || MappedY < 0 ||
        MappedX >= (LONG)View->Width ||
        MappedY >= (LONG)View->Height)
    {
        return FALSE;
    }

    *ViewX = (LONG)MappedX;
    *ViewY = (LONG)MappedY;
    return TRUE;
}

static
BOOLEAN
VeaGdiMapRect(
    IN PGDI_DC_OBJECT Dc,
    IN LONG ViewOriginX,
    IN LONG ViewOriginY,
    IN CONST RECT *Rect,
    IN PVEAGDI_SURFACE View,
    OUT PLONG X,
    OUT PLONG Y,
    OUT PULONG Width,
    OUT PULONG Height
)
{
    LONGLONG Left;
    LONGLONG Top;
    LONGLONG Right;
    LONGLONG Bottom;

    if (Rect->left > Rect->right || Rect->top > Rect->bottom)
    {
        return FALSE;
    }

    Left = (LONGLONG)Dc->OriginX + Rect->left - ViewOriginX;
    Top = (LONGLONG)Dc->OriginY + Rect->top - ViewOriginY;
    Right = (LONGLONG)Dc->OriginX + Rect->right - ViewOriginX;
    Bottom = (LONGLONG)Dc->OriginY + Rect->bottom - ViewOriginY;

    if (Left < 0) Left = 0;
    if (Top < 0) Top = 0;
    if (Right > View->Width) Right = View->Width;
    if (Bottom > View->Height) Bottom = View->Height;

    if (Left >= Right || Top >= Bottom)
    {
        *X = 0;
        *Y = 0;
        *Width = 0;
        *Height = 0;
        return TRUE;
    }

    *X = (LONG)Left;
    *Y = (LONG)Top;
    *Width = (ULONG)(Right - Left);
    *Height = (ULONG)(Bottom - Top);
    return TRUE;
}

static
BOOLEAN
GdipAlphaStretchSurface(
    IN HDC                  hdc,
    IN INT                  DstX,
    IN INT                  DstY,
    IN ULONG                DstWidth,
    IN ULONG                DstHeight,
    IN CONST PVEAGDI_SURFACE SrcView
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc || !SrcView || !SrcView->Scan0 ||
        DstWidth == 0 || DstHeight == 0 ||
        DstWidth > GDI_MAX_BITMAP_DIM || DstHeight > GDI_MAX_BITMAP_DIM)
    {
        return FALSE;
    }

    ULONG RetryCount = 0;

RetryStretch:
    LONG StartSeq = gWindowLayoutSeq;
    BOOLEAN NeedRetry = FALSE;
    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    _VEA_TRY
    {
        for (ULONG i = 0; i < ViewCount; i++)
        {
            if (Dc->hWnd != NULL && !Dc->IsMemoryDc &&
                gWindowLayoutSeq != StartSeq && RetryCount < 8)
            {
                NeedRetry = TRUE;
                break;
            }

            LONGLONG ViewX = (LONGLONG)Dc->OriginX + DstX - Batch->OriginsX[i];
            LONGLONG ViewY = (LONGLONG)Dc->OriginY + DstY - Batch->OriginsY[i];
            LONGLONG ClipLeft = (ViewX < 0) ? -ViewX : 0;
            LONGLONG ClipTop = (ViewY < 0) ? -ViewY : 0;
            LONGLONG ClipRight = DstWidth;
            LONGLONG ClipBottom = DstHeight;

            if (ClipRight > (LONGLONG)Batch->Views[i].Width - ViewX)
            {
                ClipRight = (LONGLONG)Batch->Views[i].Width - ViewX;
            }
            if (ClipBottom > (LONGLONG)Batch->Views[i].Height - ViewY)
            {
                ClipBottom = (LONGLONG)Batch->Views[i].Height - ViewY;
            }
            if (ClipLeft >= ClipRight || ClipTop >= ClipBottom)
            {
                continue;
            }

            for (ULONG Row = (ULONG)ClipTop; Row < (ULONG)ClipBottom; Row++)
            {
                ULONG SourceY = (ULONG)(((SIZE_T)Row * SrcView->Height) / DstHeight);
                PULONG SrcRow = (PULONG)((PUCHAR)SrcView->Scan0 +
                                         (SIZE_T)SourceY * SrcView->Pitch);
                LONG DestY = (LONG)(ViewY + Row);
                PULONG DestRow = (PULONG)((PUCHAR)Batch->Views[i].Scan0 +
                                          (SIZE_T)DestY * Batch->Views[i].Pitch);

                for (ULONG Col = (ULONG)ClipLeft; Col < (ULONG)ClipRight; Col++)
                {
                    ULONG SourceX = (ULONG)(((SIZE_T)Col * SrcView->Width) / DstWidth);
                    ULONG SourcePixel = SrcRow[SourceX];
                    ULONG Alpha = SourcePixel >> 24;
                    if (Alpha == 0)
                    {
                        continue;
                    }

                    LONG DestX = (LONG)(ViewX + Col);
                    if (Alpha == 255)
                    {
                        DestRow[DestX] = SourcePixel | 0xFF000000;
                        continue;
                    }

                    ULONG DestPixel = DestRow[DestX];
                    ULONG InverseAlpha = 255 - Alpha;
                    ULONG Red = (((SourcePixel >> 16) & 0xFF) * Alpha +
                                 ((DestPixel >> 16) & 0xFF) * InverseAlpha);
                    ULONG Green = (((SourcePixel >> 8) & 0xFF) * Alpha +
                                   ((DestPixel >> 8) & 0xFF) * InverseAlpha);
                    ULONG Blue = ((SourcePixel & 0xFF) * Alpha +
                                  (DestPixel & 0xFF) * InverseAlpha);
                    Red = (Red + 1 + (Red >> 8)) >> 8;
                    Green = (Green + 1 + (Green >> 8)) >> 8;
                    Blue = (Blue + 1 + (Blue >> 8)) >> 8;
                    DestRow[DestX] = 0xFF000000 | (Red << 16) | (Green << 8) | Blue;
                }
            }

            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + (LONG)(ViewX + ClipLeft),
                Batch->OriginsY[i] + (LONG)(ViewY + ClipTop),
                Batch->OriginsX[i] + (LONG)(ViewX + ClipRight),
                Batch->OriginsY[i] + (LONG)(ViewY + ClipBottom)
            );
        }
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        GdipReleaseSurfaceViews(Batch);
        return FALSE;
    }
    _VEA_END

    GdipReleaseSurfaceViews(Batch);
    if (NeedRetry)
    {
        RetryCount++;
        goto RetryStretch;
    }

    return TRUE;
}

static
BOOLEAN
VeaGdiCreateSourceSurface(
    IN CONST PULONG Pixels,
    IN ULONG Width,
    IN ULONG Height,
    OUT PVEAGDI_SURFACE Surface
)
{
    SIZE_T ByteSize;

    if (!Pixels || !Surface || Width == 0 || Height == 0 ||
        Width > 1920 || Height > 1080)
    {
        return FALSE;
    }

    ByteSize = (SIZE_T)Width * Height * sizeof(ULONG);
    if (KeGetPreviousMode() == UserMode)
    {
        ULONG_PTR Start = (ULONG_PTR)Pixels;
        ULONG_PTR Highest = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;

        if (Start >= Highest || ByteSize > Highest - Start)
        {
            return FALSE;
        }
    }

    RtlZeroMemory(Surface, sizeof(*Surface));
    Surface->Width = Width;
    Surface->Height = Height;
    Surface->Pitch = Width * sizeof(ULONG);
    Surface->BitsPerPixel = 32;
    Surface->BytesPerPixel = sizeof(ULONG);
    Surface->Scan0 = (PVOID)Pixels;
    Surface->BufferSize = ByteSize;
    return TRUE;
}

static
ULONG
VeaGdiInterpolateColor(
    IN ULONG ColorStartARGB,
    IN ULONG ColorEndARGB,
    IN LONG  Num,
    IN LONG  Denom
)
{
    if (Denom <= 0 || Num <= 0) return ColorStartARGB;
    if (Num >= Denom) return ColorEndARGB;

    LONG A1 = (ColorStartARGB >> 24) & 0xFF, R1 = (ColorStartARGB >> 16) & 0xFF;
    LONG G1 = (ColorStartARGB >> 8)  & 0xFF, B1 = (ColorStartARGB)       & 0xFF;

    LONG A2 = (ColorEndARGB >> 24) & 0xFF, R2 = (ColorEndARGB >> 16) & 0xFF;
    LONG G2 = (ColorEndARGB >> 8)  & 0xFF, B2 = (ColorEndARGB)       & 0xFF;

    ULONG A = (ULONG)(A1 + ((A2 - A1) * Num) / Denom);
    ULONG R = (ULONG)(R1 + ((R2 - R1) * Num) / Denom);
    ULONG G = (ULONG)(G1 + ((G2 - G1) * Num) / Denom);
    ULONG B = (ULONG)(B1 + ((B2 - B1) * Num) / Denom);

    return (A << 24) | (R << 16) | (G << 8) | B;
}

static
BOOLEAN
GdipBlitSurface(
    IN HDC                  hdc,
    IN INT                  DstX,
    IN INT                  DstY,
    IN ULONG                Width,
    IN ULONG                Height,
    IN CONST PVEAGDI_SURFACE SrcView,
    IN INT                  SrcX,
    IN INT                  SrcY,
    IN ULONG                Value,
    IN VEA_GDI_BLIT_KIND    Kind
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

    if (!Dc || !SrcView || !SrcView->Scan0 ||
        Width == 0 || Height == 0 ||
        Width > GDI_MAX_BITMAP_DIM || Height > GDI_MAX_BITMAP_DIM)
    {
        return FALSE;
    }

    if ((LONGLONG)SrcX >= (LONGLONG)SrcView->Width ||
        (LONGLONG)SrcY >= (LONGLONG)SrcView->Height ||
        (LONGLONG)SrcX + (LONGLONG)Width <= 0 ||
        (LONGLONG)SrcY + (LONGLONG)Height <= 0)
    {
        return TRUE;
    }

    ULONG RetryCount = 0;

RetryBlit:
    LONG StartSeq = gWindowLayoutSeq;
    BOOLEAN NeedRetry = FALSE;
    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    _VEA_TRY
    {
        for (ULONG i = 0; i < ViewCount; i++)
        {
            /* Kalau ada window pindah saat blit berjalan, batal & hitung ulang visible rects */
            if (Dc->hWnd != NULL && !Dc->IsMemoryDc &&
                gWindowLayoutSeq != StartSeq && RetryCount < 8)
            {
                NeedRetry = TRUE;
                break;
            }

            LONGLONG ViewX = (LONGLONG)Dc->OriginX + DstX - Batch->OriginsX[i];
            LONGLONG ViewY = (LONGLONG)Dc->OriginY + DstY - Batch->OriginsY[i];

            if (ViewX >= (LONGLONG)Batch->Views[i].Width ||
                ViewY >= (LONGLONG)Batch->Views[i].Height ||
                ViewX + (LONGLONG)Width <= 0 ||
                ViewY + (LONGLONG)Height <= 0)
            {
                continue;
            }

            switch (Kind)
            {
                case VeaGdiBlitCopy:
                    EngBitBlt32(&Batch->Views[i], (LONG)ViewX, (LONG)ViewY, Width, Height,
                                (PVEAGDI_SURFACE)SrcView, SrcX, SrcY);
                    break;

                case VeaGdiBlitTransparent:
                    EngTransparentBlt32(&Batch->Views[i], (LONG)ViewX, (LONG)ViewY, Width, Height,
                                        (PVEAGDI_SURFACE)SrcView, SrcX, SrcY, Value);
                    break;

                case VeaGdiBlitAlpha:
                    EngAlphaBlend32(&Batch->Views[i], (LONG)ViewX, (LONG)ViewY, Width, Height,
                                    (PVEAGDI_SURFACE)SrcView, SrcX, SrcY, (UCHAR)Value);
                    break;
            }

            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + (LONG)ViewX,
                Batch->OriginsY[i] + (LONG)ViewY,
                Batch->OriginsX[i] + (LONG)ViewX + (LONG)Width,
                Batch->OriginsY[i] + (LONG)ViewY + (LONG)Height
            );
        }
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        GdipReleaseSurfaceViews(Batch);
        return FALSE;
    }
    _VEA_END

    GdipReleaseSurfaceViews(Batch);

    if (NeedRetry)
    {
        RetryCount++;
        goto RetryBlit;
    }

    return TRUE;
}

static
BOOLEAN
VeaGdiBlit(
    IN HDC               hdc,
    IN INT               DstX,
    IN INT               DstY,
    IN ULONG             Width,
    IN ULONG             Height,
    IN CONST PULONG      Pixels,
    IN ULONG             SourceWidth,
    IN ULONG             SourceHeight,
    IN INT               SrcX,
    IN INT               SrcY,
    IN ULONG             Value,
    IN VEA_GDI_BLIT_KIND Kind
)
{
    VEAGDI_SURFACE SrcView;

    if (!VeaGdiCreateSourceSurface(Pixels, SourceWidth, SourceHeight, &SrcView))
    {
        return FALSE;
    }

    return GdipBlitSurface(hdc, DstX, DstY, Width, Height,
                           &SrcView, SrcX, SrcY, Value, Kind);
}

HDC
VEAPI
GdiCreateWindowDC(
    IN HWND  hWnd,
    IN LONG  OriginX,
    IN LONG  OriginY,
    IN ULONG Width,
    IN ULONG Height
)
{
    /* Ke depan bisa dipilih berdasarkan monitor tempat hWnd berada */
    PGDI_PDEV pPdev = gPrimaryPdev;
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return NULL;
    }

    if (hWnd == NULL && Width == 0 && Height == 0)
    {
        Width  = pPdev->PrimarySurface.Width;
        Height = pPdev->PrimarySurface.Height;
        if (Width == 0 || Height == 0)
        {
            return NULL;
        }
    }

    PGDI_DC_OBJECT Dc = GdipAllocateDc();
    if (!Dc)
    {
        return NULL;
    }

    Dc->Magic      = GDI_DC_MAGIC;
    Dc->Used       = TRUE;
    Dc->pPdev      = pPdev;
    Dc->hWnd       = hWnd;
    Dc->hFont      = NULL;
    Dc->OriginX    = OriginX;
    Dc->OriginY    = OriginY;
    Dc->ClipLeft   = OriginX;
    Dc->ClipTop    = OriginY;
    Dc->ClipRight  = OriginX + (LONG)Width;
    Dc->ClipBottom = OriginY + (LONG)Height;
    Dc->TextColor  = 0xFF000000;
    Dc->BkColor    = 0xFFFFFFFF;
    Dc->HasDirty   = FALSE;

    return Dc->hDC;
}

BOOLEAN
VEAPI
GdiReleaseWindowDC(
    IN HDC hdc
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc || Dc == gScreenDc)
    {
        return FALSE;
    }

    return GdipFreeDc(hdc);
}

BOOLEAN
VEAPI
VeaGdiFillRectInternal(
    IN HDC hdc,
    IN CONST RECT *Rect,
    IN ULONG ColorARGB
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

    if (!Dc || !Rect)
    {
        return FALSE;
    }

    if (Rect->left > Rect->right || Rect->top > Rect->bottom)
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG X, Y;
        ULONG Width, Height;
        if (!VeaGdiMapRect(Dc, Batch->OriginsX[i], Batch->OriginsY[i], Rect, &Batch->Views[i],
                           &X, &Y, &Width, &Height))
        {
            GdipReleaseSurfaceViews(Batch);
            return FALSE;
        }

        if (Width != 0 && Height != 0)
        {
            EngFillRect32(&Batch->Views[i], (ULONG)X, (ULONG)Y, Width, Height, ColorARGB);

            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + X,
                Batch->OriginsY[i] + Y,
                Batch->OriginsX[i] + X + (LONG)Width,
                Batch->OriginsY[i] + Y + (LONG)Height
            );
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiFillRect(
    IN HDC hdc,
    IN CONST PRECT lprc,
    IN ULONG ColorARGB
)
{
    RECT LocalRect;

    if (!VeaGdiGetDc(hdc) ||
        !VeaGdiCopyFromCaller(&LocalRect, lprc, sizeof(LocalRect)))
    {
        return FALSE;
    }

    return VeaGdiFillRectInternal(hdc, &LocalRect, ColorARGB);
}

ULONG
VEAPI
VeaGdiSetPixel(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN ULONG ColorARGB
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc)
    {
        return 0;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG ViewX, ViewY;
        if (VeaGdiMapPoint(Dc, &Batch->Views[i], Batch->OriginsX[i], Batch->OriginsY[i],
                           X, Y, &ViewX, &ViewY))
        {
            EngSetPixel32(&Batch->Views[i], ViewX, ViewY, ColorARGB);
            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + ViewX,
                Batch->OriginsY[i] + ViewY,
                Batch->OriginsX[i] + ViewX + 1,
                Batch->OriginsY[i] + ViewY + 1
            );
            GdipReleaseSurfaceViews(Batch);
            return ColorARGB;
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return 0;
}

ULONG
VEAPI
VeaGdiGetPixel(
    IN HDC hdc,
    IN INT X,
    IN INT Y
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc)
    {
        return 0;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG ViewX, ViewY;
        if (VeaGdiMapPoint(Dc, &Batch->Views[i], Batch->OriginsX[i], Batch->OriginsY[i],
                           X, Y, &ViewX, &ViewY))
        {
            ULONG Pixel = EngGetPixel32(&Batch->Views[i], ViewX, ViewY);
            GdipReleaseSurfaceViews(Batch);
            return Pixel;
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return 0;
}

static
ULONG
VeaGdiLineOutCode(
    IN LONGLONG X,
    IN LONGLONG Y,
    IN LONG Width,
    IN LONG Height
)
{
    ULONG Code = 0;

    if (X < 0) Code |= 1;
    else if (X >= Width) Code |= 2;
    if (Y < 0) Code |= 4;
    else if (Y >= Height) Code |= 8;
    return Code;
}

static
BOOLEAN
VeaGdiClipLine(
    IN LONG Width,
    IN LONG Height,
    IN OUT PLONGLONG X1,
    IN OUT PLONGLONG Y1,
    IN OUT PLONGLONG X2,
    IN OUT PLONGLONG Y2
)
{
    for (ULONG Iteration = 0; Iteration < 8; Iteration++)
    {
        ULONG Code1 = VeaGdiLineOutCode(*X1, *Y1, Width, Height);
        ULONG Code2 = VeaGdiLineOutCode(*X2, *Y2, Width, Height);
        ULONG CodeOut;
        LONGLONG X;
        LONGLONG Y;

        if ((Code1 | Code2) == 0)
        {
            return TRUE;
        }
        if (Code1 & Code2)
        {
            return FALSE;
        }

        CodeOut = Code1 ? Code1 : Code2;
        if (CodeOut & 4)
        {
            if (*Y2 == *Y1) return FALSE;
            X = *X1 + (*X2 - *X1) * (0 - *Y1) / (*Y2 - *Y1);
            Y = 0;
        }
        else if (CodeOut & 8)
        {
            if (*Y2 == *Y1) return FALSE;
            Y = Height - 1;
            X = *X1 + (*X2 - *X1) * (Y - *Y1) / (*Y2 - *Y1);
        }
        else if (CodeOut & 2)
        {
            if (*X2 == *X1) return FALSE;
            X = Width - 1;
            Y = *Y1 + (*Y2 - *Y1) * (X - *X1) / (*X2 - *X1);
        }
        else
        {
            if (*X2 == *X1) return FALSE;
            X = 0;
            Y = *Y1 + (*Y2 - *Y1) * (X - *X1) / (*X2 - *X1);
        }

        if (CodeOut == Code1)
        {
            *X1 = X;
            *Y1 = Y;
        }
        else
        {
            *X2 = X;
            *Y2 = Y;
        }
    }

    return FALSE;
}

BOOLEAN
VEAPI
VeaGdiLineTo(
    IN HDC hdc,
    IN INT X1,
    IN INT Y1,
    IN INT X2,
    IN INT Y2,
    IN ULONG ColorARGB
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

    if (!Dc)
    {
        return FALSE;
    }

    if (X1 < -1000000 || X1 > 1000000 || X2 < -1000000 || X2 > 1000000 ||
        Y1 < -1000000 || Y1 > 1000000 || Y2 < -1000000 || Y2 > 1000000)
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONGLONG ViewX1 = (LONGLONG)Dc->OriginX + X1 - Batch->OriginsX[i];
        LONGLONG ViewY1 = (LONGLONG)Dc->OriginY + Y1 - Batch->OriginsY[i];
        LONGLONG ViewX2 = (LONGLONG)Dc->OriginX + X2 - Batch->OriginsX[i];
        LONGLONG ViewY2 = (LONGLONG)Dc->OriginY + Y2 - Batch->OriginsY[i];

        if (VeaGdiClipLine((LONG)Batch->Views[i].Width, (LONG)Batch->Views[i].Height,
                           &ViewX1, &ViewY1, &ViewX2, &ViewY2))
        {
            EngLineTo32(&Batch->Views[i], (LONG)ViewX1, (LONG)ViewY1, (LONG)ViewX2, (LONG)ViewY2, ColorARGB);

            LONG MinX = (LONG)((ViewX1 < ViewX2) ? ViewX1 : ViewX2);
            LONG MinY = (LONG)((ViewY1 < ViewY2) ? ViewY1 : ViewY2);
            LONG MaxX = (LONG)((ViewX1 > ViewX2) ? ViewX1 : ViewX2);
            LONG MaxY = (LONG)((ViewY1 > ViewY2) ? ViewY1 : ViewY2);

            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + MinX,
                Batch->OriginsY[i] + MinY,
                Batch->OriginsX[i] + MaxX + 1,
                Batch->OriginsY[i] + MaxY + 1
            );
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiInvertRect(
    IN HDC hdc,
    IN CONST PRECT lprc
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    RECT Rect;

    if (!Dc || !VeaGdiCopyFromCaller(&Rect, lprc, sizeof(Rect)))
    {
        return FALSE;
    }

    if (Rect.left > Rect.right || Rect.top > Rect.bottom)
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG X, Y;
        ULONG Width, Height;
        if (!VeaGdiMapRect(Dc, Batch->OriginsX[i], Batch->OriginsY[i], &Rect, &Batch->Views[i],
                           &X, &Y, &Width, &Height))
        {
            GdipReleaseSurfaceViews(Batch);
            return FALSE;
        }

        if (Width != 0 && Height != 0)
        {
            EngInvertRect32(&Batch->Views[i], X, Y, Width, Height);
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiDrawFocusRect(
    IN HDC hdc,
    IN CONST PRECT lprc
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    RECT Rect;

    if (!Dc || !VeaGdiCopyFromCaller(&Rect, lprc, sizeof(Rect)) ||
        Rect.left >= Rect.right || Rect.top >= Rect.bottom)
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG X, Y;
        ULONG Width, Height;
        if (!VeaGdiMapRect(Dc, Batch->OriginsX[i], Batch->OriginsY[i], &Rect,
                           &Batch->Views[i], &X, &Y, &Width, &Height))
        {
            GdipReleaseSurfaceViews(Batch);
            return FALSE;
        }

        if (Width == 0 || Height == 0)
        {
            continue;
        }

        for (ULONG Column = 0; Column < Width; Column++)
        {
            if ((Column & 3) < 2)
            {
                EngInvertRect32(&Batch->Views[i], X + (LONG)Column, Y, 1, 1);
                if (Height > 1)
                {
                    EngInvertRect32(&Batch->Views[i], X + (LONG)Column,
                                    Y + (LONG)Height - 1, 1, 1);
                }
            }
        }

        for (ULONG Row = 1; Row + 1 < Height; Row++)
        {
            if ((Row & 3) < 2)
            {
                EngInvertRect32(&Batch->Views[i], X, Y + (LONG)Row, 1, 1);
                if (Width > 1)
                {
                    EngInvertRect32(&Batch->Views[i], X + (LONG)Width - 1,
                                    Y + (LONG)Row, 1, 1);
                }
            }
        }

        GdiAccumulateDirtyRect(
            Dc,
            Batch->OriginsX[i] + X,
            Batch->OriginsY[i] + Y,
            Batch->OriginsX[i] + X + (LONG)Width,
            Batch->OriginsY[i] + Y + (LONG)Height
        );
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiGradientFill(
    IN HDC hdc,
    IN CONST PRECT lprc,
    IN ULONG ColorStartARGB,
    IN ULONG ColorEndARGB,
    IN BOOLEAN Vertical
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    RECT Rect;

    if (!Dc || !VeaGdiCopyFromCaller(&Rect, lprc, sizeof(Rect)))
    {
        return FALSE;
    }

    if (Rect.left > Rect.right || Rect.top > Rect.bottom)
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    LONG FullW = Rect.right - Rect.left;
    LONG FullH = Rect.bottom - Rect.top;

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONG X, Y;
        ULONG Width, Height;
        if (!VeaGdiMapRect(Dc, Batch->OriginsX[i], Batch->OriginsY[i], &Rect, &Batch->Views[i],
                           &X, &Y, &Width, &Height))
        {
            GdipReleaseSurfaceViews(Batch);
            return FALSE;
        }

        if (Width != 0 && Height != 0)
        {
            ULONG SubStart = ColorStartARGB;
            ULONG SubEnd   = ColorEndARGB;

            if (Vertical && FullH > 1)
            {
                LONG OffY = (Batch->OriginsY[i] + Y) - (Dc->OriginY + Rect.top);
                SubStart = VeaGdiInterpolateColor(ColorStartARGB, ColorEndARGB, OffY, FullH - 1);
                SubEnd   = VeaGdiInterpolateColor(ColorStartARGB, ColorEndARGB, OffY + (LONG)Height - 1, FullH - 1);
            }
            else if (!Vertical && FullW > 1)
            {
                LONG OffX = (Batch->OriginsX[i] + X) - (Dc->OriginX + Rect.left);
                SubStart = VeaGdiInterpolateColor(ColorStartARGB, ColorEndARGB, OffX, FullW - 1);
                SubEnd   = VeaGdiInterpolateColor(ColorStartARGB, ColorEndARGB, OffX + (LONG)Width - 1, FullW - 1);
            }

            EngGradientFill32(&Batch->Views[i], X, Y, Width, Height,
                              SubStart, SubEnd, Vertical);
        }
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiBitBlt(
    IN HDC   hdc,
    IN INT   DstX,
    IN INT   DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN HDC   hdcSrc,
    IN INT   SrcX,
    IN INT   SrcY
)
{
    PGDI_DC_OBJECT SrcDc = VeaGdiGetDc(hdcSrc);
    PGDI_BITMAP_OBJECT SrcBmp = GdipResolveDcBitmap(SrcDc);
    if (!SrcBmp || !SrcBmp->Pixels)
    {
        return FALSE;
    }

    VEAGDI_SURFACE SrcView;
    GdipInitBitmapSourceSurface(SrcBmp, &SrcView);

    return GdipBlitSurface(hdc, DstX, DstY, Width, Height,
                           &SrcView, SrcX, SrcY, 0, VeaGdiBlitCopy);
}

BOOLEAN
VEAPI
VeaGdiTransparentBlt(
    IN HDC hdc,
    IN INT DstX,
    IN INT DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN CONST PULONG Pixels,
    IN ULONG SourceWidth,
    IN ULONG SourceHeight,
    IN INT SrcX,
    IN INT SrcY,
    IN ULONG TransparentColorRGB
)
{
    return VeaGdiBlit(hdc, DstX, DstY, Width, Height, Pixels,
                      SourceWidth, SourceHeight, SrcX, SrcY,
                      TransparentColorRGB, VeaGdiBlitTransparent);
}

BOOLEAN
VEAPI
VeaGdiAlphaBlend(
    IN HDC hdc,
    IN INT DstX,
    IN INT DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN CONST PULONG Pixels,
    IN ULONG SourceWidth,
    IN ULONG SourceHeight,
    IN INT SrcX,
    IN INT SrcY,
    IN UCHAR Alpha
)
{
    return VeaGdiBlit(hdc, DstX, DstY, Width, Height, Pixels,
                      SourceWidth, SourceHeight, SrcX, SrcY,
                      Alpha, VeaGdiBlitAlpha);
}

BOOLEAN
VEAPI
VeaUserDrawIcon(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN HICON hIcon
)
{
    PCUR_OBJECT Icon = (PCUR_OBJECT)VpLookupHandle(
        (HANDLE)hIcon,
        VEA_TYPE_ICON,
        TRUE
    );
    if (!Icon || Icon->Magic != CUR_OBJECT_MAGIC || !Icon->IsIcon ||
        Icon->Width == 0 || Icon->Height == 0 ||
        Icon->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        return FALSE;
    }

    VEAGDI_SURFACE Source;
    RtlZeroMemory(&Source, sizeof(Source));
    Source.Width = Icon->Width;
    Source.Height = Icon->Height;
    Source.Pitch = Icon->Width * sizeof(ULONG);
    Source.BitsPerPixel = 32;
    Source.BytesPerPixel = sizeof(ULONG);
    Source.Scan0 = Icon->Pixels;
    Source.BufferSize = (SIZE_T)Source.Pitch * Source.Height;

    return GdipBlitSurface(
        hdc,
        X,
        Y,
        Icon->Width,
        Icon->Height,
        &Source,
        0,
        0,
        255,
        VeaGdiBlitAlpha
    );
}

BOOLEAN
VEAPI
VeaUserDrawIconEx(
    IN HDC     hdc,
    IN INT     X,
    IN INT     Y,
    IN HICON   hIcon,
    IN INT     cxWidth,
    IN INT     cyWidth,
    IN UINT    istepIfAniCur,
    IN HBRUSH  hbrFlickerFreeDraw,
    IN UINT    diFlags
)
{
    UNREFERENCED_PARAMETER(istepIfAniCur);
    UNREFERENCED_PARAMETER(hbrFlickerFreeDraw);

    if ((diFlags & DI_IMAGE) == 0 ||
        (diFlags & ~(DI_MASK | DI_IMAGE | DI_COMPAT | DI_DEFAULTSIZE | DI_NOMIRROR)) != 0 ||
        cxWidth < 0 || cyWidth < 0)
    {
        return FALSE;
    }

    PCUR_OBJECT Icon = (PCUR_OBJECT)VpLookupHandle(
        (HANDLE)hIcon,
        VEA_TYPE_ICON,
        TRUE
    );
    if (!Icon || Icon->Magic != CUR_OBJECT_MAGIC || !Icon->IsIcon ||
        Icon->Width == 0 || Icon->Height == 0 ||
        Icon->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        return FALSE;
    }

    ULONG Width = (cxWidth != 0)
        ? (ULONG)cxWidth
        : ((diFlags & DI_DEFAULTSIZE) ? 32 : Icon->Width);
    ULONG Height = (cyWidth != 0)
        ? (ULONG)cyWidth
        : ((diFlags & DI_DEFAULTSIZE) ? 32 : Icon->Height);

    VEAGDI_SURFACE Source;
    RtlZeroMemory(&Source, sizeof(Source));
    Source.Width = Icon->Width;
    Source.Height = Icon->Height;
    Source.Pitch = Icon->Width * sizeof(ULONG);
    Source.BitsPerPixel = 32;
    Source.BytesPerPixel = sizeof(ULONG);
    Source.Scan0 = Icon->Pixels;
    Source.BufferSize = (SIZE_T)Source.Pitch * Source.Height;

    if (Width == Icon->Width && Height == Icon->Height)
    {
        return GdipBlitSurface(
            hdc,
            X,
            Y,
            Width,
            Height,
            &Source,
            0,
            0,
            255,
            VeaGdiBlitAlpha
        );
    }

    return GdipAlphaStretchSurface(hdc, X, Y, Width, Height, &Source);
}

BOOLEAN
VEAPI
VeaGdiDrawGlyph(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN CONST UCHAR GlyphBitmap[16],
    IN ULONG TextColorARGB,
    IN ULONG BkColorARGB,
    IN BOOLEAN TransparentBk
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    UCHAR LocalGlyph[16];

    if (!Dc || !VeaGdiCopyFromCaller(LocalGlyph, GlyphBitmap, sizeof(LocalGlyph)))
    {
        return FALSE;
    }

    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    for (ULONG i = 0; i < ViewCount; i++)
    {
        LONGLONG ViewX = (LONGLONG)Dc->OriginX + X - Batch->OriginsX[i];
        LONGLONG ViewY = (LONGLONG)Dc->OriginY + Y - Batch->OriginsY[i];

        if (ViewX >= (LONGLONG)Batch->Views[i].Width || ViewY >= (LONGLONG)Batch->Views[i].Height ||
            ViewX + 8 <= 0 || ViewY + 16 <= 0)
        {
            continue;
        }

        EngDrawGlyph8x16(&Batch->Views[i], (LONG)ViewX, (LONG)ViewY, LocalGlyph,
                         TextColorARGB, BkColorARGB, TransparentBk);
    }

    GdipReleaseSurfaceViews(Batch);
    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiDrawImage(
    IN HDC          hdc,
    IN INT          DstX,
    IN INT          DstY,
    IN ULONG        Width,
    IN ULONG        Height,
    IN CONST PULONG Pixels,
    IN UCHAR        Alpha
)
{
    return VeaGdiBlit(hdc, DstX, DstY, Width, Height, Pixels,
                      Width, Height, 0, 0, Alpha, VeaGdiBlitAlpha);
}

/* DC GOES HERE */

BOOLEAN
VEAPI
VeaGdiDeleteDC(
    IN HDC hdc
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

    /* Tolak NULL, pointer palsu, Screen DC global, maupun Window DC
       (Window DC wajib dilepas lewat ReleaseDC, bukan DeleteDC) */
    if (!Dc || Dc == gScreenDc || Dc->hWnd != NULL)
    {
        return FALSE;
    }

    if (Dc->IsMemoryDc && Dc->hBitmap)
    {
        if (!VEA_HANDLE_IS_STOCK(Dc->hBitmap))
        {
            PGDI_BITMAP_OBJECT Bmp = GdipValidateBitmapHandle(Dc->hBitmap);
            if (Bmp && Bmp->SelectedByDc > 0)
            {
                Bmp->SelectedByDc--;
            }
        }
        Dc->hBitmap = NULL;
    }

    return GdipFreeDc(hdc);
}

HDC
VEAPI
VeaUserGetDCEx(
    IN HWND   hWnd,
    IN HANDLE hrgnClip,
    IN ULONG  Flags
)
{
    /* Jalur ReleaseDC(hWnd, hDC) lewat syscall yang sama */
    if (Flags & DCX_INTERNAL_RELEASE)
    {
        HDC hdc = (HDC)hrgnClip;
        PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);

        if (!Dc || Dc == gScreenDc)
        {
            return NULL;
        }

        if (hWnd != NULL && Dc->hWnd != hWnd)
        {
            return NULL;
        }

        if (Dc->HasDirty && Dc->pPdev)
        {
            LONG ScrW = (LONG)Dc->pPdev->PrimarySurface.Width;
            LONG ScrH = (LONG)Dc->pPdev->PrimarySurface.Height;
            LONG L = (Dc->DirtyLeft   < 0)    ? 0    : Dc->DirtyLeft;
            LONG T = (Dc->DirtyTop    < 0)    ? 0    : Dc->DirtyTop;
            LONG R = (Dc->DirtyRight  > ScrW) ? ScrW : Dc->DirtyRight;
            LONG B = (Dc->DirtyBottom > ScrH) ? ScrH : Dc->DirtyBottom;

            if (L < R && T < B)
            {
                EngPresentPdevRect(Dc->pPdev, L, T, (ULONG)(R - L), (ULONG)(B - T));
            }
            Dc->HasDirty = FALSE;
        }

        return GdiReleaseWindowDC(hdc) ? (HDC)1 : NULL;
    }

    UNREFERENCED_PARAMETER(hrgnClip);

    /* GetDC(NULL) / GetWindowDC(NULL) -> DC seluruh layar */
    if (hWnd == NULL)
    {
        return GdiCreateWindowDC(NULL, 0, 0, 0, 0);
    }

    PWND_OBJECT Wnd = WndLookupHandle(hWnd);
    if (!Wnd)
    {
        return NULL;
    }

    BOOLEAN IsChild = ((Wnd->Style & WS_CHILD) != 0);
    LONG    OriginX;
    LONG    OriginY;
    LONG    ClipL, ClipT, ClipR, ClipB;
    ULONG   Width;
    ULONG   Height;

    if (IsChild)
    {
        ULONG SbRight = 0, SbBottom = 0;
        WndGetScrollBarInsets(Wnd, &SbRight, &SbBottom);
        WndGetClippedClientRect(Wnd, &OriginX, &OriginY, &ClipL, &ClipT, &ClipR, &ClipB);
        Width  = (Wnd->Width  > SbRight)  ? (Wnd->Width  - SbRight)  : 0;
        Height = (Wnd->Height > SbBottom) ? (Wnd->Height - SbBottom) : 0;
    }
    else if (Flags & DCX_WINDOW)
    {
        OriginX = Wnd->X;
        OriginY = Wnd->Y;
        Width   = Wnd->Width;
        Height  = Wnd->Height;
        ClipL   = OriginX;
        ClipT   = OriginY;
        ClipR   = OriginX + (LONG)Width;
        ClipB   = OriginY + (LONG)Height;
    }
    else
    {
        BOOLEAN Framed = WndHasFrame(Wnd);
        LONG TopInset = Framed
                        ? (WND_TITLEBAR_HEIGHT + (Wnd->hMenu != NULL ? WND_MENUBAR_HEIGHT : 0))
                        : 0;
        ULONG SbRight = 0, SbBottom = 0;
        WndGetScrollBarInsets(Wnd, &SbRight, &SbBottom);

        OriginX = Framed ? (Wnd->X + WND_BORDER_WIDTH) : Wnd->X;
        OriginY = Framed ? (Wnd->Y + TopInset)         : Wnd->Y;

        ULONG BaseW = Framed
                    ? ((Wnd->Width > (2 * WND_BORDER_WIDTH)) ? (Wnd->Width - (2 * WND_BORDER_WIDTH)) : 0)
                    : Wnd->Width;
        ULONG BaseH = Framed
                    ? ((Wnd->Height > (ULONG)(TopInset + WND_BORDER_WIDTH))
                        ? (Wnd->Height - (ULONG)TopInset - WND_BORDER_WIDTH) : 0)
                    : Wnd->Height;

        Width  = (BaseW > SbRight)  ? (BaseW - SbRight)  : 0;
        Height = (BaseH > SbBottom) ? (BaseH - SbBottom) : 0;
        ClipL  = OriginX;
        ClipT  = OriginY;
        ClipR  = OriginX + (LONG)Width;
        ClipB  = OriginY + (LONG)Height;
    }

    WndDereference(Wnd);

    if (Width == 0 || Height == 0 || ClipL >= ClipR || ClipT >= ClipB)
    {
        return NULL;
    }

    HDC hdc = GdiCreateWindowDC(hWnd, OriginX, OriginY, Width, Height);
    if (hdc)
    {
        PGDI_DC_OBJECT DcObj = VeaGdiGetDc(hdc);
        if (DcObj)
        {
            DcObj->ClipLeft   = ClipL;
            DcObj->ClipTop    = ClipT;
            DcObj->ClipRight  = ClipR;
            DcObj->ClipBottom = ClipB;
        }
    }

    return hdc;
}

BOOLEAN
VEAPI
VeaGdiStretchBlt(
    IN HDC   hdc,
    IN INT   DstX,
    IN INT   DstY,
    IN ULONG DstWidth,
    IN ULONG DstHeight,
    IN HDC   hdcSrc,
    IN INT   SrcX,
    IN INT   SrcY,
    IN ULONG SrcWidth,
    IN ULONG SrcHeight
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    PGDI_DC_OBJECT SrcDc = VeaGdiGetDc(hdcSrc);
    PGDI_BITMAP_OBJECT SrcBmp = GdipResolveDcBitmap(SrcDc);

    if (!Dc || !SrcBmp || !SrcBmp->Pixels ||
        DstWidth == 0 || DstHeight == 0 || SrcWidth == 0 || SrcHeight == 0 ||
        DstWidth > GDI_MAX_BITMAP_DIM || DstHeight > GDI_MAX_BITMAP_DIM)
    {
        return FALSE;
    }

    if (SrcX < 0 || SrcY < 0 ||
        SrcWidth > SrcBmp->Width || SrcHeight > SrcBmp->Height ||
        (ULONG)SrcX > SrcBmp->Width - SrcWidth ||
        (ULONG)SrcY > SrcBmp->Height - SrcHeight)
    {
        return FALSE;
    }

    VEAGDI_SURFACE SrcView;
    GdipInitBitmapSourceSurface(SrcBmp, &SrcView);

    ULONG RetryCount = 0;

RetryStretch:
    LONG StartSeq = gWindowLayoutSeq;
    BOOLEAN NeedRetry = FALSE;
    PGDI_SURFACE_VIEW_BATCH Batch = NULL;
    ULONG ViewCount = GdipAcquireSurfaceViews(Dc, &Batch);
    if (ViewCount == 0)
    {
        return (Dc->hWnd != NULL);
    }

    _VEA_TRY
    {
        for (ULONG i = 0; i < ViewCount; i++)
        {
            PVEAGDI_SURFACE View = &Batch->Views[i];
            LONGLONG ViewX = (LONGLONG)Dc->OriginX + DstX - Batch->OriginsX[i];
            LONGLONG ViewY = (LONGLONG)Dc->OriginY + DstY - Batch->OriginsY[i];

            if (ViewX >= (LONGLONG)View->Width || ViewY >= (LONGLONG)View->Height ||
                ViewX + (LONGLONG)DstWidth <= 0 || ViewY + (LONGLONG)DstHeight <= 0)
            {
                continue;
            }

            LONG ClipL = (ViewX < 0) ? 0 : (LONG)ViewX;
            LONG ClipT = (ViewY < 0) ? 0 : (LONG)ViewY;
            LONG ClipR = (ViewX + (LONGLONG)DstWidth  > (LONGLONG)View->Width)
                         ? (LONG)View->Width  : (LONG)(ViewX + (LONGLONG)DstWidth);
            LONG ClipB = (ViewY + (LONGLONG)DstHeight > (LONGLONG)View->Height)
                         ? (LONG)View->Height : (LONG)(ViewY + (LONGLONG)DstHeight);

            for (LONG dy = ClipT; dy < ClipB; dy++)
            {
                /* Cek tiap 16 baris scanline apakah ada window yang bergeser */
                if (Dc->hWnd != NULL && !Dc->IsMemoryDc &&
                    ((dy - ClipT) & 15) == 0 &&
                    gWindowLayoutSeq != StartSeq && RetryCount < 8)
                {
                    NeedRetry = TRUE;
                    break;
                }

                ULONG RelY = (ULONG)((LONGLONG)dy - ViewY);
                ULONG Sy   = (ULONG)SrcY + (RelY * SrcHeight) / DstHeight;
                PULONG SrcRow = (PULONG)((PUCHAR)SrcView.Scan0 + (SIZE_T)Sy * SrcView.Pitch);
                PULONG DstRow = (PULONG)((PUCHAR)View->Scan0 + (SIZE_T)dy * View->Pitch);

                for (LONG dx = ClipL; dx < ClipR; dx++)
                {
                    ULONG RelX = (ULONG)((LONGLONG)dx - ViewX);
                    ULONG Sx   = (ULONG)SrcX + (RelX * SrcWidth) / DstWidth;
                    DstRow[dx] = SrcRow[Sx];
                }
            }

            if (NeedRetry)
            {
                break;
            }

            GdiAccumulateDirtyRect(
                Dc,
                Batch->OriginsX[i] + ClipL,
                Batch->OriginsY[i] + ClipT,
                Batch->OriginsX[i] + ClipR,
                Batch->OriginsY[i] + ClipB
            );
        }
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        GdipReleaseSurfaceViews(Batch);
        return FALSE;
    }
    _VEA_END

    GdipReleaseSurfaceViews(Batch);

    if (NeedRetry)
    {
        RetryCount++;
        goto RetryStretch;
    }

    return TRUE;
}

HDC
VEAPI
VeaGdiCreateCompatibleDC(
    IN HDC hdc
)
{
    UNREFERENCED_PARAMETER(hdc);

    HBITMAP hDefaultBmp = GdipGetDefaultStockBitmap();
    if (!hDefaultBmp)
    {
        return NULL;
    }

    PGDI_DC_OBJECT MemDc = GdipAllocateDc();
    if (!MemDc)
    {
        return NULL;
    }

    MemDc->IsMemoryDc = TRUE;
    MemDc->hBitmap    = hDefaultBmp;
    MemDc->ClipLeft   = 0;
    MemDc->ClipTop    = 0;
    MemDc->ClipRight  = 1;
    MemDc->ClipBottom = 1;

    return MemDc->hDC;
}

/* EOF */