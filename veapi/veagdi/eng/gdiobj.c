/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : gdiobj.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : GDI Object Management
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 24-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file gdiobj.c
 * --------------------------------------------------------------------- */

static GDI_BRUSH_OBJECT gStockBrushes[6];
static GDI_PEN_OBJECT   gStockPens[3];
static HBRUSH           gStockBrushHandles[6] = { 0 };
static HPEN             gStockPenHandles[3]   = { 0 };
static BOOLEAN          gStockInitialized = FALSE;

static
ULONG
GdipArgbToColorRef(
    IN ULONG Argb
)
{
    ULONG R = (Argb >> 16) & 0xFF;
    ULONG G = (Argb >> 8)  & 0xFF;
    ULONG B = (Argb)       & 0xFF;
    return (R | (G << 8) | (B << 16));
}

VOID
VEAPI
GdipInitializeGdiObjects(VOID)
{
    if (gStockInitialized)
    {
        return;
    }

    RtlZeroMemory(gStockBrushes, sizeof(gStockBrushes));
    RtlZeroMemory(gStockPens, sizeof(gStockPens));

    ULONG BrushColors[6] = {
        0xFFFFFFFF, /* WHITE_BRUSH */
        0xFFC0C0C0, /* LTGRAY_BRUSH */
        0xFF808080, /* GRAY_BRUSH */
        0xFF404040, /* DKGRAY_BRUSH */
        0xFF000000, /* BLACK_BRUSH */
        0x00000000  /* NULL_BRUSH */
    };

    for (ULONG i = 0; i < 6; i++)
    {
        gStockBrushes[i].Magic       = GDI_BRUSH_MAGIC;
        gStockBrushes[i].Style       = (i == NULL_BRUSH) ? BS_NULL : BS_SOLID;
        gStockBrushes[i].ColorARGB   = BrushColors[i];
        gStockBrushes[i].StockObject = TRUE;

        gStockBrushHandles[i] = (HBRUSH)VpCreateHandle(
            &gStockBrushes[i],
            VEA_TYPE_BRUSH,
            VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC
        );
    }

    /* WHITE_PEN */
    gStockPens[0].Magic       = GDI_PEN_MAGIC;
    gStockPens[0].Style       = PS_SOLID;
    gStockPens[0].Width       = 1;
    gStockPens[0].ColorARGB   = 0xFFFFFFFF;
    gStockPens[0].StockObject = TRUE;
    gStockPenHandles[0]       = (HPEN)VpCreateHandle(
        &gStockPens[0], VEA_TYPE_PEN, VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC
    );

    /* BLACK_PEN */
    gStockPens[1].Magic       = GDI_PEN_MAGIC;
    gStockPens[1].Style       = PS_SOLID;
    gStockPens[1].Width       = 1;
    gStockPens[1].ColorARGB   = 0xFF000000;
    gStockPens[1].StockObject = TRUE;
    gStockPenHandles[1]       = (HPEN)VpCreateHandle(
        &gStockPens[1], VEA_TYPE_PEN, VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC
    );

    /* NULL_PEN */
    gStockPens[2].Magic       = GDI_PEN_MAGIC;
    gStockPens[2].Style       = PS_NULL;
    gStockPens[2].Width       = 0;
    gStockPens[2].ColorARGB   = 0x00000000;
    gStockPens[2].StockObject = TRUE;
    gStockPenHandles[2]       = (HPEN)VpCreateHandle(
        &gStockPens[2], VEA_TYPE_PEN, VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC
    );

    gStockInitialized = TRUE;
}

HGDIOBJ
VEAPI
VeaGdiGetStockObject(
    IN INT fnObject
)
{
    if (!gStockInitialized)
    {
        GdipInitializeGdiObjects();
    }

    if (fnObject >= WHITE_BRUSH && fnObject <= NULL_BRUSH)
    {
        return (HGDIOBJ)gStockBrushHandles[fnObject];
    }

    if (fnObject >= WHITE_PEN && fnObject <= NULL_PEN)
    {
        return (HGDIOBJ)gStockPenHandles[fnObject - WHITE_PEN];
    }

    return NULL;
}

INT
VEAPI
VeaGdiGetObject(
    IN  HGDIOBJ hObj,
    IN  INT     cbSize,
    OUT PVOID   lpBuffer OPTIONAL
)
{
    if (!hObj)
    {
        return 0;
    }

    VEA_HANDLE_TYPE ObjType = VEA_HANDLE_TYPE_OF(hObj);
    INT ReqSize = 0;

    union {
        BITMAP   Bm;
        LOGFONTA Lf;
    } LocalObj;

    RtlZeroMemory(&LocalObj, sizeof(LocalObj));

    if (ObjType == VEA_TYPE_BITMAP)
    {
        PGDI_BITMAP_OBJECT Bmp = GdipValidateBitmapHandle((HBITMAP)hObj);
        if (!Bmp)
        {
            return 0;
        }

        ReqSize = sizeof(BITMAP);
        LocalObj.Bm.bmType       = 0;
        LocalObj.Bm.bmWidth      = (LONG)Bmp->Width;
        LocalObj.Bm.bmHeight     = (LONG)Bmp->Height;
        LocalObj.Bm.bmWidthBytes = (LONG)Bmp->Pitch;
        LocalObj.Bm.bmPlanes     = 1;
        LocalObj.Bm.bmBitsPixel  = (WORD)Bmp->BitsPerPixel;
        LocalObj.Bm.bmBits       = NULL;
    }
    else if (ObjType == VEA_TYPE_FONT)
    {
        PGDI_FONT_OBJECT Font = GdipValidateFontHandle((HFONT)hObj);
        if (!Font)
        {
            return 0;
        }

        ReqSize = sizeof(LOGFONTA);
        LocalObj.Lf.lfHeight = -(INT)Font->PixelHeight;
        LocalObj.Lf.lfWeight = (LONG)Font->ParentFace->Weight;
        LocalObj.Lf.lfItalic = Font->ParentFace->Italic ? 1 : 0;

        for (ULONG i = 0; i < LF_FACESIZE - 1 && Font->ParentFace->FamilyName[i] != '\0'; i++)
        {
            LocalObj.Lf.lfFaceName[i] = Font->ParentFace->FamilyName[i];
        }
    }
    else
    {
        return 0;
    }

    if (!lpBuffer)
    {
        return ReqSize;
    }

    if (cbSize < ReqSize)
    {
        return 0;
    }

    BOOLEAN IsUser = (KeGetPreviousMode() == UserMode);
    if (IsUser)
    {
        ULONG_PTR Start = (ULONG_PTR)lpBuffer;
        ULONG_PTR End   = Start + (ULONG_PTR)ReqSize;
        if (Start >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            End < Start ||
            End >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return 0;
        }

        _VEA_TRY
        {
            RtlCopyMemory(lpBuffer, &LocalObj, (SIZE_T)ReqSize);
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(lpBuffer, &LocalObj, (SIZE_T)ReqSize);
    }

    return ReqSize;
}

HBRUSH
VEAPI
VeaGdiCreateSolidBrush(
    IN ULONG crColor
)
{
    PGDI_BRUSH_OBJECT Brush = (PGDI_BRUSH_OBJECT)GDI_POOL_ALLOC(sizeof(GDI_BRUSH_OBJECT));
    if (!Brush)
    {
        return NULL;
    }

    RtlZeroMemory(Brush, sizeof(GDI_BRUSH_OBJECT));
    Brush->Magic       = GDI_BRUSH_MAGIC;
    Brush->Style       = BS_SOLID;
    Brush->ColorARGB   = GdipNormalizeArgb(crColor);
    Brush->StockObject = FALSE;

    HBRUSH hBrush = (HBRUSH)VpCreateHandle(Brush, VEA_TYPE_BRUSH, 0);
    if (!hBrush)
    {
        GDI_POOL_FREE(Brush);
        return NULL;
    }

    return hBrush;
}

HPEN
VEAPI
VeaGdiCreatePen(
    IN INT   fnPenStyle,
    IN INT   nWidth,
    IN ULONG crColor
)
{
    PGDI_PEN_OBJECT Pen = (PGDI_PEN_OBJECT)GDI_POOL_ALLOC(sizeof(GDI_PEN_OBJECT));
    if (!Pen)
    {
        return NULL;
    }

    RtlZeroMemory(Pen, sizeof(GDI_PEN_OBJECT));
    Pen->Magic       = GDI_PEN_MAGIC;
    Pen->Style       = (fnPenStyle == PS_NULL) ? PS_NULL : PS_SOLID;
    Pen->Width       = (nWidth > 0) ? (ULONG)nWidth : 1;
    Pen->ColorARGB   = GdipNormalizeArgb(crColor);
    Pen->StockObject = FALSE;

    HPEN hPen = (HPEN)VpCreateHandle(Pen, VEA_TYPE_PEN, 0);
    if (!hPen)
    {
        GDI_POOL_FREE(Pen);
        return NULL;
    }

    return hPen;
}

BOOLEAN
VEAPI
GdipResolveBrushColor(
    IN  HBRUSH hbr,
    OUT PULONG OutColorARGB
)
{
    if (!hbr || !OutColorARGB)
    {
        return FALSE;
    }

    ULONG_PTR Raw = (ULONG_PTR)hbr;

    /* Konstanta Win32 (HBRUSH)(COLOR_* + 1) bernilai 1..31, aman karena handle valid >= 0x01030001 */
    if (Raw <= 31)
    {
        ULONG SysIdx = (ULONG)(Raw - 1);
        switch (SysIdx)
        {
            case COLOR_BACKGROUND:
                *OutColorARGB = 0xFF004E98;
                return TRUE;

            case COLOR_WINDOW:
                *OutColorARGB = 0xFFFFFFFF;
                return TRUE;

            case COLOR_BTNFACE:
            case COLOR_MENU:
                *OutColorARGB = 0xFFECE9D8;
                return TRUE;

            case COLOR_BTNSHADOW:
                *OutColorARGB = 0xFFACA899;
                return TRUE;

            case COLOR_WINDOWTEXT:
            case COLOR_BTNTEXT:
                *OutColorARGB = 0xFF000000;
                return TRUE;

            case COLOR_HIGHLIGHT:
                *OutColorARGB = 0xFF316AC5;
                return TRUE;

            default:
                *OutColorARGB = 0xFFFFFFFF;
                return TRUE;
        }
    }

    PGDI_BRUSH_OBJECT Brush = (PGDI_BRUSH_OBJECT)VpLookupHandle(
        (HANDLE)hbr,
        VEA_TYPE_BRUSH,
        TRUE
    );
    if (!Brush || Brush->Magic != GDI_BRUSH_MAGIC || Brush->Style == BS_NULL)
    {
        return FALSE;
    }

    *OutColorARGB = Brush->ColorARGB;
    return TRUE;
}

BOOLEAN
VEAPI
GdipResolvePenInfo(
    IN  HPEN   hpen,
    OUT PULONG OutColorARGB,
    OUT PULONG OutWidth
)
{
    if (!hpen || !OutColorARGB || !OutWidth)
    {
        return FALSE;
    }

    PGDI_PEN_OBJECT Pen = (PGDI_PEN_OBJECT)VpLookupHandle(
        (HANDLE)hpen,
        VEA_TYPE_PEN,
        TRUE
    );
    if (!Pen || Pen->Magic != GDI_PEN_MAGIC || Pen->Style == PS_NULL || Pen->Width == 0)
    {
        return FALSE;
    }

    *OutColorARGB = Pen->ColorARGB;
    *OutWidth     = Pen->Width;
    return TRUE;
}

HGDIOBJ
VEAPI
VeaGdiSelectObject(
    IN HDC     hdc,
    IN HGDIOBJ hgdiobj
)
{
    PGDI_DC_OBJECT Dc = VeaGdiGetDc(hdc);
    if (!Dc || !hgdiobj)
    {
        return NULL;
    }

    VEA_HANDLE_TYPE ObjType = VEA_HANDLE_TYPE_OF(hgdiobj);

    if (ObjType == VEA_TYPE_BRUSH)
    {
        PGDI_BRUSH_OBJECT Brush = (PGDI_BRUSH_OBJECT)VpLookupHandle(
            (HANDLE)hgdiobj,
            VEA_TYPE_BRUSH,
            TRUE
        );
        if (!Brush || Brush->Magic != GDI_BRUSH_MAGIC)
        {
            return NULL;
        }

        HGDIOBJ Old = (HGDIOBJ)Dc->hBrush;
        Dc->hBrush  = (HBRUSH)hgdiobj;
        return Old;
    }

    if (ObjType == VEA_TYPE_PEN)
    {
        PGDI_PEN_OBJECT Pen = (PGDI_PEN_OBJECT)VpLookupHandle(
            (HANDLE)hgdiobj,
            VEA_TYPE_PEN,
            TRUE
        );
        if (!Pen || Pen->Magic != GDI_PEN_MAGIC)
        {
            return NULL;
        }

        HGDIOBJ Old = (HGDIOBJ)Dc->hPen;
        Dc->hPen    = (HPEN)hgdiobj;
        return Old;
    }

    if (ObjType == VEA_TYPE_FONT)
    {
        PVOID Font = VpLookupHandle((HANDLE)hgdiobj, VEA_TYPE_FONT, TRUE);
        if (!Font)
        {
            return NULL;
        }

        HGDIOBJ OldFont = (HGDIOBJ)Dc->hFont;
        Dc->hFont       = (HFONT)hgdiobj;
        return OldFont;
    }

    if (ObjType == VEA_TYPE_BITMAP)
    {
        if (!Dc->IsMemoryDc)
        {
            return NULL;
        }

        PGDI_BITMAP_OBJECT NewBmp = GdipValidateBitmapHandle((HBITMAP)hgdiobj);
        if (!NewBmp)
        {
            return NULL;
        }

        HBITMAP OldBmpHandle = Dc->hBitmap;
        if (OldBmpHandle == (HBITMAP)hgdiobj)
        {
            return (HGDIOBJ)OldBmpHandle;
        }

        if (OldBmpHandle && !VEA_HANDLE_IS_STOCK(OldBmpHandle))
        {
            PGDI_BITMAP_OBJECT OldBmp = GdipValidateBitmapHandle(OldBmpHandle);
            if (OldBmp && OldBmp->SelectedByDc > 0)
            {
                OldBmp->SelectedByDc--;
            }
        }

        if (!VEA_HANDLE_IS_STOCK(hgdiobj))
        {
            NewBmp->SelectedByDc++;
        }

        Dc->hBitmap    = (HBITMAP)hgdiobj;
        Dc->OriginX    = 0;
        Dc->OriginY    = 0;
        Dc->ClipLeft   = 0;
        Dc->ClipTop    = 0;
        Dc->ClipRight  = (LONG)NewBmp->Width;
        Dc->ClipBottom = (LONG)NewBmp->Height;

        return (HGDIOBJ)OldBmpHandle;
    }

    return NULL;
}

BOOLEAN
VEAPI
VeaGdiDeleteObject(
    IN HGDIOBJ hObject
)
{
    if (!hObject)
    {
        return FALSE;
    }

    /* Stock object tidak boleh dihapus, tetapi DeleteObject tetap return TRUE */
    if (VEA_HANDLE_IS_STOCK(hObject))
    {
        return VpLookupHandle((HANDLE)hObject, VEA_TYPE_FREE, FALSE) != NULL;
    }

    VEA_HANDLE_TYPE ObjType = VEA_HANDLE_TYPE_OF(hObject);

    if (ObjType == VEA_TYPE_BRUSH)
    {
        PGDI_BRUSH_OBJECT Brush = (PGDI_BRUSH_OBJECT)VpLookupHandle(
            (HANDLE)hObject,
            VEA_TYPE_BRUSH,
            TRUE
        );
        if (!Brush || Brush->Magic != GDI_BRUSH_MAGIC)
        {
            return FALSE;
        }

        if (!VpDestroyHandle((HANDLE)hObject, VEA_TYPE_BRUSH, TRUE))
        {
            return FALSE;
        }

        Brush->Magic = 0;
        GDI_POOL_FREE(Brush);
        return TRUE;
    }

    if (ObjType == VEA_TYPE_PEN)
    {
        PGDI_PEN_OBJECT Pen = (PGDI_PEN_OBJECT)VpLookupHandle(
            (HANDLE)hObject,
            VEA_TYPE_PEN,
            TRUE
        );
        if (!Pen || Pen->Magic != GDI_PEN_MAGIC)
        {
            return FALSE;
        }

        if (!VpDestroyHandle((HANDLE)hObject, VEA_TYPE_PEN, TRUE))
        {
            return FALSE;
        }

        Pen->Magic = 0;
        GDI_POOL_FREE(Pen);
        return TRUE;
    }

    if (ObjType == VEA_TYPE_FONT)
    {
        return VeaGdiDeleteFont((HFONT)hObject);
    }

    if (ObjType == VEA_TYPE_BITMAP)
    {
        return VeaGdiDeleteBitmap((HBITMAP)hObject);
    }
    
    return FALSE;
}

VOID
VEAPI
GdipCleanupHandleObject(
    IN VEA_HANDLE_TYPE Type,
    IN PVOID           Object
)
{
    if (!Object)
    {
        return;
    }

    switch (Type)
    {
        case VEA_TYPE_DC:
        {
            PGDI_DC_OBJECT Dc = (PGDI_DC_OBJECT)Object;

            /* Lepas referensi bitmap terpilih agar SelectedByDc turun ke 0 sebelum Pass 1 */
            if (Dc->hBitmap != NULL)
            {
                PGDI_BITMAP_OBJECT SelBmp = GdipResolveDcBitmap(Dc);
                if (SelBmp->Magic == GDI_BITMAP_MAGIC && SelBmp->SelectedByDc > 0)
                {
                    InterlockedDecrement(&SelBmp->SelectedByDc);
                }
                Dc->hBitmap = NULL;
            }

            Dc->Magic = 0;
            GDI_POOL_FREE(Dc);
            break;
        }

        case VEA_TYPE_BITMAP:
        {
            PGDI_BITMAP_OBJECT Bmp = (PGDI_BITMAP_OBJECT)Object;
            Bmp->Magic  = 0;
            Bmp->Pixels = NULL;

            if (!Bmp->StockObject)
            {
                GDI_POOL_FREE(Bmp);
            }
            break;
        }

        case VEA_TYPE_FONT:
            GdipCleanupFontObject((PGDI_FONT_OBJECT)Object);
            break;

        case VEA_TYPE_FONTRES:
            GdipCleanupFontResource((PGDI_LOADED_FACE)Object);
            break;
        
        case VEA_TYPE_BRUSH:
        case VEA_TYPE_PEN:
        case VEA_TYPE_REGION:
        default:
            GDI_POOL_FREE(Object);
            break;
    }
}

/* EOF */