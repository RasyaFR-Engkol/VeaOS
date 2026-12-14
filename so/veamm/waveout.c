/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : waveout.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Wave out
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "vz_wrappers.h"
#include <veamm_priv.h>
#include <psdk/auddiuser.h>
#include <kpctypes.h>
#include <psdk/audio.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file waveout.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define WAVE_HANDLE_MAGIC   0x5741564F /* 'WAVO' */

typedef struct _WAVEOUT_INSTANCE {
    ULONG              Magic;
    LONG               Lock;
    UINT               DeviceId;
    ULONG              StreamId;
    HANDLE             SectionHandle;
    PAUDIO_STREAM_SHM  Shm;
    WAVEFORMATEX       Format;

    /* Callback aplikasi */
    DWORD_PTR          Callback;
    DWORD_PTR          CallbackInstance;
    DWORD              CallbackFlags;

    /* Antrean WAVEHDR dari aplikasi */
    LPWAVEHDR          QueueHead;
    LPWAVEHDR          QueueTail;
    DWORD              CurrentHdrOffset;
    ULONG              TotalBytesQueued;

    /* Feeder thread */
    HANDLE             WorkerThread;
    volatile BOOLEAN   Closing;
    volatile BOOLEAN   Resetting;
} WAVEOUT_INSTANCE, *PWAVEOUT_INSTANCE;

static HANDLE gAudioPortHandle = NULL;
static LONG   gPortLock = 0;

/* PRIVATE ****************************************************************/

static VOID
WopAcquireSpin(
    IN PLONG Lock
)
{
    while (__InterlockedCompareExchange(Lock, 1, 0) != 0)
    {
        Sleep(0);
    }
}

static VOID
WopReleaseSpin(
    IN PLONG Lock
)
{
    __InterlockedExchange(Lock, 0);
}

static BOOLEAN
WopEnsurePortConnected(
    VOID
)
{
    if (gAudioPortHandle != NULL)
    {
        return TRUE;
    }

    WopAcquireSpin(&gPortLock);
    if (gAudioPortHandle == NULL)
    {
        ANSI_STRING PortName;
        SECURITY_QUALITY_OF_SERVICE Sqos;
        ULONG MaxMsgLen = sizeof(AUDIO_KPC_MESSAGE);

        RtlInitAnsiString(&PortName, AUDIO_PORT_NAME);
        RtlZeroMemory(&Sqos, sizeof(Sqos));
        Sqos.Length = sizeof(Sqos);
        Sqos.ImpersonationLevel = SecurityImpersonation;
        Sqos.ContextTrackingMode = SECURITY_DYNAMIC_TRACKING;

        VEASTATUS Status = VzConnectPort(
            &gAudioPortHandle,
            &PortName,
            &Sqos,
            NULL,
            NULL,
            KPC_MODE_MESSAGE,
            NULL,
            NULL
        );
        if (!VEA_SUCCESS(Status))
        {
            DPRINT("[VEAMM/WAVEOUT] VzConnectPort failed: status=0x%08lX\n", Status);
            gAudioPortHandle = NULL;
        }
    }
    WopReleaseSpin(&gPortLock);

    return (gAudioPortHandle != NULL);
}

static VOID
WopNotifyClient(
    IN PWAVEOUT_INSTANCE Inst,
    IN UINT              uMsg,
    IN DWORD_PTR         dwParam1,
    IN DWORD_PTR         dwParam2
)
{
    DWORD Type = Inst->CallbackFlags & CALLBACK_TYPEMASK;
    if (Type == CALLBACK_NULL || Inst->Callback == 0)
    {
        return;
    }

    switch (Type)
    {
        case CALLBACK_FUNCTION:
        {
            typedef VOID (CALLBACK *LPWAVECALLBACK)(
                HWAVEOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
            LPWAVECALLBACK Fn = (LPWAVECALLBACK)Inst->Callback;
            Fn((HWAVEOUT)Inst, uMsg, Inst->CallbackInstance, dwParam1, dwParam2);
            break;
        }
        case CALLBACK_WINDOW:
            PostMessageA((HWND)Inst->Callback, uMsg, (WPARAM)Inst, (LPARAM)dwParam1);
            break;

        case CALLBACK_EVENT:
            SetEvent((HANDLE)Inst->Callback);
            break;

        default:
            break;
    }
}

static ULONG
WopRingFreeBytes(
    IN PAUDIO_STREAM_SHM Shm
)
{
    ULONG W = Shm->WriteOffset % AUDIO_RING_BYTES;
    ULONG R = Shm->ReadOffset  % AUDIO_RING_BYTES;
    if (W >= R)
    {
        return (AUDIO_RING_BYTES - (W - R) - 1);
    }
    return (R - W - 1);
}

static VOID
WopWriteRingBytes(
    IN PAUDIO_STREAM_SHM Shm,
    IN CONST UCHAR      *Src,
    IN ULONG             Count
)
{
    ULONG W = Shm->WriteOffset % AUDIO_RING_BYTES;
    ULONG FirstPart = AUDIO_RING_BYTES - W;
    if (FirstPart >= Count)
    {
        RtlCopyMemory((PVOID)&Shm->Buffer[W], (PVOID)Src, Count);
    }
    else
    {
        RtlCopyMemory((PVOID)&Shm->Buffer[W], (PVOID)Src, FirstPart);
        RtlCopyMemory((PVOID)&Shm->Buffer[0], (PVOID)Src + FirstPart, Count - FirstPart);
    }

    /* Pastikan payload tertulis sebelum menggeser WriteOffset */
    __MemoryBarrier();
    Shm->WriteOffset = (W + Count) % AUDIO_RING_BYTES;
}

static DWORD
WINAPI
WopFeederWorkerThread(
    IN PVOID Parameter
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)Parameter;

    while (!Inst->Closing)
    {
        if (Inst->Resetting || Inst->Shm->State != AUD_STATE_RUNNING)
        {
            Sleep(2);
            continue;
        }

        WopAcquireSpin(&Inst->Lock);
        LPWAVEHDR Hdr = Inst->QueueHead;
        if (!Hdr)
        {
            WopReleaseSpin(&Inst->Lock);
            Sleep(2);
            continue;
        }

        ULONG RemainingInHdr = Hdr->dwBufferLength - Inst->CurrentHdrOffset;
        ULONG FreeSpace = WopRingFreeBytes(Inst->Shm);

        if (FreeSpace == 0)
        {
            WopReleaseSpin(&Inst->Lock);
            Sleep(2);
            continue;
        }

        ULONG Chunk = (RemainingInHdr < FreeSpace) ? RemainingInHdr : FreeSpace;
        ULONG BlockAlign = Inst->Format.nBlockAlign;
        if (BlockAlign > 1)
        {
            Chunk -= Chunk % BlockAlign;
        }
        if (Chunk == 0)
        {
            WopReleaseSpin(&Inst->Lock);
            Sleep(2);
            continue;
        }

        WopWriteRingBytes(
            Inst->Shm,
            (CONST UCHAR *)Hdr->lpData + Inst->CurrentHdrOffset,
            Chunk
        );

        Inst->CurrentHdrOffset += Chunk;

        if (Inst->CurrentHdrOffset >= Hdr->dwBufferLength)
        {
            /* Satu WAVEHDR selesai dikirim ke ring buffer */
            Inst->QueueHead = Hdr->lpNext;
            if (Inst->QueueHead == NULL)
            {
                Inst->QueueTail = NULL;
            }
            Hdr->lpNext = NULL;
            Inst->CurrentHdrOffset = 0;

            Hdr->dwFlags &= ~WHDR_INQUEUE;
            Hdr->dwFlags |= WHDR_DONE;
            WopReleaseSpin(&Inst->Lock);

            WopNotifyClient(Inst, WOM_DONE, (DWORD_PTR)Hdr, 0);
        }
        else
        {
            WopReleaseSpin(&Inst->Lock);
        }
    }

    return 0;
}

/* PUBLIC *****************************************************************/

UINT
WINAPI
waveOutGetNumDevs(
    VOID
)
{
    return WopEnsurePortConnected() ? 1 : 0;
}

MMRESULT
WINAPI
waveOutGetDevCapsA(
    IN  UINT_PTR       uDeviceID,
    OUT LPWAVEOUTCAPSA pwoc,
    IN  UINT           cbwoc
)
{
    if (!pwoc || cbwoc < sizeof(WAVEOUTCAPSA))
    {
        return MMSYSERR_INVALPARAM;
    }

    if (uDeviceID != WAVE_MAPPER && uDeviceID >= waveOutGetNumDevs())
    {
        return MMSYSERR_BADDEVICEID;
    }

    RtlZeroMemory(pwoc, sizeof(WAVEOUTCAPSA));
    pwoc->wMid           = 1;
    pwoc->wPid           = 1;
    pwoc->vDriverVersion = 0x0100;
    RtlCopyMemory(pwoc->szPname, "VeaOS Audio Output", 19);
    pwoc->dwFormats      = WAVE_FORMAT_4S16;
    pwoc->wChannels      = AUDIO_MIX_CHANNELS;
    pwoc->dwSupport      = 0x00000004; /* WAVECAPS_VOLUME */
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutOpen(
    OUT LPHWAVEOUT      phwo,
    IN  UINT            uDeviceID,
    IN  LPCWAVEFORMATEX pwfx,
    IN  DWORD_PTR       dwCallback,
    IN  DWORD_PTR       dwInstance,
    IN  DWORD           fdwOpen
)
{
    if (!phwo || !pwfx)
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutOpen invalid arguments: phwo=%p format=%p\n",
               phwo, pwfx);
        return MMSYSERR_INVALPARAM;
    }

    if (uDeviceID != WAVE_MAPPER && uDeviceID >= 1)
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutOpen invalid device id=%u\n", uDeviceID);
        return MMSYSERR_BADDEVICEID;
    }

    if (pwfx->wFormatTag != WAVE_FORMAT_PCM ||
        (pwfx->nChannels != 1 && pwfx->nChannels != 2) ||
        (pwfx->wBitsPerSample != 8 && pwfx->wBitsPerSample != 16) ||
        pwfx->nSamplesPerSec == 0)
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutOpen unsupported format: tag=%u channels=%u rate=%lu bits=%u\n",
               pwfx->wFormatTag, pwfx->nChannels,
               pwfx->nSamplesPerSec, pwfx->wBitsPerSample);
        return WAVERR_BADFORMAT;
    }

    if (!WopEnsurePortConnected())
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutOpen failed: audio port unavailable\n");
        return MMSYSERR_NODRIVER;
    }
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WAVEOUT_INSTANCE));
    if (!Inst)
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutOpen instance allocation failed\n");
        return MMSYSERR_NOMEM;
    }

    /* 1. Buat Section Shared Memory untuk stream ini */
    LARGE_INTEGER SectionSize;
    SectionSize.QuadPart = sizeof(AUDIO_STREAM_SHM);

    VEASTATUS Status = VzCreateSection(
        &Inst->SectionHandle,
        SECTION_ALL_ACCESS,
        NULL,
        &SectionSize,
        PAGE_READWRITE,
        SEC_COMMIT,
        NULL
    );
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[VEAMM/WAVEOUT] VzCreateSection failed: status=0x%08lX\n", Status);
        HeapFree(GetProcessHeap(), 0, Inst);
        return MMSYSERR_NOMEM;
    }

    SIZE_T ViewSize = sizeof(AUDIO_STREAM_SHM);
    PVOID BaseAddr = NULL;
    Status = VzMapViewOfSection(
        Inst->SectionHandle,
        NtCurrentProcess(),
        &BaseAddr,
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
        DPRINT("[VEAMM/WAVEOUT] VzMapViewOfSection failed: status=0x%08lX\n", Status);
        VzClose(Inst->SectionHandle);
        HeapFree(GetProcessHeap(), 0, Inst);
        return MMSYSERR_NOMEM;
    }

    Inst->Shm = (PAUDIO_STREAM_SHM)BaseAddr;
    RtlZeroMemory(Inst->Shm, sizeof(AUDIO_STREAM_SHM));
    Inst->Shm->State         = AUD_STATE_RUNNING;
    Inst->Shm->SampleRate    = pwfx->nSamplesPerSec;
    Inst->Shm->Channels      = pwfx->nChannels;
    Inst->Shm->BitsPerSample = pwfx->wBitsPerSample;
    Inst->Shm->VolumeLeft    = 100;
    Inst->Shm->VolumeRight   = 100;
    Inst->Shm->Muted         = FALSE;

    /* 2. Daftarkan stream ke audiosrv lewat KPC */
    AUDIO_KPC_MESSAGE Msg;
    RtlZeroMemory(&Msg, sizeof(Msg));
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.Header.DataLength  = sizeof(AUDIO_KPC_PAYLOAD);
    Msg.Header.TotalLength = sizeof(AUDIO_KPC_MESSAGE);
    Msg.Payload.Command          = AUDIO_CMD_OPEN_STREAM;
    Msg.Payload.SectionHandle    = Inst->SectionHandle;
    Msg.Payload.VolumeLeft       = 100;
    Msg.Payload.VolumeRight      = 100;

    Status = VzRequestWaitReplyPort(gAudioPortHandle, &Msg.Header, &Msg.Header);
    if (!VEA_SUCCESS(Status) || !VEA_SUCCESS(Msg.Payload.ResultStatus))
    {
        DPRINT("[VEAMM/WAVEOUT] AUDIO_CMD_OPEN_STREAM failed: request=0x%08lX result=0x%08lX\n",
               Status, Msg.Payload.ResultStatus);
        VzUnmapViewOfSection(NtCurrentProcess(), Inst->Shm);
        VzClose(Inst->SectionHandle);
        HeapFree(GetProcessHeap(), 0, Inst);
        return MMSYSERR_ERROR;
    }

    Inst->Magic            = WAVE_HANDLE_MAGIC;
    Inst->DeviceId         = uDeviceID;
    Inst->StreamId         = Msg.Payload.StreamId;
    Inst->Callback         = dwCallback;
    Inst->CallbackInstance = dwInstance;
    Inst->CallbackFlags    = fdwOpen;
    RtlCopyMemory(&Inst->Format, (PVOID)pwfx, sizeof(WAVEFORMATEX));

    DWORD Tid = 0;
    Inst->WorkerThread = CreateThread(NULL, 0, WopFeederWorkerThread, Inst, 0, &Tid);
    if (!Inst->WorkerThread)
    {
        DPRINT("[VEAMM/WAVEOUT] Feeder thread creation failed\n");
        VzUnmapViewOfSection(NtCurrentProcess(), Inst->Shm);
        VzClose(Inst->SectionHandle);
        HeapFree(GetProcessHeap(), 0, Inst);
        return MMSYSERR_NOMEM;
    }

    *phwo = (HWAVEOUT)Inst;
    WopNotifyClient(Inst, WOM_OPEN, 0, 0);
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutPrepareHeader(
    IN     HWAVEOUT  hwo,
    IN OUT LPWAVEHDR pwh,
    IN     UINT      cbwh
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }
    if (!pwh || cbwh < sizeof(WAVEHDR) || !pwh->lpData || pwh->dwBufferLength == 0)
    {
        return MMSYSERR_INVALPARAM;
    }

    pwh->dwFlags &= ~(WHDR_DONE | WHDR_INQUEUE);
    pwh->dwFlags |= WHDR_PREPARED;
    pwh->lpNext   = NULL;
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutUnprepareHeader(
    IN     HWAVEOUT  hwo,
    IN OUT LPWAVEHDR pwh,
    IN     UINT      cbwh
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }
    if (!pwh || cbwh < sizeof(WAVEHDR))
    {
        return MMSYSERR_INVALPARAM;
    }
    if (pwh->dwFlags & WHDR_INQUEUE)
    {
        return WAVERR_STILLPLAYING;
    }

    pwh->dwFlags &= ~WHDR_PREPARED;
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutWrite(
    IN     HWAVEOUT  hwo,
    IN OUT LPWAVEHDR pwh,
    IN     UINT      cbwh
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }
    if (!pwh || cbwh < sizeof(WAVEHDR) || !pwh->lpData)
    {
        DPRINT("[VEAMM/WAVEOUT] waveOutWrite invalid header: header=%p data=%p\n",
               pwh, pwh ? pwh->lpData : NULL);
        return MMSYSERR_INVALPARAM;
    }
    if (!(pwh->dwFlags & WHDR_PREPARED))
    {
        return WAVERR_UNPREPARED;
    }
    if (pwh->dwFlags & WHDR_INQUEUE)
    {
        return WAVERR_STILLPLAYING;
    }

    pwh->dwFlags &= ~WHDR_DONE;
    pwh->dwFlags |= WHDR_INQUEUE;
    pwh->lpNext   = NULL;

    WopAcquireSpin(&Inst->Lock);
    if (Inst->QueueTail)
    {
        Inst->QueueTail->lpNext = pwh;
    }
    else
    {
        Inst->QueueHead = pwh;
    }
    Inst->QueueTail = pwh;
    Inst->TotalBytesQueued += pwh->dwBufferLength;
    WopReleaseSpin(&Inst->Lock);

    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutPause(
    IN HWAVEOUT hwo
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }

    Inst->Shm->State = AUD_STATE_PAUSED;
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutRestart(
    IN HWAVEOUT hwo
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }

    Inst->Shm->State = AUD_STATE_RUNNING;
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutReset(
    IN HWAVEOUT hwo
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }

    Inst->Resetting = TRUE;
    Inst->Shm->State = AUD_STATE_STOPPED;

    WopAcquireSpin(&Inst->Lock);
    LPWAVEHDR Pending = Inst->QueueHead;
    Inst->QueueHead = NULL;
    Inst->QueueTail = NULL;
    Inst->CurrentHdrOffset = 0;
    Inst->Shm->ReadOffset  = Inst->Shm->WriteOffset;
    WopReleaseSpin(&Inst->Lock);

    /* Kembalikan semua WAVEHDR pending ke aplikasi */
    while (Pending != NULL)
    {
        LPWAVEHDR Next = Pending->lpNext;
        Pending->lpNext   = NULL;
        Pending->dwFlags &= ~WHDR_INQUEUE;
        Pending->dwFlags |= WHDR_DONE;
        WopNotifyClient(Inst, WOM_DONE, (DWORD_PTR)Pending, 0);
        Pending = Next;
    }

    Inst->Resetting = FALSE;
    Inst->Shm->State = AUD_STATE_RUNNING;
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutSetVolume(
    IN HWAVEOUT hwo,
    IN DWORD    dwVolume
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }

    /* Skala Win32 (0..0xFFFF) ke skala audiosrv (0..100) */
    UCHAR Left  = (UCHAR)(((dwVolume & 0xFFFF) * 100) / 0xFFFF);
    UCHAR Right = (UCHAR)((((dwVolume >> 16) & 0xFFFF) * 100) / 0xFFFF);

    Inst->Shm->VolumeLeft  = Left;
    Inst->Shm->VolumeRight = Right;

    AUDIO_KPC_MESSAGE Msg;
    RtlZeroMemory(&Msg, sizeof(Msg));
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.Header.DataLength  = sizeof(AUDIO_KPC_PAYLOAD);
    Msg.Header.TotalLength = sizeof(AUDIO_KPC_MESSAGE);
    Msg.Payload.Command          = AUDIO_CMD_SET_VOLUME;
    Msg.Payload.StreamId         = Inst->StreamId;
    Msg.Payload.VolumeLeft       = Left;
    Msg.Payload.VolumeRight      = Right;
    Msg.Payload.Muted            = Inst->Shm->Muted;

    VzRequestWaitReplyPort(gAudioPortHandle, &Msg.Header, &Msg.Header);
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutGetVolume(
    IN  HWAVEOUT hwo,
    OUT PDWORD  pdwVolume
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }
    if (!pdwVolume)
    {
        return MMSYSERR_INVALPARAM;
    }

    DWORD Left  = ((DWORD)Inst->Shm->VolumeLeft  * 0xFFFF) / 100;
    DWORD Right = ((DWORD)Inst->Shm->VolumeRight * 0xFFFF) / 100;
    *pdwVolume  = (Right << 16) | (Left & 0xFFFF);
    return MMSYSERR_NOERROR;
}

MMRESULT
WINAPI
waveOutClose(
    IN HWAVEOUT hwo
)
{
    PWAVEOUT_INSTANCE Inst = (PWAVEOUT_INSTANCE)hwo;
    if (!Inst || Inst->Magic != WAVE_HANDLE_MAGIC)
    {
        return MMSYSERR_INVALHANDLE;
    }

    WopAcquireSpin(&Inst->Lock);
    BOOLEAN HasPending = (Inst->QueueHead != NULL);
    WopReleaseSpin(&Inst->Lock);
    if (HasPending)
    {
        return WAVERR_STILLPLAYING;
    }

    Inst->Closing = TRUE;
    if (Inst->WorkerThread)
    {
        WaitForSingleObject(Inst->WorkerThread, INFINITE);
        CloseHandle(Inst->WorkerThread);
    }

    AUDIO_KPC_MESSAGE Msg;
    RtlZeroMemory(&Msg, sizeof(Msg));
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.Header.DataLength  = sizeof(AUDIO_KPC_PAYLOAD);
    Msg.Header.TotalLength = sizeof(AUDIO_KPC_MESSAGE);
    Msg.Payload.Command          = AUDIO_CMD_CLOSE_STREAM;
    Msg.Payload.StreamId         = Inst->StreamId;

    VzRequestWaitReplyPort(gAudioPortHandle, &Msg.Header, &Msg.Header);

    WopNotifyClient(Inst, WOM_CLOSE, 0, 0);

    Inst->Magic = 0;
    VzUnmapViewOfSection(NtCurrentProcess(), Inst->Shm);
    VzClose(Inst->SectionHandle);
    HeapFree(GetProcessHeap(), 0, Inst);
    return MMSYSERR_NOERROR;
}

/* EOF */