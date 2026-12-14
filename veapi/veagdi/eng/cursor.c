/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : cursor.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Cursor handling
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
- DATE       : 22-11-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Creating file cursor.c
- --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

GDI_CURSOR_STATE gCursor = { .ShowCount = 0 };
KSPIN_LOCK       gCursorLock;
BOOLEAN          gCursorLockInit = FALSE;
ULONG            gCursorStagingBuf[MAX_CURSOR_SIZE * MAX_CURSOR_SIZE];
HCURSOR          gDefaultArrowCursor  = NULL;
HCURSOR          gCurrentCursorHandle = NULL;

/* PRIVATE ****************************************************************/

static VOID
CurEnsureLock(VOID)
{
    if (!gCursorLockInit)
    {
        KsInitializeSpinlock(&gCursorLock);
        gCursorLockInit = TRUE;
    }
}

static VOID
CurPresentPdevClippedRect(
    IN PGDI_PDEV pPdev,
    IN LONG      L,
    IN LONG      T,
    IN LONG      R,
    IN LONG      B
)
{
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return;
    }

    LONG ScrW = (LONG)pPdev->PrimarySurface.Width;
    LONG ScrH = (LONG)pPdev->PrimarySurface.Height;

    if (ScrW <= 0 || ScrH <= 0)
    {
        return;
    }

    if (L < 0)    L = 0;
    if (T < 0)    T = 0;
    if (R > ScrW) R = ScrW;
    if (B > ScrH) B = ScrH;

    if (L < R && T < B)
    {
        EngPresentPdevRect(pPdev, L, T, (ULONG)(R - L), (ULONG)(B - T));
    }
}

static
PCUR_OBJECT
CurLookupHandle(
    IN HCURSOR hCursor
)
{
    if (!hCursor)
    {
        return NULL;
    }

    PCUR_OBJECT Cur = (PCUR_OBJECT)VpLookupHandle(
        (HANDLE)hCursor,
        VEA_TYPE_CURSOR,
        FALSE
    );
    if (!Cur || Cur->Magic != CUR_OBJECT_MAGIC)
    {
        return NULL;
    }

    return Cur;
}

static BOOLEAN
CurCopyFromCaller(
    OUT PVOID Destination,
    IN CONST VOID *Source,
    IN SIZE_T Size,
    IN BOOLEAN IsUser
)
{
    if (!Destination || !Source || Size == 0)
    {
        return FALSE;
    }

    if (IsUser)
    {
        ULONG_PTR Start = (ULONG_PTR)Source;
        ULONG_PTR Highest = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;
        if (Start >= Highest || Size >= Highest - Start)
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

static HCURSOR
CurCreateHandle(
    IN ULONG        Width,
    IN ULONG        Height,
    IN LONG         HotX,
    IN LONG         HotY,
    IN ULONG        Flags,
    IN CONST ULONG *PixelsARGB,
    IN VEA_HANDLE_TYPE HandleType,
    IN BOOLEAN      IsUser
)
{
    BOOLEAN IsSystem = ((Flags & CUR_FLAG_SYSTEM) != 0);

    if (!PixelsARGB || Width == 0 || Height == 0 ||
        Width > MAX_CURSOR_SIZE || Height > MAX_CURSOR_SIZE)
    {
        return NULL;
    }

    SIZE_T PixelBytes = (SIZE_T)Width * Height * sizeof(ULONG);
    SIZE_T AllocSize = FIELD_OFFSET(CUR_OBJECT, Pixels) + PixelBytes;

    PCUR_OBJECT Cur = (PCUR_OBJECT)WND_POOL_ALLOC(AllocSize);
    if (!Cur)
    {
        return NULL;
    }

    RtlZeroMemory(Cur, FIELD_OFFSET(CUR_OBJECT, Pixels));
    if (!CurCopyFromCaller(Cur->Pixels, PixelsARGB, PixelBytes, IsUser))
    {
        WND_POOL_FREE(Cur);
        return NULL;
    }

    ULONG HandleFlags = VEA_HENTRY_PUBLIC;
    if (IsSystem)
    {
        HandleFlags |= VEA_HENTRY_STOCK;
    }

    HCURSOR hCursor = (HCURSOR)VpCreateHandle(Cur, HandleType, HandleFlags);
    if (!hCursor)
    {
        WND_POOL_FREE(Cur);
        return NULL;
    }

    Cur->Magic = CUR_OBJECT_MAGIC;
    Cur->SystemCursor = IsSystem;
    Cur->IsIcon = ((Flags & CUR_FLAG_ICON) != 0);
    Cur->Width = Width;
    Cur->Height = Height;
    Cur->HotX = HotX;
    Cur->HotY = HotY;
    Cur->OwnerProcess = IsSystem ? NULL : (PEPROCESS)PtGetCurrentProcess();

    if (IsSystem && HandleType == VEA_TYPE_CURSOR && gDefaultArrowCursor == NULL)
    {
        gDefaultArrowCursor = hCursor;
    }

    return hCursor;
}

static VOID
CurHidePdevInternal(
    IN PGDI_PDEV pPdev
)
{
    /* Kalau BackBuffer aktif, kursor tidak pernah digambar ke BackBuffer */
    if (!pPdev || pPdev->BackBuffer != NULL)
    {
        gCursor.DrawnOnScreen = FALSE;
        return;
    }

    PVEAGDI_SURFACE Primary = &pPdev->PrimarySurface;
    if (!gCursor.DrawnOnScreen || !Primary->Scan0)
    {
        return;
    }

    LONG ScrW   = (LONG)Primary->Width;
    LONG ScrH   = (LONG)Primary->Height;
    LONG StartX = gCursor.DrawnX - gCursor.HotX;
    LONG StartY = gCursor.DrawnY - gCursor.HotY;

    for (ULONG Row = 0; Row < gCursor.Height; Row++)
    {
        LONG Py = StartY + (LONG)Row;
        if (Py < 0 || Py >= ScrH) continue;

        PULONG DstRow = (PULONG)((PUCHAR)Primary->Scan0 + (Py * Primary->Pitch));

        for (ULONG Col = 0; Col < gCursor.Width; Col++)
        {
            LONG Px = StartX + (LONG)Col;
            if (Px < 0 || Px >= ScrW) continue;

            ULONG Idx = Row * gCursor.Width + Col;
            if ((gCursor.Pixels[Idx] >> 24) != 0)
            {
                DstRow[Px] = gCursor.SaveUnder[Idx];
            }
        }
    }

    gCursor.DrawnOnScreen = FALSE;
}

static VOID
CurShowPdevInternal(
    IN PGDI_PDEV pPdev
)
{
    /* Kalau BackBuffer aktif, kursor di-composite lewat EngPresentPdevRect() */
    if (!pPdev || pPdev->BackBuffer != NULL)
    {
        return;
    }

    PVEAGDI_SURFACE Primary = &pPdev->PrimarySurface;
    if (gCursor.DrawnOnScreen || !gCursor.HasShape || gCursor.ShowCount < 0 || !Primary->Scan0)
    {
        return;
    }

    LONG ScrW   = (LONG)Primary->Width;
    LONG ScrH   = (LONG)Primary->Height;
    LONG StartX = pPdev->CursorX - gCursor.HotX;
    LONG StartY = pPdev->CursorY - gCursor.HotY;

    for (ULONG Row = 0; Row < gCursor.Height; Row++)
    {
        LONG Py = StartY + (LONG)Row;
        if (Py < 0 || Py >= ScrH) continue;

        PULONG DstRow = (PULONG)((PUCHAR)Primary->Scan0 + (Py * Primary->Pitch));

        for (ULONG Col = 0; Col < gCursor.Width; Col++)
        {
            LONG Px = StartX + (LONG)Col;
            if (Px < 0 || Px >= ScrW) continue;

            ULONG Idx      = Row * gCursor.Width + Col;
            ULONG SrcPixel = gCursor.Pixels[Idx];
            UCHAR Alpha    = (UCHAR)(SrcPixel >> 24);

            if (Alpha != 0)
            {
                gCursor.SaveUnder[Idx] = DstRow[Px];

                if (Alpha == 255)
                {
                    DstRow[Px] = SrcPixel;
                }
                else
                {
                    ULONG DstPx = DstRow[Px];
                    ULONG InvA  = 255 - Alpha;
                    ULONG OutR  = (((SrcPixel >> 16) & 0xFF) * Alpha + ((DstPx >> 16) & 0xFF) * InvA + 127) / 255;
                    ULONG OutG  = (((SrcPixel >> 8)  & 0xFF) * Alpha + ((DstPx >> 8)  & 0xFF) * InvA + 127) / 255;
                    ULONG OutB  = ((SrcPixel         & 0xFF) * Alpha + (DstPx         & 0xFF) * InvA + 127) / 255;
                    DstRow[Px]  = 0xFF000000 | (OutR << 16) | (OutG << 8) | OutB;
                }
            }
        }
    }

    gCursor.DrawnX        = pPdev->CursorX;
    gCursor.DrawnY        = pPdev->CursorY;
    gCursor.DrawnOnScreen = TRUE;
}

/* PUBLIC *****************************************************************/

HCURSOR
VEAPI
VeaUserCreateCursor(
    IN ULONG        Width,
    IN ULONG        Height,
    IN LONG         HotX,
    IN LONG         HotY,
    IN ULONG        Flags,
    IN CONST ULONG *PixelsARGB
)
{
    return CurCreateHandle(
        Width,
        Height,
        HotX,
        HotY,
        Flags,
        PixelsARGB,
        VEA_TYPE_CURSOR,
        KeGetPreviousMode() == UserMode
    );
}

HICON
VEAPI
VeaUserCreateIcon(
    IN HINSTANCE hInstance,
    IN INT nWidth,
    IN INT nHeight,
    IN BYTE cPlanes,
    IN BYTE cBitsPixel,
    IN CONST BYTE *lpbANDbits,
    IN CONST BYTE *lpbXORbits
)
{
    UNREFERENCED_PARAMETER(hInstance);

    if (nWidth <= 0 || nHeight <= 0 ||
        nWidth > MAX_CURSOR_SIZE || nHeight > MAX_CURSOR_SIZE ||
        cPlanes != 1 ||
        (cBitsPixel != 1 && cBitsPixel != 24 && cBitsPixel != 32) ||
        !lpbANDbits || !lpbXORbits)
    {
        return NULL;
    }

    ULONG Width = (ULONG)nWidth;
    ULONG Height = (ULONG)nHeight;
    ULONG AndStride = ((Width + 31) / 32) * 4;
    ULONG XorBitsPerPixel = (ULONG)cPlanes * cBitsPixel;
    ULONG XorStride = ((Width * XorBitsPerPixel + 31) / 32) * 4;
    SIZE_T AndBytes = (SIZE_T)AndStride * Height;
    SIZE_T XorBytes = (SIZE_T)XorStride * Height;
    SIZE_T PixelBytes = (SIZE_T)Width * Height * sizeof(ULONG);

    PUCHAR InputPlanes = (PUCHAR)WND_POOL_ALLOC(AndBytes + XorBytes);
    PULONG Pixels = (PULONG)WND_POOL_ALLOC(PixelBytes);
    if (!InputPlanes || !Pixels)
    {
        if (InputPlanes) WND_POOL_FREE(InputPlanes);
        if (Pixels) WND_POOL_FREE(Pixels);
        return NULL;
    }

    BOOLEAN IsUser = (KeGetPreviousMode() == UserMode);
    if (!CurCopyFromCaller(InputPlanes, lpbANDbits, AndBytes, IsUser) ||
        !CurCopyFromCaller(InputPlanes + AndBytes, lpbXORbits, XorBytes, IsUser))
    {
        WND_POOL_FREE(Pixels);
        WND_POOL_FREE(InputPlanes);
        return NULL;
    }

    CONST UCHAR *AndPlane = InputPlanes;
    CONST UCHAR *XorPlane = InputPlanes + AndBytes;
    BOOLEAN HasAlpha = FALSE;
    if (cBitsPixel == 32)
    {
        for (ULONG y = 0; y < Height && !HasAlpha; y++)
        {
            CONST UCHAR *Row = XorPlane + (SIZE_T)y * XorStride;
            for (ULONG x = 0; x < Width; x++)
            {
                if (Row[x * 4 + 3] != 0)
                {
                    HasAlpha = TRUE;
                    break;
                }
            }
        }
    }

    for (ULONG y = 0; y < Height; y++)
    {
        ULONG SourceY = Height - 1 - y;
        CONST UCHAR *AndRow = AndPlane + (SIZE_T)SourceY * AndStride;
        CONST UCHAR *XorRow = XorPlane + (SIZE_T)SourceY * XorStride;

        for (ULONG x = 0; x < Width; x++)
        {
            BOOLEAN AndBit =
                ((AndRow[x >> 3] & (UCHAR)(0x80 >> (x & 7))) != 0);
            ULONG Pixel;

            if (cBitsPixel == 1)
            {
                BOOLEAN XorBit =
                    ((XorRow[x >> 3] & (UCHAR)(0x80 >> (x & 7))) != 0);
                Pixel = (AndBit && !XorBit)
                    ? 0x00000000
                    : ((XorBit) ? 0xFFFFFFFF : 0xFF000000);
            }
            else
            {
                ULONG BytesPerPixel = cBitsPixel / 8;
                CONST UCHAR *SourcePixel = XorRow + (SIZE_T)x * BytesPerPixel;
                UCHAR Alpha = 0xFF;

                if (cBitsPixel == 32 && HasAlpha)
                {
                    Alpha = SourcePixel[3];
                }
                else if (AndBit)
                {
                    Alpha = 0;
                }

                if (AndBit)
                {
                    Alpha = 0;
                }

                Pixel = ((ULONG)Alpha << 24) |
                        ((ULONG)SourcePixel[2] << 16) |
                        ((ULONG)SourcePixel[1] << 8) |
                        (ULONG)SourcePixel[0];
            }

            Pixels[y * Width + x] = Pixel;
        }
    }

    HICON hIcon = (HICON)CurCreateHandle(
        Width,
        Height,
        0,
        0,
        CUR_FLAG_ICON,
        Pixels,
        VEA_TYPE_ICON,
        FALSE
    );
    WND_POOL_FREE(Pixels);
    WND_POOL_FREE(InputPlanes);
    return hIcon;
}

BOOLEAN
VEAPI
VeaUserDestroyIcon(
    IN HICON hIcon
)
{
    if (!hIcon || VEA_HANDLE_IS_STOCK(hIcon))
    {
        return FALSE;
    }

    PCUR_OBJECT Icon = (PCUR_OBJECT)VpLookupHandle(
        (HANDLE)hIcon,
        VEA_TYPE_ICON,
        TRUE
    );
    if (!Icon || Icon->Magic != CUR_OBJECT_MAGIC || !Icon->IsIcon)
    {
        return FALSE;
    }

    if (Icon->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        return FALSE;
    }

    if (!VpDestroyHandle((HANDLE)hIcon, VEA_TYPE_ICON, TRUE))
    {
        return FALSE;
    }

    Icon->Magic = 0;
    WND_POOL_FREE(Icon);
    return TRUE;
}

HCURSOR
VEAPI
VeaUserSetCursor(
    IN HCURSOR hCursor
)
{
    PGDI_PDEV pPdev = gPrimaryPdev;
    KIRQL OldIrql;
    HCURSOR PrevCursor;
    LONG OldLeft = 0, OldTop = 0, NewLeft = 0, NewTop = 0;
    ULONG OldW = 0, OldH = 0, NewW = 0, NewH = 0;
    BOOLEAN NeedPresent = FALSE;

    CurEnsureLock();

    if (hCursor == NULL)
    {
        KsAcquireSpinLock(&gCursorLock, &OldIrql);
        PrevCursor = gCurrentCursorHandle;
        if (gCurrentCursorHandle != NULL)
        {
            gCursor.ShowCount--;
            if (gCursor.ShowCount == -1 && pPdev)
            {
                OldLeft = pPdev->CursorX - gCursor.HotX;
                OldTop  = pPdev->CursorY - gCursor.HotY;
                OldW    = gCursor.Width;
                OldH    = gCursor.Height;
                CurHidePdevInternal(pPdev);
                NeedPresent = TRUE;
            }
            gCurrentCursorHandle = NULL;
        }
        KsReleaseSpinLock(&gCursorLock, OldIrql);

        if (NeedPresent && pPdev && pPdev->BackBuffer != NULL && OldW > 0 && OldH > 0)
        {
            CurPresentPdevClippedRect(pPdev, OldLeft, OldTop,
                                      OldLeft + (LONG)OldW, OldTop + (LONG)OldH);
        }

        return PrevCursor;
    }

    PCUR_OBJECT Cur = CurLookupHandle(hCursor);
    if (!Cur)
    {
        return gCurrentCursorHandle;
    }

    KsAcquireSpinLock(&gCursorLock, &OldIrql);
    PrevCursor = gCurrentCursorHandle;

    if (gCurrentCursorHandle != hCursor)
    {
        OldLeft = gCursor.DrawnX - gCursor.HotX;
        OldTop  = gCursor.DrawnY - gCursor.HotY;
        OldW    = gCursor.Width;
        OldH    = gCursor.Height;

        if (pPdev)
        {
            CurHidePdevInternal(pPdev);
        }

        gCursor.Width    = Cur->Width;
        gCursor.Height   = Cur->Height;
        gCursor.HotX     = Cur->HotX;
        gCursor.HotY     = Cur->HotY;
        RtlCopyMemory(gCursor.Pixels, Cur->Pixels,
                      (SIZE_T)(Cur->Width * Cur->Height * sizeof(ULONG)));
        gCursor.HasShape = TRUE;

        if (PrevCursor == NULL)
        {
            gCursor.ShowCount++;
        }

        if (pPdev)
        {
            gCursor.DrawnX = pPdev->CursorX;
            gCursor.DrawnY = pPdev->CursorY;
            NewLeft        = gCursor.DrawnX - Cur->HotX;
            NewTop         = gCursor.DrawnY - Cur->HotY;
            NewW           = Cur->Width;
            NewH           = Cur->Height;
            CurShowPdevInternal(pPdev);
            NeedPresent    = TRUE;
        }

        gCurrentCursorHandle = hCursor;
    }

    KsReleaseSpinLock(&gCursorLock, OldIrql);

    if (NeedPresent && pPdev && pPdev->BackBuffer != NULL)
    {
        if (OldW > 0 && OldH > 0)
        {
            CurPresentPdevClippedRect(pPdev, OldLeft, OldTop,
                                      OldLeft + (LONG)OldW, OldTop + (LONG)OldH);
        }
        if (NewW > 0 && NewH > 0)
        {
            CurPresentPdevClippedRect(pPdev, NewLeft, NewTop,
                                      NewLeft + (LONG)NewW, NewTop + (LONG)NewH);
        }
    }

    return PrevCursor;
}

HCURSOR
VEAPI
VeaUserGetCursor(VOID)
{
    return gCurrentCursorHandle ? gCurrentCursorHandle : gDefaultArrowCursor;
}

BOOLEAN
VEAPI
VeaUserDestroyCursor(
    IN HCURSOR hCursor
)
{
    if (!hCursor || VEA_HANDLE_IS_STOCK(hCursor))
    {
        return FALSE;
    }

    PCUR_OBJECT Cursor = CurLookupHandle(hCursor);
    if (!Cursor || Cursor->SystemCursor)
    {
        return FALSE;
    }

    if (Cursor->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
    {
        return FALSE;
    }

    if (gCurrentCursorHandle == hCursor)
    {
        VeaUserSetCursor(gDefaultArrowCursor);
    }

    if (!VpDestroyHandle((HANDLE)hCursor, VEA_TYPE_CURSOR, FALSE))
    {
        return FALSE;
    }

    Cursor->Magic = 0;
    WND_POOL_FREE(Cursor);
    return TRUE;
}

VOID
VEAPI
CurCompositeToPdevRect(
    IN PGDI_PDEV pPdev,
    IN LONG      ClipX,
    IN LONG      ClipY,
    IN ULONG     ClipW,
    IN ULONG     ClipH
)
{
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED) || ClipW == 0 || ClipH == 0)
    {
        return;
    }

    PVEAGDI_SURFACE Primary = &pPdev->PrimarySurface;
    KIRQL OldIrql;

    if (!Primary->Scan0)
    {
        return;
    }

    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);

    if (!gCursor.HasShape || gCursor.ShowCount < 0)
    {
        KsReleaseSpinLock(&gCursorLock, OldIrql);
        return;
    }

    LONG CurL = pPdev->CursorX - gCursor.HotX;
    LONG CurT = pPdev->CursorY - gCursor.HotY;
    LONG CurR = CurL + (LONG)gCursor.Width;
    LONG CurB = CurT + (LONG)gCursor.Height;

    LONG InterL = (CurL > ClipX) ? CurL : ClipX;
    LONG InterT = (CurT > ClipY) ? CurT : ClipY;
    LONG InterR = (CurR < ClipX + (LONG)ClipW) ? CurR : (ClipX + (LONG)ClipW);
    LONG InterB = (CurB < ClipY + (LONG)ClipH) ? CurB : (ClipY + (LONG)ClipH);

    LONG ScrW = (LONG)Primary->Width;
    LONG ScrH = (LONG)Primary->Height;

    if (InterL < 0)    InterL = 0;
    if (InterT < 0)    InterT = 0;
    if (InterR > ScrW) InterR = ScrW;
    if (InterB > ScrH) InterB = ScrH;

    if (InterL < InterR && InterT < InterB)
    {
        for (LONG Py = InterT; Py < InterB; Py++)
        {
            ULONG Row     = (ULONG)(Py - CurT);
            PULONG DstRow = (PULONG)((PUCHAR)Primary->Scan0 + (SIZE_T)Py * Primary->Pitch);

            for (LONG Px = InterL; Px < InterR; Px++)
            {
                ULONG Col      = (ULONG)(Px - CurL);
                ULONG SrcPixel = gCursor.Pixels[Row * gCursor.Width + Col];
                UCHAR Alpha    = (UCHAR)(SrcPixel >> 24);

                if (Alpha == 0) continue;

                if (Alpha == 255)
                {
                    DstRow[Px] = SrcPixel;
                }
                else
                {
                    ULONG DstPx = DstRow[Px];
                    ULONG InvA  = 255 - Alpha;
                    ULONG OutR  = (((SrcPixel >> 16) & 0xFF) * Alpha + ((DstPx >> 16) & 0xFF) * InvA + 127) / 255;
                    ULONG OutG  = (((SrcPixel >> 8)  & 0xFF) * Alpha + ((DstPx >> 8)  & 0xFF) * InvA + 127) / 255;
                    ULONG OutB  = ((SrcPixel         & 0xFF) * Alpha + (DstPx         & 0xFF) * InvA + 127) / 255;
                    DstRow[Px]  = 0xFF000000 | (OutR << 16) | (OutG << 8) | OutB;
                }
            }
        }
    }

    KsReleaseSpinLock(&gCursorLock, OldIrql);
}

VOID
VEAPI
CurCompositeToPrimaryRect(
    IN LONG  ClipX,
    IN LONG  ClipY,
    IN ULONG ClipW,
    IN ULONG ClipH
)
{
    CurCompositeToPdevRect(gPrimaryPdev, ClipX, ClipY, ClipW, ClipH);
}

VOID
VEAPI
EngHidePdevPointer(
    IN PGDI_PDEV pPdev
)
{
    if (!pPdev || pPdev->BackBuffer != NULL)
    {
        return;
    }

    KIRQL OldIrql;
    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);
    CurHidePdevInternal(pPdev);
    KsReleaseSpinLock(&gCursorLock, OldIrql);
}

VOID
VEAPI
EngShowPdevPointer(
    IN PGDI_PDEV pPdev
)
{
    if (!pPdev || pPdev->BackBuffer != NULL)
    {
        return;
    }

    KIRQL OldIrql;
    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);
    CurShowPdevInternal(pPdev);
    KsReleaseSpinLock(&gCursorLock, OldIrql);
}

VOID
VEAPI
EngHidePointer(VOID)
{
    EngHidePdevPointer(gPrimaryPdev);
}

VOID
VEAPI
EngShowPointer(VOID)
{
    EngShowPdevPointer(gPrimaryPdev);
}

VOID
VEAPI
EngMovePdevPointer(
    IN PGDI_PDEV pPdev,
    IN LONG      NewX,
    IN LONG      NewY
)
{
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return;
    }

    KIRQL OldIrql;
    LONG OldLeft, OldTop, NewLeft, NewTop;
    ULONG CurW, CurH;
    LONG ScrW = (LONG)pPdev->PrimarySurface.Width;
    LONG ScrH = (LONG)pPdev->PrimarySurface.Height;

    if (NewX < 0) NewX = 0;
    if (NewY < 0) NewY = 0;
    if (ScrW > 0 && NewX >= ScrW) NewX = ScrW - 1;
    if (ScrH > 0 && NewY >= ScrH) NewY = ScrH - 1;

    if (pPdev == gPrimaryPdev)
    {
        gCursorX = NewX;
        gCursorY = NewY;
    }

    if (pPdev->pfn.DrvMovePointer)
    {
        pPdev->pfn.DrvMovePointer(pPdev->dhpdev, NewX, NewY);
    }

    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);

    if (pPdev->BackBuffer == NULL)
    {
        CurHidePdevInternal(pPdev);
        pPdev->CursorX = NewX;
        pPdev->CursorY = NewY;
        CurShowPdevInternal(pPdev);
        KsReleaseSpinLock(&gCursorLock, OldIrql);
        return;
    }

    OldLeft = gCursor.DrawnX - gCursor.HotX;
    OldTop  = gCursor.DrawnY - gCursor.HotY;

    pPdev->CursorX = NewX;
    pPdev->CursorY = NewY;
    gCursor.DrawnX = NewX;
    gCursor.DrawnY = NewY;

    NewLeft = NewX - gCursor.HotX;
    NewTop  = NewY - gCursor.HotY;
    CurW    = gCursor.Width;
    CurH    = gCursor.Height;

    KsReleaseSpinLock(&gCursorLock, OldIrql);

    if (CurW == 0 || CurH == 0)
    {
        return;
    }

    LONG OldRight = OldLeft + (LONG)CurW;
    LONG OldBot   = OldTop  + (LONG)CurH;
    LONG NewRight = NewLeft + (LONG)CurW;
    LONG NewBot   = NewTop  + (LONG)CurH;

    if (OldLeft < NewRight && OldRight > NewLeft &&
        OldTop  < NewBot   && OldBot   > NewTop)
    {
        LONG UnionL = (OldLeft  < NewLeft)  ? OldLeft  : NewLeft;
        LONG UnionT = (OldTop   < NewTop)   ? OldTop   : NewTop;
        LONG UnionR = (OldRight > NewRight) ? OldRight : NewRight;
        LONG UnionB = (OldBot   > NewBot)   ? OldBot   : NewBot;
        CurPresentPdevClippedRect(pPdev, UnionL, UnionT, UnionR, UnionB);
    }
    else
    {
        CurPresentPdevClippedRect(pPdev, OldLeft, OldTop, OldRight, OldBot);
        CurPresentPdevClippedRect(pPdev, NewLeft, NewTop, NewRight, NewBot);
    }
}

VOID
VEAPI
EngMovePointer(
    IN LONG NewX,
    IN LONG NewY
)
{
    EngMovePdevPointer(gPrimaryPdev, NewX, NewY);
}

BOOLEAN
VEAPI
VeaUserSetCursorShape(
    IN ULONG        Width,
    IN ULONG        Height,
    IN LONG         HotX,
    IN LONG         HotY,
    IN CONST ULONG *PixelsARGB
)
{
    PGDI_PDEV pPdev = gPrimaryPdev;
    BOOLEAN IsUser  = (KeGetPreviousMode() == UserMode);
    KIRQL OldIrql;
    LONG OldLeft, OldTop, NewLeft, NewTop;
    ULONG OldW, OldH;

    DPRINT("[VEAPI/CUR] VeaUserSetCursorShape: %lux%lu Hot=(%ld,%ld)\n",
           Width, Height, HotX, HotY);

    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return FALSE;
    }

    if (!PixelsARGB || Width == 0 || Height == 0 ||
        Width > MAX_CURSOR_SIZE || Height > MAX_CURSOR_SIZE)
    {
        return FALSE;
    }

    SIZE_T ByteLen = (SIZE_T)(Width * Height * sizeof(ULONG));

    if (IsUser)
    {
        if ((ULONG_PTR)PixelsARGB >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            ((ULONG_PTR)PixelsARGB + ByteLen) >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return FALSE;
        }

        _VEA_TRY
        {
            RtlCopyMemory(gCursorStagingBuf, (PVOID)PixelsARGB, ByteLen);
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(gCursorStagingBuf, (PVOID)PixelsARGB, ByteLen);
    }

    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);

    OldLeft = gCursor.DrawnX - gCursor.HotX;
    OldTop  = gCursor.DrawnY - gCursor.HotY;
    OldW    = gCursor.Width;
    OldH    = gCursor.Height;

    CurHidePdevInternal(pPdev);
    gCursor.Width    = Width;
    gCursor.Height   = Height;
    gCursor.HotX     = HotX;
    gCursor.HotY     = HotY;
    RtlCopyMemory(gCursor.Pixels, gCursorStagingBuf, ByteLen);
    gCursor.HasShape = TRUE;
    gCursor.DrawnX   = pPdev->CursorX;
    gCursor.DrawnY   = pPdev->CursorY;
    NewLeft          = gCursor.DrawnX - HotX;
    NewTop           = gCursor.DrawnY - HotY;
    CurShowPdevInternal(pPdev);

    KsReleaseSpinLock(&gCursorLock, OldIrql);

    if (pPdev->BackBuffer != NULL)
    {
        if (OldW > 0 && OldH > 0)
        {
            CurPresentPdevClippedRect(pPdev, OldLeft, OldTop, OldLeft + (LONG)OldW, OldTop + (LONG)OldH);
        }
        CurPresentPdevClippedRect(pPdev, NewLeft, NewTop, NewLeft + (LONG)Width, NewTop + (LONG)Height);
    }

    return TRUE;
}

INT
VEAPI
VeaUserShowCursor(
    IN BOOLEAN bShow
)
{
    PGDI_PDEV pPdev = gPrimaryPdev;
    KIRQL OldIrql;
    INT NewCount;
    LONG CurLeft = 0, CurTop = 0;
    ULONG CurW, CurH;
    BOOLEAN NeedPresent = FALSE;

    CurEnsureLock();
    KsAcquireSpinLock(&gCursorLock, &OldIrql);

    if (bShow)
    {
        gCursor.ShowCount++;
        if (gCursor.ShowCount == 0 && pPdev)
        {
            CurShowPdevInternal(pPdev);
            NeedPresent = TRUE;
        }
    }
    else
    {
        gCursor.ShowCount--;
        if (gCursor.ShowCount == -1 && pPdev)
        {
            CurHidePdevInternal(pPdev);
            NeedPresent = TRUE;
        }
    }

    NewCount = gCursor.ShowCount;
    if (pPdev)
    {
        CurLeft = pPdev->CursorX - gCursor.HotX;
        CurTop  = pPdev->CursorY - gCursor.HotY;
    }
    CurW = gCursor.Width;
    CurH = gCursor.Height;
    KsReleaseSpinLock(&gCursorLock, OldIrql);

    if (NeedPresent && pPdev && pPdev->BackBuffer != NULL && CurW > 0 && CurH > 0)
    {
        CurPresentPdevClippedRect(pPdev, CurLeft, CurTop, CurLeft + (LONG)CurW, CurTop + (LONG)CurH);
    }

    return NewCount;
}

BOOLEAN
VEAPI
VeaUserGetCursorPos(
    OUT PPOINT lpPoint
)
{
    PGDI_PDEV pPdev = gPrimaryPdev;
    BOOLEAN IsUser  = (KeGetPreviousMode() == UserMode);
    POINT Pt;

    if (!lpPoint || !pPdev)
    {
        return FALSE;
    }

    Pt.x = pPdev->CursorX;
    Pt.y = pPdev->CursorY;

    if (IsUser)
    {
        if ((ULONG_PTR)lpPoint >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            ((ULONG_PTR)lpPoint + sizeof(POINT)) >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return FALSE;
        }

        _VEA_TRY
        {
            RtlCopyMemory(lpPoint, &Pt, sizeof(POINT));
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        *lpPoint = Pt;
    }

    return TRUE;
}

BOOLEAN
VEAPI
VeaUserSetCursorPos(
    IN LONG X,
    IN LONG Y
)
{
    PGDI_PDEV pPdev = gPrimaryPdev;
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return FALSE;
    }

    LONG ScrW = (LONG)pPdev->PrimarySurface.Width;
    LONG ScrH = (LONG)pPdev->PrimarySurface.Height;

    if (X < 0) X = 0;
    if (Y < 0) Y = 0;
    if (ScrW > 0 && X >= ScrW) X = ScrW - 1;
    if (ScrH > 0 && Y >= ScrH) Y = ScrH - 1;

    gCursorX = X;
    gCursorY = Y;
    EngMovePdevPointer(pPdev, X, Y);
    return TRUE;
}

HWND
VEAPI
VeaUserSetCapture(
    IN HWND hWnd
)
{
    HWND OldCapture = gCaptureWindow;

    if (hWnd != NULL)
    {
        PWND_OBJECT Wnd = WndLookupHandle(hWnd);
        if (!Wnd || Wnd->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
        {
            return NULL;
        }
        WndDereference(Wnd);
    }

    gCaptureWindow = hWnd;
    return OldCapture;
}

HWND
VEAPI
VeaUserGetCapture(VOID)
{
    return gCaptureWindow;
}

BOOLEAN
VEAPI
VeaUserReleaseCapture(VOID)
{
    gCaptureWindow = NULL;
    return TRUE;
}

/* EOF */