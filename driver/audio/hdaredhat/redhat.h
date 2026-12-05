#pragma once

#include <veaddk.h>
#include <ddk/auddi.h>
#include <ddk/hda.h>
#include "veaguid.h"

#define RHT_TAG             'THDR'
#define HDA_MAX_WIDGETS     128
#define HDA_MAX_CONN        16
#define HDA_MAX_PATH        8

typedef struct _RHT_DEVICE_EXTENSION {
    PDEVICE_OBJECT      PhysicalDeviceObject;   /* Child PDO dari soundhda.ko */
    PDEVICE_OBJECT      LowerDeviceObject;
    BOOLEAN             IsStarted;
    ANSI_STRING         SymbolicLinkName;

    /* Info Codec dari IOCTL_HDA_GET_CODEC_INFO */
    UCHAR               CodecAddress;
    UCHAR               AfgNid;
    UCHAR               StreamTag;
    USHORT              VendorId;
    USHORT              DeviceId;

    /* Topologi Widget & Jalur Output */
    UCHAR               WidgetStart;
    UCHAR               WidgetCount;
    HDA_WIDGET          Widgets[HDA_MAX_WIDGETS];
    UCHAR               OutPath[HDA_MAX_PATH];
    UCHAR               OutPathSel[HDA_MAX_PATH];
    ULONG               OutPathLen;
    UCHAR               AudioOutputNID;
    UCHAR               PinWidgetNID;

    /* State Volume */
    UCHAR               VolumeLeft;
    UCHAR               VolumeRight;
    BOOLEAN             IsMuted;
} RHT_DEVICE_EXTENSION, *PRHT_DEVICE_EXTENSION; 

VEASTATUS
VEAPI
rht_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
);

VEASTATUS
VEAPI
rht_SetOutputVolume(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Left,
    IN UCHAR Right,
    IN BOOLEAN Mute
);

VEASTATUS
VEAPI
rht_SetupOutputPath(IN PRHT_DEVICE_EXTENSION DevExt);

VEASTATUS
VEAPI
rht_FindOutputPath(IN PRHT_DEVICE_EXTENSION DevExt);

VEASTATUS
VEAPI
rht_EnumerateWidgets(IN PRHT_DEVICE_EXTENSION DevExt);

ULONG
VEAPI
rht_SendVerb(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Cad,
    IN UCHAR Nid,
    IN ULONG Verb12,
    IN ULONG Parameter
);

ULONG
VEAPI
rht_SendCommand(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN ULONG Command
);

VEASTATUS
VEAPI
rht_SendBusIoctl(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN ULONG IoControlCode,
    IN PVOID InputBuffer OPTIONAL,
    IN ULONG InputLength,
    OUT PVOID OutputBuffer OPTIONAL,
    IN ULONG OutputLength,
    OUT PULONG Information OPTIONAL
);

/* eof */