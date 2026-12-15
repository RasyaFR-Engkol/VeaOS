/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : cursor.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Cursor Management & Resource Parsing
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include "userapi_priv.h"

/* Revision History ------------------------------------------------------
- DATE       : 22-11-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Creating file cursor.c
- DATE       : 24-11-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Migrate default cursor bitmap from .asm to .rsrc
- --------------------------------------------------------------------- */

HCURSOR            ghDefaultArrowCursor = NULL;

static
HCURSOR
UserpParseBmpToCursor(
    IN CONST UCHAR *BmpData,
    IN SIZE_T       DataSize,
    IN LONG         HotX,
    IN LONG         HotY,
    IN ULONG        Flags
)
{
    if (!BmpData || DataSize < 54 || BmpData[0] != 'B' || BmpData[1] != 'M')
    {
        return NULL;
    }

    ULONG  PixelOffset = *(const ULONG  *)(BmpData + 0x0A);
    LONG   RawWidth    = *(const LONG   *)(BmpData + 0x12);
    LONG   RawHeight   = *(const LONG   *)(BmpData + 0x16);
    USHORT Bpp         = *(const USHORT *)(BmpData + 0x1C);

    if (RawWidth <= 0 || RawWidth > MAX_CURSOR_DIM || RawHeight == 0 ||
        (Bpp != 24 && Bpp != 32))
    {
        return NULL;
    }

    BOOLEAN BottomUp = (RawHeight > 0);
    ULONG   Width    = (ULONG)RawWidth;
    ULONG   Height   = (ULONG)(BottomUp ? RawHeight : -RawHeight);

    if (Height > MAX_CURSOR_DIM)
    {
        return NULL;
    }

    ULONG BytesPerPixel = Bpp / 8;
    ULONG RowStride     = ((Width * BytesPerPixel) + 3) & ~3UL;

    if (PixelOffset + (RowStride * Height) > DataSize)
    {
        return NULL;
    }

    ULONG LocalPixels[MAX_CURSOR_DIM * MAX_CURSOR_DIM];
    const UCHAR *PixelBase = BmpData + PixelOffset;
    BOOLEAN HasAlphaChannel = FALSE;

    if (Bpp == 32)
    {
        for (ULONG y = 0; y < Height && !HasAlphaChannel; y++)
        {
            const UCHAR *RowPtr = PixelBase + (y * RowStride);
            for (ULONG x = 0; x < Width; x++)
            {
                if (RowPtr[x * 4 + 3] != 0)
                {
                    HasAlphaChannel = TRUE;
                    break;
                }
            }
        }
    }

    for (ULONG y = 0; y < Height; y++)
    {
        ULONG SrcRow = BottomUp ? (Height - 1 - y) : y;
        const UCHAR *RowPtr = PixelBase + (SrcRow * RowStride);

        for (ULONG x = 0; x < Width; x++)
        {
            UCHAR B = RowPtr[x * BytesPerPixel + 0];
            UCHAR G = RowPtr[x * BytesPerPixel + 1];
            UCHAR R = RowPtr[x * BytesPerPixel + 2];
            UCHAR A = (Bpp == 32) ? RowPtr[x * BytesPerPixel + 3] : 0xFF;

            ULONG Rgb = ((ULONG)R << 16) | ((ULONG)G << 8) | (ULONG)B;

            if (Rgb == 0xFF00FF)
            {
                LocalPixels[y * Width + x] = 0x00000000;
            }
            else if (Bpp == 32 && HasAlphaChannel)
            {
                LocalPixels[y * Width + x] = ((ULONG)A << 24) | Rgb;
            }
            else
            {
                LocalPixels[y * Width + x] = 0xFF000000 | Rgb;
            }
        }
    }

    return VeaUserCreateCursor(Width, Height, HotX, HotY, Flags, LocalPixels);
}

VOID
VEAPI
UserapiInitDefaultCursor(VOID)
{
    if (!ghDefaultArrowCursor)
    {
        CONST RESOURCE_DATA_ENTRY *ResEntry = UserFindResourceEx(
            gUserApiModule,
            MAKEINTRESOURCE(RT_BITMAP),
            MAKEINTRESOURCE(IDB_32X32_CURSOR),
            LANG_NEUTRAL
        );

        if (ResEntry)
        {
            CONST UCHAR *BmpData = (CONST UCHAR *)UserLockResource(gUserApiModule, ResEntry);
            ULONG BmpSize        = UserSizeofResource(gUserApiModule, ResEntry);

            ghDefaultArrowCursor = UserpParseBmpToCursor(
                BmpData,
                BmpSize,
                0,
                0,
                TRUE
            );
        }
        else
        {
            KdPrintf("[USERAPI/CUR] Gagal menemukan resource IDB_DEFAULT_CURSOR (%u)\n",
                     IDB_DEFAULT_CURSOR);
        }
    }

    if (ghDefaultArrowCursor)
    {
        SetCursor(ghDefaultArrowCursor);
    }
}

HCURSOR
WINAPI
LoadCursorA(
    IN HINSTANCE hInstance,
    IN PSTR      lpCursorName
)
{
    if (!lpCursorName)
    {
        return NULL;
    }

    if (hInstance == NULL && IS_INTRESOURCE(lpCursorName))
    {
        if (!ghDefaultArrowCursor)
        {
            UserapiInitDefaultCursor();
        }
        return ghDefaultArrowCursor;
    }

    if (hInstance != NULL)
    {
        CONST RESOURCE_DATA_ENTRY *ResEntry = UserFindResourceEx(
            (HMODULE)hInstance,
            MAKEINTRESOURCE(RT_BITMAP),
            lpCursorName,
            LANG_NEUTRAL
        );

        if (!ResEntry)
        {
            ResEntry = UserFindResourceEx(
                (HMODULE)hInstance,
                MAKEINTRESOURCE(RT_CURSOR),
                lpCursorName,
                LANG_NEUTRAL
            );
        }

        if (ResEntry)
        {
            CONST UCHAR *ResData = (CONST UCHAR *)UserLockResource((HMODULE)hInstance, ResEntry);
            ULONG ResSize        = UserSizeofResource((HMODULE)hInstance, ResEntry);
            return UserpParseBmpToCursor(ResData, ResSize, 0, 0, 0);
        }
    }

    return NULL;
}

HCURSOR
WINAPI
SetCursor(
    IN HCURSOR hCursor
)
{
    return VeaUserSetCursor(hCursor);
}

HCURSOR
WINAPI
GetCursor(VOID)
{
    return VeaUserGetCursor();
}

HCURSOR
WINAPI
CreateCursor(
    IN HINSTANCE   hInst,
    IN INT         xHotSpot,
    IN INT         yHotSpot,
    IN INT         nWidth,
    IN INT         nHeight,
    IN CONST VOID *pvANDPlane,
    IN CONST VOID *pvXORPlane
)
{
    UNREFERENCED_PARAMETER(hInst);

    if (!pvANDPlane || !pvXORPlane ||
        nWidth <= 0 || nHeight <= 0 ||
        nWidth > MAX_CURSOR_DIM || nHeight > MAX_CURSOR_DIM)
    {
        return NULL;
    }

    ULONG LocalPixels[MAX_CURSOR_DIM * MAX_CURSOR_DIM];
    CONST UCHAR *AndBytes = (CONST UCHAR *)pvANDPlane;
    CONST UCHAR *XorBytes = (CONST UCHAR *)pvXORPlane;
    ULONG RowBytes        = ((ULONG)nWidth + 7) / 8;

    for (ULONG y = 0; y < (ULONG)nHeight; y++)
    {
        for (ULONG x = 0; x < (ULONG)nWidth; x++)
        {
            UCHAR Mask     = (UCHAR)(0x80 >> (x & 7));
            ULONG ByteIx   = y * RowBytes + (x >> 3);
            BOOLEAN AndBit = ((AndBytes[ByteIx] & Mask) != 0);
            BOOLEAN XorBit = ((XorBytes[ByteIx] & Mask) != 0);

            if (AndBit && !XorBit)
            {
                LocalPixels[y * (ULONG)nWidth + x] = 0x00000000;
            }
            else if (!AndBit && !XorBit)
            {
                LocalPixels[y * (ULONG)nWidth + x] = 0xFF000000;
            }
            else
            {
                LocalPixels[y * (ULONG)nWidth + x] = 0xFFFFFFFF;
            }
        }
    }

    return VeaUserCreateCursor(
        (ULONG)nWidth,
        (ULONG)nHeight,
        (LONG)xHotSpot,
        (LONG)yHotSpot,
        0,
        LocalPixels
    );
}

BOOL
WINAPI
DestroyCursor(
    IN HCURSOR hCursor
)
{
    return VeaUserDestroyCursor(hCursor) ? TRUE : FALSE;
}

HICON
WINAPI
CreateIcon(
    IN HINSTANCE hInstance,
    IN INT nWidth,
    IN INT nHeight,
    IN BYTE cPlanes,
    IN BYTE cBitsPixel,
    IN CONST BYTE *lpbANDbits,
    IN CONST BYTE *lpbXORbits
)
{
    return VeaUserCreateIcon(
        hInstance,
        nWidth,
        nHeight,
        cPlanes,
        cBitsPixel,
        lpbANDbits,
        lpbXORbits
    );
}

BOOL
WINAPI
DestroyIcon(
    IN HICON hIcon
)
{
    return VeaUserDestroyIcon(hIcon) ? TRUE : FALSE;
}

BOOL
WINAPI
DrawIcon(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN HICON hIcon
)
{
    return VeaUserDrawIcon(hdc, X, Y, hIcon) ? TRUE : FALSE;
}

BOOL
WINAPI
DrawIconEx(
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
    return VeaUserDrawIconEx(
        hdc,
        X,
        Y,
        hIcon,
        cxWidth,
        cyWidth,
        istepIfAniCur,
        hbrFlickerFreeDraw,
        diFlags
    ) ? TRUE : FALSE;
}

BOOL
WINAPI
GetCursorPos(
    OUT LPPOINT lpPoint
)
{
    if (!lpPoint)
    {
        return FALSE;
    }

    return VeaUserGetCursorPos(lpPoint) ? TRUE : FALSE;
}

BOOL
WINAPI
SetCursorPos(
    IN INT X,
    IN INT Y
)
{
    return VeaUserSetCursorPos((LONG)X, (LONG)Y) ? TRUE : FALSE;
}

INT
WINAPI
ShowCursor(
    IN BOOL bShow
)
{
    return VeaUserShowCursor(bShow ? TRUE : FALSE);
}

HWND
WINAPI
SetCapture(
    IN HWND hWnd
)
{
    return VeaUserSetCapture(hWnd);
}

HWND
WINAPI
GetCapture(VOID)
{
    return VeaUserGetCapture();
}

BOOL
WINAPI
ReleaseCapture(VOID)
{
    return VeaUserReleaseCapture() ? TRUE : FALSE;
}

/* EOF */