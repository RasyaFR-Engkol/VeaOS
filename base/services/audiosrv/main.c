/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <audiosrv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _AUDIO_CLIENT_SLOT {
    BOOLEAN          InUse;
    ULONG            OwnerPid;
    HANDLE           hLocalSection;
    PAUDIO_STREAM_SHM Shm;
} AUDIO_CLIENT_SLOT, *PAUDIO_CLIENT_SLOT;

typedef struct _AUDIO_MIXER_CONTEXT {
    ULONG ChunkBytes;
    PUCHAR MixBuffer;
    PLONG AccumBuffer;
} AUDIO_MIXER_CONTEXT, *PAUDIO_MIXER_CONTEXT;

HANDLE hAudFile = NULL;
AUD_MINIPORT_CAPS gHwCaps   = {0};
AUD_FORMAT_PARAMS gHwFormat = {0};
HANDLE            hChunkEvent = NULL;
AUDIO_CLIENT_SLOT gClientSlots[AUDIO_MAX_STREAMS];
HANDLE            gListenPort = NULL;
static AUDIO_MIXER_CONTEXT gMixerContext;
static UCHAR gAudioMixBuffer[AUDIO_RING_BYTES];
static LONG gAudioAccumBuffer[AUDIO_RING_BYTES / sizeof(SHORT)];
static LONG gAudioClientLock;

static VOID
AudioAcquireClientLock(VOID)
{
    while (__InterlockedCompareExchange(&gAudioClientLock, 1, 0) != 0)
    {
        Sleep(0);
    }
}

static VOID
AudioReleaseClientLock(VOID)
{
    __InterlockedExchange(&gAudioClientLock, 0);
}

/* PRIVATE ****************************************************************/

static BOOLEAN
AudioHwInit(VOID)
{
    DWORD BytesReturned = 0;

    if (!DeviceIoControl(hAudFile, IOCTL_KS_GET_CAPS, NULL, 0, &gHwCaps, sizeof(gHwCaps), &BytesReturned, NULL))
    {
        DPRINT("[AUDSRV] IOCTL_KS_GET_CAPS failed: error=0x%08lX\n", GetLastError());
        return FALSE;
    }

    gHwFormat.SampleRate    = (gHwCaps.MaxSampleRate >= 44100) ? 44100 : gHwCaps.MaxSampleRate;
    gHwFormat.BitsPerSample = (gHwCaps.SupportedBitsMask & AUD_FMT_BIT_16) ? 16 : 8;
    gHwFormat.Channels      = (gHwCaps.MaxChannels >= 2) ? 2 : 1;

    if (!DeviceIoControl(hAudFile, IOCTL_KS_SET_FORMAT, &gHwFormat, sizeof(gHwFormat), NULL, 0, &BytesReturned, NULL))
    {
        DPRINT("[AUDSRV] IOCTL_KS_SET_FORMAT failed: error=0x%08lX\n", GetLastError());
        return FALSE;
    }

    AUD_VOLUME_PARAMS Vol = { 100, 100, FALSE };
    DeviceIoControl(hAudFile, IOCTL_KS_SET_VOLUME, &Vol, sizeof(Vol), NULL, 0, &BytesReturned, NULL);

    hChunkEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (hChunkEvent != NULL)
    {
        DeviceIoControl(hAudFile, IOCTL_KS_REGISTER_EVENT, &hChunkEvent, sizeof(HANDLE), NULL, 0, &BytesReturned, NULL);
    }

    /* Pre-fill 2 chunk silence sebelum DMA start */
    ULONG PrefillBytes = (gHwCaps.ChunkSize > 0) ? (gHwCaps.ChunkSize * 2) : 4096;
    if (PrefillBytes > gHwCaps.BufferSize)
    {
        PrefillBytes = gHwCaps.BufferSize;
    }

    PUCHAR Silence = (PUCHAR)RtlAllocateHeap(RtlGetProcessHeap(), HEAP_ZERO_MEMORY, PrefillBytes);
    if (Silence != NULL)
    {
        KS_STREAM_POSITION Pos;
        RtlZeroMemory(&Pos, sizeof(Pos));
        if (DeviceIoControl(hAudFile, IOCTL_KS_GET_POSITION, NULL, 0, &Pos, sizeof(Pos), &BytesReturned, NULL) &&
            Pos.AvailableBytes >= PrefillBytes)
        {
            DeviceIoControl(hAudFile, IOCTL_KS_WRITE_PCM, Silence, PrefillBytes, NULL, 0, &BytesReturned, NULL);
        }
        RtlFreeHeap(RtlGetProcessHeap(), 0, Silence);
    }

    AUD_STREAM_STATE State = AUD_STATE_RUNNING;
    if (!DeviceIoControl(hAudFile, IOCTL_KS_SET_STATE, &State, sizeof(State), NULL, 0, &BytesReturned, NULL))
    {
        return FALSE;
    }

    return TRUE;
}

static ULONG
AudioRegisterClientStream(
    IN ULONG  ClientPid,
    IN HANDLE ClientSectionHandle,
    OUT PULONG OutStreamId
)
{
    HANDLE hClientProc = NULL;
    HANDLE hLocalSec   = NULL;
    PVOID  MappedBase  = NULL;
    SIZE_T ViewSize    = sizeof(AUDIO_STREAM_SHM);
    OBJECT_ATTRIBUTES ObjAttr;
    CLIENT_ID Cid;
    VEASTATUS Status;

    INT SlotIdx = -1;
    AudioAcquireClientLock();
    for (INT i = 0; i < AUDIO_MAX_STREAMS; i++)
    {
        if (!gClientSlots[i].InUse)
        {
            SlotIdx = i;
            break;
        }
    }
    AudioReleaseClientLock();
    if (SlotIdx < 0)
    {
        DPRINT("[AUDSRV] No free client stream slots\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    InitializeObjectAttributes(&ObjAttr, NULL, 0, NULL, NULL);
    Cid.UniqueProcess = (HANDLE)(ULONG_PTR)ClientPid;
    Cid.UniqueThread  = NULL;

    Status = VeaOpenProcess(&hClientProc, PROCESS_DUP_HANDLE, &ObjAttr, &Cid);
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[AUDSRV] VeaOpenProcess failed: status=0x%08lX\n", Status);
        return Status;
    }
    Status = VeaDuplicateObject(
        hClientProc,
        ClientSectionHandle,
        NtCurrentProcess(),
        &hLocalSec,
        SECTION_MAP_READ | SECTION_MAP_WRITE,
        0,
        0
    );
    VzClose(hClientProc);

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[AUDSRV] VeaDuplicateObject failed: status=0x%08lX\n", Status);
        return Status;
    }
    Status = VzMapViewOfSection(
        hLocalSec,
        NtCurrentProcess(),
        &MappedBase,
        0,
        0,
        NULL,
        &ViewSize,
        ViewUnmap,
        0,
        PAGE_READWRITE
    );
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[AUDSRV] Mapping client section failed: status=0x%08lX\n", Status);
        VzClose(hLocalSec);
        return Status;
    }
    AudioAcquireClientLock();
    gClientSlots[SlotIdx].OwnerPid      = ClientPid;
    gClientSlots[SlotIdx].hLocalSection = hLocalSec;
    gClientSlots[SlotIdx].Shm           = (PAUDIO_STREAM_SHM)MappedBase;
    gClientSlots[SlotIdx].InUse         = TRUE;
    AudioReleaseClientLock();

    *OutStreamId = (ULONG)SlotIdx;
    return STATUS_SUCCESS;
}

static VOID
AudioCloseClientStream(
    IN ULONG StreamId
)
{
    HANDLE LocalSection;
    PAUDIO_STREAM_SHM LocalShm;

    AudioAcquireClientLock();
    if (StreamId >= AUDIO_MAX_STREAMS || !gClientSlots[StreamId].InUse)
    {
        AudioReleaseClientLock();
        return;
    }

    LocalShm = gClientSlots[StreamId].Shm;
    LocalSection = gClientSlots[StreamId].hLocalSection;
    RtlZeroMemory(&gClientSlots[StreamId], sizeof(AUDIO_CLIENT_SLOT));
    AudioReleaseClientLock();

    if (LocalShm != NULL)
    {
        VzUnmapViewOfSection(NtCurrentProcess(), LocalShm);
    }
    if (LocalSection != NULL)
    {
        VzClose(LocalSection);
    }
}

static VOID
AudioMixClients(
    OUT PSHORT OutSamples,
    IN  ULONG  SampleCount,
    IN  PLONG  Accum
)
{
    RtlZeroMemory(Accum, SampleCount * sizeof(LONG));

    AudioAcquireClientLock();
    for (INT i = 0; i < AUDIO_MAX_STREAMS; i++)
    {
        if (!gClientSlots[i].InUse || !gClientSlots[i].Shm)
        {
            continue;
        }

        PAUDIO_STREAM_SHM Shm = gClientSlots[i].Shm;
        ULONG State = Shm->State;
        ULONG WOff = Shm->WriteOffset % AUDIO_RING_BYTES;
        ULONG ROff = Shm->ReadOffset  % AUDIO_RING_BYTES;
        ULONG AvailBytes = (WOff >= ROff)
                           ? (WOff - ROff)
                           : (AUDIO_RING_BYTES - ROff + WOff);
        if (State != AUD_STATE_RUNNING || Shm->Muted)
        {
            continue;
        }

        ULONG AvailSamples = AvailBytes / sizeof(SHORT);
        ULONG ToMix = (AvailSamples < SampleCount) ? AvailSamples : SampleCount;

        for (ULONG s = 0; s < ToMix; s++)
        {
            ULONG BytePos = (ROff + s * sizeof(SHORT)) % AUDIO_RING_BYTES;
            SHORT Sample  = *(PSHORT)(&Shm->Buffer[BytePos]);

            UCHAR Vol = ((s & 1) == 0) ? Shm->VolumeLeft : Shm->VolumeRight;
            if (Vol > 100) Vol = 100;

            Accum[s] += ((LONG)Sample * (LONG)Vol) / 100;
        }

        Shm->ReadOffset = (ROff + ToMix * sizeof(SHORT)) % AUDIO_RING_BYTES;
    }
    AudioReleaseClientLock();

    /* Clamping int32 -> int16 supaya tidak pecah/wrap-around */
    for (ULONG s = 0; s < SampleCount; s++)
    {
        LONG Val = Accum[s];
        if (Val > 32767)       Val = 32767;
        else if (Val < -32768) Val = -32768;
        OutSamples[s] = (SHORT)Val;
    }
}

static VOID
AudioRunKpcServerLoop(VOID)
{
    ANSI_STRING PortName;
    OBJECT_ATTRIBUTES ObjAttr;
    VEASTATUS Status;

    RtlInitAnsiString(&PortName, AUDIO_PORT_NAME);
    InitializeObjectAttributes(&ObjAttr, &PortName, OBJ_CASE_INSENSITIVE, NULL, NULL);

    Status = VeaCreatePort(
        &gListenPort,
        &ObjAttr,
        64,
        sizeof(AUDIO_KPC_MESSAGE),
        KPC_MODE_MESSAGE
    );
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[AUDSRV] VeaCreatePort('%s') failed: status=0x%08lX\n",
               AUDIO_PORT_NAME, Status);
        return;
    }
    AUDIO_KPC_MESSAGE RecvMsg;
    AUDIO_KPC_MESSAGE ReplyMsg;
    PKPC_MESSAGE_HEADER PendingReply = NULL;

    while (TRUE)
    {
        RtlZeroMemory(&RecvMsg, sizeof(RecvMsg));

        Status = VeaReplyWaitReceivePort(
            gListenPort,
            NULL,
            PendingReply,
            &RecvMsg.Header
        );
        PendingReply = NULL;

        if (!VEA_SUCCESS(Status))
        {
            DPRINT("[AUDSRV] VeaReplyWaitReceivePort failed: status=0x%08lX\n", Status);
            continue;
        }

        if (RecvMsg.Header.MessageType == KPC_CONNECTION_REQUEST)
        {
            HANDLE hServerComm = NULL;
            Status = VeaAcceptConnectPort(
                &hServerComm, NULL, &RecvMsg.Header, TRUE, NULL, NULL);
            if (!VEA_SUCCESS(Status))
            {
                DPRINT("[AUDSRV] VeaAcceptConnectPort failed: status=0x%08lX\n", Status);
            }
            continue;
        }

        /* Proses request dari client */
        RtlZeroMemory(&ReplyMsg, sizeof(ReplyMsg));
        ReplyMsg.Header.TotalLength = sizeof(AUDIO_KPC_MESSAGE);
        ReplyMsg.Header.MessageId   = RecvMsg.Header.MessageId;
        ReplyMsg.Payload.Command    = RecvMsg.Payload.Command;

        switch (RecvMsg.Payload.Command)
        {
            case AUDIO_CMD_OPEN_STREAM:
            {
                ULONG NewId = 0;
                ReplyMsg.Payload.ResultStatus = AudioRegisterClientStream(
                    (ULONG)(ULONG_PTR)RecvMsg.Header.ClientId.UniqueProcess,
                    RecvMsg.Payload.SectionHandle,
                    &NewId
                );
                ReplyMsg.Payload.StreamId = NewId;
                if (!VEA_SUCCESS(ReplyMsg.Payload.ResultStatus))
                {
                    DPRINT("[AUDSRV] OPEN_STREAM failed: status=0x%08lX\n",
                           ReplyMsg.Payload.ResultStatus);
                }
                break;
            }

            case AUDIO_CMD_CLOSE_STREAM:
            {
                AudioCloseClientStream(RecvMsg.Payload.StreamId);
                ReplyMsg.Payload.ResultStatus = STATUS_SUCCESS;
                break;
            }

            case AUDIO_CMD_SET_VOLUME:
            {
                ULONG Id = RecvMsg.Payload.StreamId;
                AudioAcquireClientLock();
                if (Id < AUDIO_MAX_STREAMS && gClientSlots[Id].InUse && gClientSlots[Id].Shm)
                {
                    gClientSlots[Id].Shm->VolumeLeft  = RecvMsg.Payload.VolumeLeft;
                    gClientSlots[Id].Shm->VolumeRight = RecvMsg.Payload.VolumeRight;
                    gClientSlots[Id].Shm->Muted       = RecvMsg.Payload.Muted;
                    ReplyMsg.Payload.ResultStatus     = STATUS_SUCCESS;
                }
                else
                {
                    ReplyMsg.Payload.ResultStatus = STATUS_INVALID_PARAMETER;
                    DPRINT("[AUDSRV] SET_VOLUME invalid stream=%lu\n", Id);
                }
                AudioReleaseClientLock();
                break;
            }

            default:
                ReplyMsg.Payload.ResultStatus = STATUS_INVALID_DEVICE_REQUEST;
                break;
        }

        PendingReply = &ReplyMsg.Header;
    }
}

static ULONG
VEAPI
AudioMixerThread(
    IN PVOID Parameter
)
{
    PAUDIO_MIXER_CONTEXT Mixer = (PAUDIO_MIXER_CONTEXT)Parameter;
    const ULONG MaxChunkBytes = Mixer->ChunkBytes;
    PUCHAR MixBuf = Mixer->MixBuffer;
    PLONG Accum = Mixer->AccumBuffer;
    if (MaxChunkBytes == 0 || MixBuf == NULL || Accum == NULL)
    {
        DPRINT("[AUDSRV] Mixer context invalid: chunk=%lu mix=%p accum=%p\n",
               MaxChunkBytes, MixBuf, Accum);
        return 1;
    }

    while (TRUE)
    {
        KS_STREAM_POSITION Pos;
        DWORD BytesReturned = 0;
        RtlZeroMemory(&Pos, sizeof(Pos));

        if (DeviceIoControl(hAudFile, IOCTL_KS_GET_POSITION, NULL, 0, &Pos, sizeof(Pos), &BytesReturned, NULL) &&
            Pos.AvailableBytes >= MaxChunkBytes)
        {
            AudioMixClients((PSHORT)MixBuf, MaxChunkBytes / sizeof(SHORT), Accum);
            if (!DeviceIoControl(
                hAudFile, IOCTL_KS_WRITE_PCM, MixBuf, MaxChunkBytes,
                NULL, 0, &BytesReturned, NULL))
            {
                DPRINT("[AUDSRV] IOCTL_KS_WRITE_PCM failed: error=0x%08lX\n", GetLastError());
            }
            continue;
        }

        if (hChunkEvent != NULL)
        {
            WaitForSingleObject(hChunkEvent, 10);
        }
        else
        {
            Sleep(10);
        }
    }

    return 0;
}

/* PUBLIC *****************************************************************/

INT
WINAPI
WinMain(
    HINSTANCE hInstance,
    HINSTANCE hPrevInstance,
    PSTR      lpCmdLine,
    BOOLEAN   nCmdShow
)
{
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    hAudFile = CreateFileA(
        "dev:KStream0",
        VEA_GENERIC_READ | VEA_GENERIC_WRITE,
        0,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hAudFile == INVALID_HANDLE_VALUE)
    {
        DPRINT("[AUDSRV] Opening dev:KStream0 failed: error=0x%08lX\n", GetLastError());
        return ERROR_FILE_INVALID;
    }
    if (!AudioHwInit())
    {
        DPRINT("[AUDSRV] AudioHwInit failed\n");
        CloseHandle(hAudFile);
        return 1;
    }

    gMixerContext.ChunkBytes = (gHwCaps.ChunkSize > 0) ? gHwCaps.ChunkSize : 2048;
    if (gHwCaps.BufferSize != 0 && gMixerContext.ChunkBytes > gHwCaps.BufferSize)
    {
        gMixerContext.ChunkBytes = gHwCaps.BufferSize;
    }
    gMixerContext.ChunkBytes &= ~1UL;
    if (gMixerContext.ChunkBytes > AUDIO_RING_BYTES)
    {
        gMixerContext.ChunkBytes = AUDIO_RING_BYTES;
    }
    if (gMixerContext.ChunkBytes < sizeof(SHORT))
    {
        DPRINT("[AUDSRV] Invalid mixer chunk size: %lu\n",
               gMixerContext.ChunkBytes);
        CloseHandle(hAudFile);
        return 1;
    }

    RtlZeroMemory(gClientSlots, sizeof(gClientSlots));
    gAudioClientLock = 0;
    gMixerContext.MixBuffer = gAudioMixBuffer;
    gMixerContext.AccumBuffer = gAudioAccumBuffer;

    HANDLE hMixThread = CreateThread(
        NULL, 0, AudioMixerThread, &gMixerContext, 0, NULL);
    if (hMixThread != NULL)
    {
        CloseHandle(hMixThread);
    }
    else
    {
        DPRINT("[AUDSRV] Mixer thread creation failed: error=0x%08lX\n", GetLastError());
        CloseHandle(hAudFile);
        return 1;
    }

    AudioRunKpcServerLoop();

    return 0;
}