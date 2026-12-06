/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : vbepdev.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VBE DDI PDEV & Surface Management
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "vbe.h"

#ifndef VBE_POOL_ALLOC
#define VBE_POOL_ALLOC(Size) UlAllocatePoolWithTag(NonPagedPool, (Size), 'VBEE')
#endif

#ifndef VBE_POOL_FREE
#define VBE_POOL_FREE(Ptr)   UlFreePool(Ptr)
#endif

DHPDEV
VEAPI
VbeDrvEnablePDEV(
    IN  PVOID                   DriverContext,
    OUT PVIDEO_MODE_INFORMATION ModeInfo OPTIONAL,
    IN  HDEV                    hdev
)
{
    PVBE_DEVICE_EXTENSION DevExt = (PVBE_DEVICE_EXTENSION)DriverContext;
    if (!DevExt || !DevExt->IsInitialized)
    {
        DPRINT("[VBE/PDEV] DevExt invalid atau belum terinisialisasi\n");
        return NULL;
    }

    PVBE_DRIVER_PDEV VbeDev = (PVBE_DRIVER_PDEV)VBE_POOL_ALLOC(sizeof(VBE_DRIVER_PDEV));
    if (!VbeDev)
    {
        return NULL;
    }

    RtlZeroMemory(VbeDev, sizeof(VBE_DRIVER_PDEV));
    VbeDev->DevExt            = DevExt;
    VbeDev->hdevEng           = hdev;
    VbeDev->FrameBufferBase   = DevExt->FrameBufferBase;
    VbeDev->FrameBufferLength = (ULONG)DevExt->FrameBufferSize;
    VbeDev->VisScreenWidth    = DevExt->Width;
    VbeDev->VisScreenHeight   = DevExt->Height;
    VbeDev->ScreenStride      = DevExt->Pitch;
    VbeDev->BitsPerPlane      = DevExt->BitsPerPixel;
    VbeDev->RedMask           = 0x00FF0000;
    VbeDev->GreenMask         = 0x0000FF00;
    VbeDev->BlueMask          = 0x000000FF;

    if (ModeInfo)
    {
        RtlZeroMemory(ModeInfo, sizeof(VIDEO_MODE_INFORMATION));
        ModeInfo->Length          = sizeof(VIDEO_MODE_INFORMATION);
        ModeInfo->VisScreenWidth  = VbeDev->VisScreenWidth;
        ModeInfo->VisScreenHeight = VbeDev->VisScreenHeight;
        ModeInfo->ScreenStride    = VbeDev->ScreenStride;
        ModeInfo->NumberOfPlanes  = 1;
        ModeInfo->BitsPerPlane    = VbeDev->BitsPerPlane;
        ModeInfo->Frequency       = 60;
        ModeInfo->NumberRedBits   = 8;
        ModeInfo->NumberGreenBits = 8;
        ModeInfo->NumberBlueBits  = 8;
        ModeInfo->RedMask         = VbeDev->RedMask;
        ModeInfo->GreenMask       = VbeDev->GreenMask;
        ModeInfo->BlueMask        = VbeDev->BlueMask;
    }

    return (DHPDEV)VbeDev;
}

VOID
VEAPI
VbeDrvCompletePDEV(
    IN DHPDEV dhpdev,
    IN HDEV   hdev
)
{
    PVBE_DRIVER_PDEV VbeDev = (PVBE_DRIVER_PDEV)dhpdev;
    if (VbeDev)
    {
        VbeDev->hdevEng = hdev;
    }
}

BOOLEAN
VEAPI
VbeDrvEnableSurface(
    IN  DHPDEV          dhpdev,
    OUT PVEAGDI_SURFACE OutSurface
)
{
    PVBE_DRIVER_PDEV VbeDev = (PVBE_DRIVER_PDEV)dhpdev;
    if (!VbeDev || !OutSurface || !VbeDev->FrameBufferBase)
    {
        return FALSE;
    }

    RtlZeroMemory(OutSurface, sizeof(VEAGDI_SURFACE));
    OutSurface->Width         = VbeDev->VisScreenWidth;
    OutSurface->Height        = VbeDev->VisScreenHeight;
    OutSurface->Pitch         = VbeDev->ScreenStride;
    OutSurface->BitsPerPixel  = VbeDev->BitsPerPlane;
    OutSurface->BytesPerPixel = (VbeDev->BitsPerPlane >= 8) ? (VbeDev->BitsPerPlane / 8) : 4;
    OutSurface->Scan0         = VbeDev->FrameBufferBase;
    OutSurface->BufferSize    = VbeDev->FrameBufferLength;
    OutSurface->IsPrimary     = TRUE;
    OutSurface->RedMask       = VbeDev->RedMask;
    OutSurface->GreenMask     = VbeDev->GreenMask;
    OutSurface->BlueMask      = VbeDev->BlueMask;

    return TRUE;
}

VOID
VEAPI
VbeDrvDisableSurface(
    IN DHPDEV dhpdev
)
{
    PVBE_DRIVER_PDEV VbeDev = (PVBE_DRIVER_PDEV)dhpdev;
    if (VbeDev)
    {
        VbeDev->FrameBufferBase   = NULL;
        VbeDev->FrameBufferLength = 0;
    }
}

VOID
VEAPI
VbeDrvDisablePDEV(
    IN DHPDEV dhpdev
)
{
    if (dhpdev)
    {
        VBE_POOL_FREE(dhpdev);
    }
}

VOID
VEAPI
VbeFillDdiFunctions(
    IN  PVBE_DEVICE_EXTENSION    DevExt,
    OUT PVEAGDI_DRIVER_FUNCTIONS OutFuncs
)
{
    if (!OutFuncs)
    {
        return;
    }

    RtlZeroMemory(OutFuncs, sizeof(VEAGDI_DRIVER_FUNCTIONS));
    OutFuncs->DriverContext     = DevExt;
    OutFuncs->DrvEnablePDEV     = VbeDrvEnablePDEV;
    OutFuncs->DrvCompletePDEV   = VbeDrvCompletePDEV;
    OutFuncs->DrvDisablePDEV    = VbeDrvDisablePDEV;
    OutFuncs->DrvEnableSurface  = VbeDrvEnableSurface;
    OutFuncs->DrvDisableSurface = VbeDrvDisableSurface;
    OutFuncs->DrvBitBlt         = NULL;
    OutFuncs->DrvFillRect       = NULL;
    OutFuncs->DrvPresentRect    = NULL;
    OutFuncs->DrvMovePointer    = NULL;
}

/* EOF */