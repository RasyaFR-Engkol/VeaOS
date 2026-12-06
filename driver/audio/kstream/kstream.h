#pragma once

#include <veaddk.h>
#include <ddk/auddi.h>

#define KSTREAM_TAG         'MRSK'
#define KSTREAM_MAX_DEVICES 8

typedef struct _KSTREAM_DEVICE_EXTENSION {
    ULONG           DeviceIndex;
    PDEVICE_OBJECT  SelfDeviceObject;
    PDEVICE_OBJECT  LowerDeviceObject;   /* -> /Device/AudCls0..7 */
    PFILE_OBJECT    LowerFileObject;
    ANSI_STRING     DeviceName;
    ANSI_STRING     DosSymLinkName;
    ANSI_STRING     CategorySymLinkName;
} KSTREAM_DEVICE_EXTENSION, *PKSTREAM_DEVICE_EXTENSION;

VEASTATUS
VEAPI
KSTREAM_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
);

VEASTATUS
VEAPI
KSTREAM_BindAudClsSlot(
    IN PDRIVER_OBJECT DriverObject,
    IN ULONG Slot
);

/* EOF */