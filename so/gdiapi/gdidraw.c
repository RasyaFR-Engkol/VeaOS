/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : gdidraw.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : GDI Draw
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "gdi.h"

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file gdidraw.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static LIST_ENTRY gUserBitmapListHead;
static BOOLEAN    gUserBitmapListInit = FALSE;

/* PRIVATE ****************************************************************/

static VOID
GdipEnsureUserBitmapList(VOID)
{
    if (!gUserBitmapListInit)
    {
        InitializeListHead(&gUserBitmapListHead);
        gUserBitmapListInit = TRUE;
    }
}

PGDI_USER_BITMAP
VEAPI
GdipGetUserBitmap(
    IN HBITMAP hBmp
)
{
    if (!hBmp || !gUserBitmapListInit)
    {
        return NULL;
    }

    for (PLIST_ENTRY Entry = gUserBitmapListHead.Flink;
         Entry != &gUserBitmapListHead;
         Entry = Entry->Flink)
    {
        PGDI_USER_BITMAP Bmp = CONTAINING_RECORD(Entry, GDI_USER_BITMAP, ListEntry);
        if ((HBITMAP)Bmp == hBmp && Bmp->Magic == GDI_USER_BITMAP_MAGIC)
        {
            return Bmp;
        }
    }

    return NULL;
}

BOOLEAN
VEAPI
GdipDeleteUserBitmap(
    IN HBITMAP hBmp
)
{
    PGDI_USER_BITMAP Bmp = GdipGetUserBitmap(hBmp);
    if (!Bmp)
    {
        return FALSE;
    }

    RemoveEntryList(&Bmp->ListEntry);
    Bmp->Magic = 0;
    RtlFreeHeap(RtlGetProcessHeap(), 0, Bmp);
    return TRUE;
}

HBITMAP
VEAPI
GdipGetDcSelectedBitmap(
    IN HDC hdc
)
{
    PGDI_DC_ATTR Attr = GdipFindDcAttr(hdc);
    return Attr ? Attr->SelectedBitmap : NULL;
}

/* PUBLIC *****************************************************************/

HBRUSH
WINAPI
CreateSolidBrush(
    IN ULONG crColor
)
{
    return VeaGdiCreateSolidBrush(crColor);
}

HPEN
WINAPI
CreatePen(
    IN INT   fnPenStyle,
    IN INT   nWidth,
    IN ULONG crColor
)
{
    return VeaGdiCreatePen(fnPenStyle, nWidth, crColor);
}

HGDIOBJ
WINAPI
GetStockObject(
    IN INT fnObject
)
{
    return VeaGdiGetStockObject(fnObject);
}

BOOL
WINAPI
MoveToEx(
    IN  HDC     hdc,
    IN  INT     X,
    IN  INT     Y,
    OUT LPPOINT lpPoint
)
{
    if (!hdc)
    {
        return FALSE;
    }

    return VeaGdiMoveToEx(hdc, X, Y, lpPoint) ? TRUE : FALSE;
}

BOOL
WINAPI
LineTo(
    IN HDC hdc,
    IN INT nXEnd,
    IN INT nYEnd
)
{
    if (!hdc)
    {
        return FALSE;
    }

    return VeaGdiLineToCurrent(hdc, nXEnd, nYEnd) ? TRUE : FALSE;
}

BOOL
WINAPI
Rectangle(
    IN HDC hdc,
    IN INT nLeftRect,
    IN INT nTopRect,
    IN INT nRightRect,
    IN INT nBottomRect
)
{
    if (!hdc)
    {
        return FALSE;
    }

    return VeaGdiRectangle(hdc, nLeftRect, nTopRect, nRightRect, nBottomRect) ? TRUE : FALSE;
}

INT
WINAPI
FrameRect(
    IN HDC        hdc,
    IN CONST RECT *lprc,
    IN HBRUSH     hbr
)
{
    if (!hdc || !lprc || !hbr)
    {
        return 0;
    }

    return VeaGdiFrameRect(hdc, (PRECT)lprc, hbr) ? 1 : 0;
}

BOOL
WINAPI
PtInRect(
    IN CONST RECT *lprc,
    IN POINT       pt
)
{
    if (!lprc)
    {
        return FALSE;
    }

    return (pt.x >= lprc->left &&
            pt.x <  lprc->right &&
            pt.y >= lprc->top &&
            pt.y <  lprc->bottom) ? TRUE : FALSE;
}

BOOL
WINAPI
OffsetRect(
    IN OUT PRECT lprc,
    IN INT       dx,
    IN INT       dy
)
{
    if (!lprc)
    {
        return FALSE;
    }

    LONGLONG Left = (LONGLONG)lprc->left + dx;
    LONGLONG Right = (LONGLONG)lprc->right + dx;
    LONGLONG Top = (LONGLONG)lprc->top + dy;
    LONGLONG Bottom = (LONGLONG)lprc->bottom + dy;
    if (Left < -2147483648LL || Left > 2147483647LL ||
        Right < -2147483648LL || Right > 2147483647LL ||
        Top < -2147483648LL || Top > 2147483647LL ||
        Bottom < -2147483648LL || Bottom > 2147483647LL)
    {
        return FALSE;
    }

    lprc->left = (LONG)Left;
    lprc->right = (LONG)Right;
    lprc->top = (LONG)Top;
    lprc->bottom = (LONG)Bottom;
    return TRUE;
}

ULONG
WINAPI
SetPixel(
    IN HDC   hdc,
    IN INT   X,
    IN INT   Y,
    IN ULONG crColor
)
{
    if (!hdc)
    {
        return 0xFFFFFFFF;
    }

    ULONG Argb = ((crColor & 0xFF000000) == 0) ? (0xFF000000 | crColor) : crColor;
    ULONG Result = VeaGdiSetPixel(hdc, X, Y, Argb);
    return (Result != 0) ? Result : 0xFFFFFFFF;
}

ULONG
WINAPI
GetPixel(
    IN HDC hdc,
    IN INT X,
    IN INT Y
)
{
    if (!hdc)
    {
        return 0xFFFFFFFF;
    }

    return VeaGdiGetPixel(hdc, X, Y);
}

BOOL
WINAPI
BitBlt(
    IN HDC   hdcDest,
    IN INT   x,
    IN INT   y,
    IN INT   cx,
    IN INT   cy,
    IN HDC   hdcSrc,
    IN INT   x1,
    IN INT   y1,
    IN ULONG rop
)
{
    UNREFERENCED_PARAMETER(rop);

    if (!hdcDest || !hdcSrc || cx <= 0 || cy <= 0)
    {
        return FALSE;
    }

    return VeaGdiBitBlt(
        hdcDest,
        x, y,
        (ULONG)cx, (ULONG)cy,
        hdcSrc,
        x1, y1
    ) ? TRUE : FALSE;
}

BOOL
WINAPI
StretchBlt(
    IN HDC   hdcDest,
    IN INT   xDest,
    IN INT   yDest,
    IN INT   wDest,
    IN INT   hDest,
    IN HDC   hdcSrc,
    IN INT   xSrc,
    IN INT   ySrc,
    IN INT   wSrc,
    IN INT   hSrc,
    IN ULONG rop
)
{
    UNREFERENCED_PARAMETER(rop);

    if (!hdcDest || !hdcSrc || wDest <= 0 || hDest <= 0 || wSrc <= 0 || hSrc <= 0)
    {
        return FALSE;
    }

    return VeaGdiStretchBlt(
        hdcDest,
        xDest, yDest,
        (ULONG)wDest, (ULONG)hDest,
        hdcSrc,
        xSrc, ySrc,
        (ULONG)wSrc, (ULONG)hSrc
    ) ? TRUE : FALSE;
}

HBITMAP
WINAPI
CreateBitmap(
    IN INT         nWidth,
    IN INT         nHeight,
    IN UINT        nPlanes,
    IN UINT        nBitCount,
    IN CONST VOID *lpBits
)
{
    return VeaGdiCreateBitmap(nWidth, nHeight, nPlanes, nBitCount, lpBits);
}

HBITMAP
WINAPI
CreateCompatibleBitmap(
    IN HDC hdc,
    IN INT nWidth,
    IN INT nHeight
)
{
    return VeaGdiCreateCompatibleBitmap(hdc, nWidth, nHeight);
}

INT
WINAPI
GetObjectA(
    IN  HANDLE h,
    IN  INT    c,
    OUT PVOID  pv
)
{
    if (!h)
    {
        return 0;
    }

    return VeaGdiGetObject((HGDIOBJ)h, c, pv);
}

/* EOF */