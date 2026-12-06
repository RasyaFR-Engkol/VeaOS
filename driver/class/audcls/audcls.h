#pragma once

#include <veaddk.h>
#include <ddk/auddi.h>

#define IOCTL_AUDCLS_GET_CAPS       OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x901, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_SET_FORMAT     OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x902, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_SET_STATE      OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x903, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_SET_VOLUME     OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x904, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_GET_VOLUME     OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x905, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_REGISTER_EVENT OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x906, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_GET_POSITION   OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x907, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDCLS_WRITE_PCM      OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x908, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _AUDCLS_POSITION {
    ULONG               PlayOffset;
    ULONG               WriteOffset;
    ULONG               AvailableBytes;
    ULONG               BufferSize;
    ULONG               ChunkSize;
    ULONG               CompletedChunks;
    AUD_STREAM_STATE    State;
} AUDCLS_POSITION, *PAUDCLS_POSITION;

#define AUDCLS_TAG          'SDUA'
#define AUDCLS_MAX_DEVICES  8

typedef struct _AUDCLS_DEVICE_EXTENSION {
    ULONG               DeviceIndex;  
    PDEVICE_OBJECT      SelfDeviceObject;
    PDEVICE_OBJECT      LowerDeviceObject;
    PFILE_OBJECT        LowerFileObject;
    ANSI_STRING         DeviceName;
    ANSI_STRING         SymbolicLinkName;
    ANSI_STRING         MiniportInterfaceName;

    KSPIN_LOCK          StateLock;
    BOOLEAN             DeviceReady;
    BOOLEAN             ClientActive;

    AUD_MINIPORT_CAPS   Caps;  
    AUD_STREAM_STATE    State;
    AUD_FORMAT_PARAMS   Format;
    AUD_VOLUME_PARAMS   Volume;

    ULONG               WriteOffset;
} AUDCLS_DEVICE_EXTENSION, *PAUDCLS_DEVICE_EXTENSION;

VEASTATUS
VEAPI
Aud_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
);

#define OB_UNHANDLED \
    Status = STATUS_NOT_IMPLEMENTED; \
    break \

VEASTATUS
VEAPI
Aud_SendMiniportIoctl(
    IN PAUDCLS_DEVICE_EXTENSION DevExt,
    IN ULONG IoControlCode,
    IN PVOID InputBuffer OPTIONAL,
    IN ULONG InputLength,
    OUT PVOID OutputBuffer OPTIONAL,
    IN ULONG OutputLength,
    OUT PULONG BytesReturned OPTIONAL
);

VEASTATUS
VEAPI
Aud_WritePcmRingBuffer(
    IN PAUDCLS_DEVICE_EXTENSION DevExt,
    IN PUCHAR PcmData,
    IN ULONG Length,
    OUT PULONG BytesWritten
);
/* EOF */