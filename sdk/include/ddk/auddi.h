#pragma once

#include <veaddk.h>
#include <veadrvtype.h>

/* =========================================================================
 * Internal Miniport IOCTLs (audcls.ko -> soundhda.ko / ac97.ko / sb16.ko)
 * Dikirim via OIP_MJ_INTERNAL_DEVICE_CTL
 * ========================================================================= */
#define IOCTL_AUDMP_GET_CAPS        OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x800, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_START           OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x801, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_STOP            OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x802, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_REGISTER_EVENT  OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x804, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_GET_POSITION    OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x805, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_WRITE_BUFFER    OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x806, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_SET_FORMAT      OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x807, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_AUDMP_SET_VOLUME      OIP_IOCTL_CODE(FILE_DEVICE_SOUND, 0x808, OIP_METHOD_BUFFERED, FILE_ANY_ACCESS)

/* Bitmask bit-depth yang didukung hardware */
#define AUD_FMT_BIT_8               (1 << 0)
#define AUD_FMT_BIT_16              (1 << 1)
#define AUD_FMT_BIT_20              (1 << 2)
#define AUD_FMT_BIT_24              (1 << 3)
#define AUD_FMT_BIT_32              (1 << 4)

typedef enum _AUD_STREAM_STATE {
    AUD_STATE_STOPPED = 0,
    AUD_STATE_PAUSED  = 1,
    AUD_STATE_RUNNING = 2
} AUD_STREAM_STATE, *PAUD_STREAM_STATE;

typedef struct _AUD_MINIPORT_CAPS {
    ULONG   BufferSize;         /* HDA: 16384, SB16: 4096, AC97: 32768, dst. */
    ULONG   ChunkSize;          /* Ukuran 1 periode interrupt (HDA: 2048, SB16: 1024) */
    ULONG   MinSampleRate;      /* Misal: 8000 (HDA) atau 5000 (SB16) */
    ULONG   MaxSampleRate;      /* Misal: 192000 (HDA) atau 44100 (SB16) */
    USHORT  MaxChannels;        /* 1 (Mono) atau 2 (Stereo) */
    USHORT  SupportedBitsMask;  /* Kombinasi AUD_FMT_BIT_* */
    CHAR    HardwareName[32];   /* "Intel HDA", "Sound Blaster 16", "Intel AC97" */
} AUD_MINIPORT_CAPS, *PAUD_MINIPORT_CAPS;

typedef struct _AUD_FORMAT_PARAMS {
    ULONG   SampleRate;
    USHORT  BitsPerSample;
    USHORT  Channels;
} AUD_FORMAT_PARAMS, *PAUD_FORMAT_PARAMS;

typedef struct _AUD_VOLUME_PARAMS {
    UCHAR   Left;               /* 0 .. 100 (%) */
    UCHAR   Right;              /* 0 .. 100 (%) */
    BOOLEAN Mute;
} AUD_VOLUME_PARAMS, *PAUD_VOLUME_PARAMS;

typedef struct _AUD_MINIPORT_POSITION {
    ULONG   PlayOffset;         /* Posisi kursor DMA saat ini (0 .. BufferSize - 1) */
    ULONG   BufferSize;
    ULONG   ChunkSize;
    ULONG   CompletedChunks;    /* Counter period interrupt */
    BOOLEAN IsRunning;
} AUD_MINIPORT_POSITION, *PAUD_MINIPORT_POSITION;

typedef struct _AUD_WRITE_PACKET {
    ULONG   Offset;
    ULONG   Length;
    UCHAR   Data[1];
} AUD_WRITE_PACKET, *PAUD_WRITE_PACKET;

/* EOF */