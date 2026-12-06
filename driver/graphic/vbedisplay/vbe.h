#pragma once

#include <veaddk.h>
#include <psdk/video.h>

typedef struct _VBE_DEVICE_EXTENSION {
    PDEVICE_OBJECT Self;
    PDEVICE_OBJECT PhysicalDeviceObject;    /* TargetDevice (PDO dari bus) */
    PDEVICE_OBJECT LowerDeviceObject;       /* Target forward OIP ke bawah */
    ANSI_STRING    SymbolicLinkName;
    BOOLEAN        InterfaceEnabled;
    BOOLEAN        IsInitialized;

    /* Parameter mode & LFB dari BvGetVideoInfo */
    PVOID          FrameBufferBase;
    SIZE_T         FrameBufferSize;
    ULONG          Width;
    ULONG          Height;
    ULONG          Pitch;
    ULONG          BitsPerPixel;
} VBE_DEVICE_EXTENSION, *PVBE_DEVICE_EXTENSION;

typedef struct _VBE_DRIVER_PDEV {
    PVOID          DevExt;
    PFILE_OBJECT   DisplayFileObject;
    PDEVICE_OBJECT DisplayDeviceObject;
    HDEV           hdevEng;
    PVOID          FrameBufferBase;
    ULONG          FrameBufferLength;
    ULONG          VisScreenWidth;
    ULONG          VisScreenHeight;
    ULONG          ScreenStride;
    ULONG          BitsPerPlane;
    ULONG          RedMask;
    ULONG          GreenMask;
    ULONG          BlueMask;
} VBE_DRIVER_PDEV, *PVBE_DRIVER_PDEV;

VEASTATUS
VEAPI
VbeObIntHandler(
    IN PVOID Object,
    IN POIP Oip
);

VEASTATUS
VEAPI
VbeCreateDevice(
    IN PDRIVER_OBJECT DriverObject
);

/* vbepdev.c */
DHPDEV
VEAPI
VbeDrvEnablePDEV(
    IN  PVOID                   DriverContext,
    OUT PVIDEO_MODE_INFORMATION ModeInfo OPTIONAL,
    IN  HDEV                    hdev
);

VOID
VEAPI
VbeDrvCompletePDEV(
    IN DHPDEV dhpdev,
    IN HDEV   hdev
);

VOID
VEAPI
VbeDrvDisablePDEV(
    IN DHPDEV dhpdev
);

BOOLEAN
VEAPI
VbeDrvEnableSurface(
    IN  DHPDEV          dhpdev,
    OUT PVEAGDI_SURFACE OutSurface
);

VOID
VEAPI
VbeDrvDisableSurface(
    IN DHPDEV dhpdev
);

VOID
VEAPI
VbeFillDdiFunctions(
    IN  PVBE_DEVICE_EXTENSION    DevExt,
    OUT PVEAGDI_DRIVER_FUNCTIONS OutFuncs
);

/* EOF */