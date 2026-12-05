#pragma once

#include <procbind.h>
#include <winuser.h>
#include <kernelapi.h>
#include <kpctypes.h>
#include <psdk/auddiuser.h>
#include <psdk/audfile.h>
#include <psdk/ks.h>
#include <vz_wrappers.h>

#define AUDIO_RING_BYTES        65536   /* 64 KB (~341 ms di 48kHz 16-bit Stereo) */
#define AUDIO_MIX_RATE          48000
#define AUDIO_MIX_CHANNELS      2
#define AUDIO_MIX_BITS          16

typedef struct _AUDIO_STREAM_SHM {
    volatile ULONG WriteOffset;     /* Di-update oleh aplikasi (producer) */
    volatile ULONG ReadOffset;      /* Di-update oleh audiosrv (consumer) */
    volatile ULONG State;           /* AUD_STATE_STOPPED / PAUSED / RUNNING */
    ULONG          SampleRate;      /* Format input klien (misal 44100 / 48000) */
    USHORT         Channels;        /* 1 atau 2 */
    USHORT         BitsPerSample;   /* 8 atau 16 */
    UCHAR          VolumeLeft;      /* 0..100 */
    UCHAR          VolumeRight;     /* 0..100 */
    BOOLEAN        Muted;
    UCHAR          Reserved;
    UCHAR          Buffer[AUDIO_RING_BYTES];
} AUDIO_STREAM_SHM, *PAUDIO_STREAM_SHM;

#define AUDIO_PORT_NAME             "/AudioSrvPort"
#define AUDIO_MAX_STREAMS           16
#define AUDIO_RING_BYTES            65536   /* 64 KB ring buffer per stream */

typedef enum _AUDIO_KPC_CMD {
    AUDIO_CMD_OPEN_STREAM  = 1,
    AUDIO_CMD_CLOSE_STREAM = 2,
    AUDIO_CMD_SET_VOLUME   = 3
} AUDIO_KPC_CMD;

/* Payload Request & Reply lewat KPC */
typedef struct _AUDIO_KPC_PAYLOAD {
    ULONG     Command;              /* AUDIO_KPC_CMD */
    ULONG     StreamId;             /* Input untuk CLOSE/VOLUME, Output untuk OPEN */
    HANDLE    SectionHandle;        /* Handle section dari client saat OPEN */
    UCHAR     VolumeLeft;
    UCHAR     VolumeRight;
    BOOLEAN   Muted;
    UCHAR     Reserved;
    VEASTATUS ResultStatus;
} AUDIO_KPC_PAYLOAD, *PAUDIO_KPC_PAYLOAD;

typedef struct _AUDIO_KPC_MESSAGE {
    KPC_MESSAGE_HEADER Header;
    AUDIO_KPC_PAYLOAD  Payload;
} AUDIO_KPC_MESSAGE, *PAUDIO_KPC_MESSAGE;

/* EOF */