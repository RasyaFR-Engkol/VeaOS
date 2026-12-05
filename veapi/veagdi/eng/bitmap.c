/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : bitmap.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : GDI Bitmap
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 02-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file bitmap.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static GDI_BITMAP_OBJECT gDefaultStockBitmapObj;
static ULONG             gDefaultStockPixel    = 0xFF000000;
static HBITMAP           gDefaultStockBitmap   = NULL;
static BOOLEAN           gDefaultBitmapInit    = FALSE;

/* PRIVATE ****************************************************************/

VOID
GdipInitBitmapSourceSurface(
    IN  PGDI_BITMAP_OBJECT Bmp,
    OUT PVEAGDI_SURFACE    OutSurface
)
{
    RtlZeroMemory(OutSurface, sizeof(VEAGDI_SURFACE));
    OutSurface->Width         = Bmp->Width;
    OutSurface->Height        = Bmp->Height;
    OutSurface->Pitch         = Bmp->Pitch;
    OutSurface->BitsPerPixel  = Bmp->BitsPerPixel;
    OutSurface->BytesPerPixel = 4;
    OutSurface->Scan0         = Bmp->Pixels;
    OutSurface->BufferSize    = Bmp->PixelBytes;
    OutSurface->IsPrimary     = FALSE;
    OutSurface->RedMask       = 0x00FF0000;
    OutSurface->GreenMask     = 0x0000FF00;
    OutSurface->BlueMask      = 0x000000FF;
}

VOID
VEAPI
GdipInitializeDefaultBitmap(VOID)
{
    if (gDefaultBitmapInit)
    {
        return;
    }

    RtlZeroMemory(&gDefaultStockBitmapObj, sizeof(GDI_BITMAP_OBJECT));
    gDefaultStockBitmapObj.Magic        = GDI_BITMAP_MAGIC;
    gDefaultStockBitmapObj.Width        = 1;
    gDefaultStockBitmapObj.Height       = 1;
    gDefaultStockBitmapObj.Pitch        = 4;
    gDefaultStockBitmapObj.BitsPerPixel = 32;
    gDefaultStockBitmapObj.PixelBytes   = 4;
    gDefaultStockBitmapObj.StockObject  = TRUE;
    gDefaultStockBitmapObj.Pixels       = &gDefaultStockPixel;

    gDefaultStockBitmap = (HBITMAP)VpCreateHandle(
        &gDefaultStockBitmapObj,
        VEA_TYPE_BITMAP,
        VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC
    );

    if (gDefaultStockBitmap)
    {
        gDefaultBitmapInit = TRUE;
    }
}

PGDI_BITMAP_OBJECT
VEAPI
GdipValidateBitmapHandle(IN HBITMAP hBitmap)
{
    if (!hBitmap)
    {
        return NULL;
    }

    PGDI_BITMAP_OBJECT Bmp = (PGDI_BITMAP_OBJECT)VpLookupHandle(
        (HANDLE)hBitmap,
        VEA_TYPE_BITMAP,
        TRUE
    );
    if (!Bmp || Bmp->Magic != GDI_BITMAP_MAGIC || !Bmp->Pixels)
    {
        return NULL;
    }

    return Bmp;
}

PGDI_BITMAP_OBJECT
VEAPI
GdipResolveDcBitmap(IN PGDI_DC_OBJECT Dc)
{
    if (!Dc || !Dc->IsMemoryDc || !Dc->hBitmap)
    {
        return NULL;
    }

    return GdipValidateBitmapHandle(Dc->hBitmap);
}

HBITMAP
VEAPI
GdipGetDefaultStockBitmap(VOID)
{
    if (!gDefaultBitmapInit)
    {
        GdipInitializeDefaultBitmap();
    }
    return gDefaultStockBitmap;
}

HBITMAP
VEAPI
VeaGdiCreateBitmap(
    IN INT         nWidth,
    IN INT         nHeight,
    IN UINT        nPlanes,
    IN UINT        nBitCount,
    IN CONST VOID *lpBits OPTIONAL
)
{
    UNREFERENCED_PARAMETER(nPlanes);

    /* Cegah integer overflow pada 32-bit saat menghitung PixelBytes */
    if (nWidth <= 0 || nHeight <= 0 ||
        (ULONG)nWidth > GDI_MAX_BITMAP_DIM ||
        (ULONG)nHeight > GDI_MAX_BITMAP_DIM)
    {
        return NULL;
    }

    /* Saat ini pipeline 2D VeaOS distandardisasi ke 32-bpp ARGB */
    if (nBitCount != 32 && nBitCount != 24 && nBitCount != 1)
    {
        return NULL;
    }

    ULONG Width      = (ULONG)nWidth;
    ULONG Height     = (ULONG)nHeight;
    ULONG Pitch      = Width * sizeof(ULONG);
    ULONG PixelBytes = Pitch * Height;
    BOOLEAN IsUser   = (KeGetPreviousMode() == UserMode);

    if (lpBits != NULL && IsUser)
    {
        ULONG_PTR Start = (ULONG_PTR)lpBits;
        ULONG_PTR End   = Start + (ULONG_PTR)PixelBytes;
        if (Start >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            End < Start ||
            End >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return NULL;
        }
    }

    PGDI_BITMAP_OBJECT Bmp = (PGDI_BITMAP_OBJECT)GDI_POOL_ALLOC(
        sizeof(GDI_BITMAP_OBJECT) + PixelBytes
    );
    if (!Bmp)
    {
        return NULL;
    }

    RtlZeroMemory(Bmp, sizeof(GDI_BITMAP_OBJECT) + PixelBytes);
    Bmp->Magic        = GDI_BITMAP_MAGIC;
    Bmp->Width        = Width;
    Bmp->Height       = Height;
    Bmp->Pitch        = Pitch;
    Bmp->BitsPerPixel = 32;
    Bmp->PixelBytes   = PixelBytes;
    Bmp->SelectedByDc = 0;
    Bmp->StockObject  = FALSE;
    Bmp->Pixels       = (PULONG)((PUCHAR)Bmp + sizeof(GDI_BITMAP_OBJECT));

    if (lpBits != NULL)
    {
        if (IsUser)
        {
            _VEA_TRY
            {
                RtlCopyMemory(Bmp->Pixels, (PVOID)lpBits, PixelBytes);
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Bmp->Magic = 0;
                GDI_POOL_FREE(Bmp);
                return NULL;
            }
            _VEA_END
        }
        else
        {
            RtlCopyMemory(Bmp->Pixels, (PVOID)lpBits, PixelBytes);
        }
    }

    HBITMAP hBmp = (HBITMAP)VpCreateHandle(Bmp, VEA_TYPE_BITMAP, 0);
    if (!hBmp)
    {
        Bmp->Magic = 0;
        GDI_POOL_FREE(Bmp);
        return NULL;
    }

    return hBmp;
}

HBITMAP
VEAPI
VeaGdiCreateCompatibleBitmap(
    IN HDC hdc,
    IN INT nWidth,
    IN INT nHeight
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc)
    {
        return NULL;
    }

    return VeaGdiCreateBitmap(nWidth, nHeight, 1, 32, NULL);
}

BOOLEAN
VEAPI
VeaGdiGetBitmapInfo(
    IN  HBITMAP hBitmap,
    OUT PBITMAP OutBitmap
)
{
    PGDI_BITMAP_OBJECT Bmp = GdipValidateBitmapHandle(hBitmap);
    if (!Bmp || !OutBitmap)
    {
        return FALSE;
    }

    BOOLEAN IsUser = (KeGetPreviousMode() == UserMode);
    if (IsUser)
    {
        ULONG_PTR Start = (ULONG_PTR)OutBitmap;
        ULONG_PTR End   = Start + sizeof(BITMAP);
        if (Start >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            End < Start ||
            End >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return FALSE;
        }
    }

    BITMAP LocalBm;
    RtlZeroMemory(&LocalBm, sizeof(BITMAP));
    LocalBm.bmType       = 0;
    LocalBm.bmWidth      = (LONG)Bmp->Width;
    LocalBm.bmHeight     = (LONG)Bmp->Height;
    LocalBm.bmWidthBytes = (LONG)Bmp->Pitch;
    LocalBm.bmPlanes     = 1;
    LocalBm.bmBitsPixel  = (WORD)Bmp->BitsPerPixel;
    LocalBm.bmBits       = NULL; /* DDB kernel: pointer pool tidak diekspos ke user-mode */

    if (IsUser)
    {
        _VEA_TRY
        {
            RtlCopyMemory(OutBitmap, &LocalBm, sizeof(BITMAP));
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(OutBitmap, &LocalBm, sizeof(BITMAP));
    }

    return TRUE;
}

BOOLEAN
VEAPI
VeaGdiDeleteBitmap(
    IN HBITMAP hBitmap
)
{
    if (!hBitmap)
    {
        return FALSE;
    }

    if (VEA_HANDLE_IS_STOCK(hBitmap))
    {
        return VpLookupHandle((HANDLE)hBitmap, VEA_TYPE_BITMAP, FALSE) != NULL;
    }

    PGDI_BITMAP_OBJECT Bmp = GdipValidateBitmapHandle(hBitmap);
    if (!Bmp)
    {
        return FALSE;
    }

    /* Sesuai aturan GDI: bitmap yang masih terpilih di Memory DC tidak boleh dihapus */
    if (Bmp->SelectedByDc > 0)
    {
        DPRINT("[VEAPI/BMP] Gagal hapus HBITMAP 0x%p: masih terpilih di %ld DC\n",
               hBitmap, Bmp->SelectedByDc);
        return FALSE;
    }

    if (!VpDestroyHandle((HANDLE)hBitmap, VEA_TYPE_BITMAP, TRUE))
    {
        return FALSE;
    }

    Bmp->Magic  = 0;
    Bmp->Pixels = NULL;
    GDI_POOL_FREE(Bmp);
    return TRUE;
}

/* EOF */