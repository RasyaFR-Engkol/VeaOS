/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sound.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Sound playing
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veamm_priv.h>
#include <psdk/audfile.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sound.c
 * --------------------------------------------------------------------- */

#define SOUND_SUPPORTED_FLAGS \
    (SND_ASYNC | SND_NODEFAULT | SND_MEMORY | SND_LOOP | SND_NOSTOP | \
     SND_PURGE | SND_APPLICATION | SND_NOWAIT | SND_FILENAME | \
     SND_SENTRY | SND_SYSTEM)

typedef struct _SOUND_CONTEXT {
    PUCHAR       Image;
    ULONG        ImageSize;
    ULONG        DataOffset;
    ULONG        DataLength;
    WAVEFORMATEX Format;
    BOOL         Loop;
    volatile BOOL StopRequested;
    BOOL         Asynchronous;
} SOUND_CONTEXT, *PSOUND_CONTEXT;

static LONG   gSoundApiLock = 0;
static LONG   gSoundStateLock = 0;
static HANDLE gSoundThread = NULL;
static PSOUND_CONTEXT gCurrentSound = NULL;

static VOID
SndAcquireLock(
    IN PLONG Lock
)
{
    while (__InterlockedCompareExchange(Lock, 1, 0) != 0)
    {
        Sleep(0);
    }
}

static VOID
SndReleaseLock(
    IN PLONG Lock
)
{
    __InterlockedExchange(Lock, 0);
}

static BOOL
SndFourCcEquals(
    IN const UCHAR *Value,
    IN const CHAR  *FourCc
)
{
    return (Value[0] == (UCHAR)FourCc[0] &&
            Value[1] == (UCHAR)FourCc[1] &&
            Value[2] == (UCHAR)FourCc[2] &&
            Value[3] == (UCHAR)FourCc[3]);
}

static BOOL
SndParseWave(
    IN  PUCHAR         Image,
    IN  ULONG          ImageSize,
    OUT PWAVEFORMATEX  Format,
    OUT PULONG         DataOffset,
    OUT PULONG         DataLength
)
{
    if (!Image || ImageSize < sizeof(RIFF_HEADER))
    {
        DPRINT("[VEAMM/SOUND] Invalid WAV image: image=%p size=%lu\n",
               Image, ImageSize);
        return FALSE;
    }

    PRIFF_HEADER Riff = (PRIFF_HEADER)Image;
    if (!SndFourCcEquals(Riff->ChunkId, "RIFF") ||
        !SndFourCcEquals(Riff->Format, "WAVE") ||
        Riff->ChunkSize < 4 ||
        Riff->ChunkSize > ImageSize - 8)
    {
        DPRINT("[VEAMM/SOUND] Invalid RIFF header: size=%lu riffSize=%lu\n",
               ImageSize, Riff->ChunkSize);
        return FALSE;
    }

    ULONG RiffEnd = Riff->ChunkSize + 8;
    ULONG Cursor = sizeof(RIFF_HEADER);
    BOOL HaveFormat = FALSE;
    BOOL HaveData = FALSE;
    RtlZeroMemory(Format, sizeof(*Format));

    while (Cursor <= RiffEnd && RiffEnd - Cursor >= sizeof(WAV_CHUNK_HEADER))
    {
        PWAV_CHUNK_HEADER Chunk = (PWAV_CHUNK_HEADER)(Image + Cursor);
        ULONG PayloadOffset = Cursor + sizeof(WAV_CHUNK_HEADER);
        ULONG Remaining = RiffEnd - PayloadOffset;
        if (Chunk->Size > Remaining)
        {
            DPRINT("[VEAMM/SOUND] WAV chunk exceeds RIFF bounds: id=%c%c%c%c chunk=%lu remaining=%lu\n",
                   Chunk->Id[0], Chunk->Id[1], Chunk->Id[2], Chunk->Id[3],
                   Chunk->Size, Remaining);
            return FALSE;
        }

        if (SndFourCcEquals(Chunk->Id, "fmt ") && !HaveFormat)
        {
            if (Chunk->Size < sizeof(WAV_FMT_CHUNK))
            {
                return FALSE;
            }

            PWAV_FMT_CHUNK WaveFormat = (PWAV_FMT_CHUNK)(Image + PayloadOffset);
            Format->wFormatTag = WaveFormat->AudioFormat;
            Format->nChannels = WaveFormat->NumChannels;
            Format->nSamplesPerSec = WaveFormat->SampleRate;
            Format->nAvgBytesPerSec = WaveFormat->ByteRate;
            Format->nBlockAlign = WaveFormat->BlockAlign;
            Format->wBitsPerSample = WaveFormat->BitsPerSample;
            Format->cbSize = (Chunk->Size >= 18)
                ? *(const WORD *)(Image + PayloadOffset + 16)
                : 0;

            if (Format->wFormatTag != WAVE_FORMAT_PCM ||
                (Format->nChannels != 1 && Format->nChannels != 2) ||
                (Format->wBitsPerSample != 8 && Format->wBitsPerSample != 16) ||
                Format->nSamplesPerSec == 0 ||
                Format->nBlockAlign !=
                    Format->nChannels * (Format->wBitsPerSample / 8) ||
                Format->nAvgBytesPerSec !=
                    Format->nSamplesPerSec * Format->nBlockAlign)
            {
                DPRINT("[VEAMM/SOUND] Unsupported WAV format: tag=%u channels=%u rate=%lu bits=%u align=%u avg=%lu\n",
                       Format->wFormatTag,
                       Format->nChannels,
                       Format->nSamplesPerSec,
                       Format->wBitsPerSample,
                       Format->nBlockAlign,
                       Format->nAvgBytesPerSec);
                return FALSE;
            }
            HaveFormat = TRUE;
        }
        else if (SndFourCcEquals(Chunk->Id, "data") && !HaveData)
        {
            *DataOffset = PayloadOffset;
            *DataLength = Chunk->Size;
            HaveData = (Chunk->Size != 0);
        }

        ULONG PaddedSize = Chunk->Size + (Chunk->Size & 1);
        if (PaddedSize < Chunk->Size || PaddedSize > RiffEnd - PayloadOffset)
        {
            if (Chunk->Size == Remaining)
            {
                Cursor = RiffEnd;
                break;
            }
            return FALSE;
        }
        Cursor = PayloadOffset + PaddedSize;
    }

    if (!HaveFormat || !HaveData)
    {
        DPRINT("[VEAMM/SOUND] WAV missing required chunks: fmt=%u data=%u\n",
               HaveFormat, HaveData);
        return FALSE;
    }

    return TRUE;
}

static BOOL
SndWaitForTimer(
    IN HANDLE             TimerEvent,
    IN volatile const BOOL *StopRequested,
    IN ULONGLONG           Duration
)
{
    while (Duration != 0 && !*StopRequested)
    {
        UINT Chunk = (Duration > MM_TIMER_MAX_PERIOD)
            ? MM_TIMER_MAX_PERIOD
            : (UINT)Duration;
        ResetEvent(TimerEvent);

        MMRESULT TimerId = timeSetEvent(
            Chunk,
            1,
            (LPTIMECALLBACK)TimerEvent,
            (DWORD_PTR)TimerEvent,
            TIME_ONESHOT | TIME_CALLBACK_EVENT_SET | TIME_KILL_SYNCHRONOUS
        );
        if (TimerId == 0)
        {
            DPRINT("[VEAMM/SOUND] timeSetEvent failed: duration=%u ms\n", Chunk);
            return FALSE;
        }

        while (!*StopRequested &&
               WaitForSingleObject(TimerEvent, 10) != WAIT_OBJECT_0)
        {
        }

        if (*StopRequested)
        {
            timeKillEvent(TimerId);
            break;
        }
        Duration -= Chunk;
    }
    return !*StopRequested;
}

static BOOL
SndPlayContext(
    IN PSOUND_CONTEXT Context
)
{
    HANDLE WaveEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE TimerEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!WaveEvent || !TimerEvent)
    {
        DPRINT("[VEAMM/SOUND] CreateEvent failed: wave=%p timer=%p\n",
               WaveEvent, TimerEvent);
        if (WaveEvent) CloseHandle(WaveEvent);
        if (TimerEvent) CloseHandle(TimerEvent);
        return FALSE;
    }

    HWAVEOUT WaveOut = NULL;
    BOOL Prepared = FALSE;
    BOOL Result = FALSE;
    WAVEHDR Header;
    RtlZeroMemory(&Header, sizeof(Header));

    MMRESULT MmResult = waveOutOpen(
            &WaveOut,
            WAVE_MAPPER,
            &Context->Format,
            (DWORD_PTR)WaveEvent,
            0,
            CALLBACK_EVENT);
    if (MmResult != MMSYSERR_NOERROR)
    {
        DPRINT("[VEAMM/SOUND] waveOutOpen failed: result=%u rate=%lu channels=%u bits=%u\n",
               MmResult,
               Context->Format.nSamplesPerSec,
               Context->Format.nChannels,
               Context->Format.wBitsPerSample);
        goto Cleanup;
    }
    Header.lpData = (PSTR)(Context->Image + Context->DataOffset);
    Header.dwBufferLength = Context->DataLength;
    MmResult = waveOutPrepareHeader(WaveOut, &Header, sizeof(Header));
    if (MmResult != MMSYSERR_NOERROR)
    {
        DPRINT("[VEAMM/SOUND] waveOutPrepareHeader failed: result=%u\n", MmResult);
        goto Cleanup;
    }
    Prepared = TRUE;

    ULONGLONG Duration =
        ((ULONGLONG)Context->DataLength * 1000 +
         Context->Format.nAvgBytesPerSec - 1) /
        Context->Format.nAvgBytesPerSec;
    if (Duration == 0)
    {
        Duration = 1;
    }

    Result = TRUE;
    do
    {
        if (Context->StopRequested)
        {
            Result = FALSE;
            break;
        }

        ResetEvent(WaveEvent);
        MmResult = waveOutWrite(WaveOut, &Header, sizeof(Header));
        if (MmResult != MMSYSERR_NOERROR)
        {
            DPRINT("[VEAMM/SOUND] waveOutWrite failed: result=%u bytes=%lu\n",
                   MmResult, Header.dwBufferLength);
            Result = FALSE;
            break;
        }
        while (!Context->StopRequested &&
               WaitForSingleObject(WaveEvent, 10) != WAIT_OBJECT_0)
        {
        }
        if (Context->StopRequested)
        {
            Result = FALSE;
            break;
        }

        if (!SndWaitForTimer(TimerEvent, &Context->StopRequested, Duration))
        {
            Result = FALSE;
            break;
        }
    } while (Context->Asynchronous && (Context->Loop) && !Context->StopRequested);

    if (Context->StopRequested)
    {
        Result = FALSE;
    }

Cleanup:
    if (WaveOut)
    {
        if (Prepared && (Header.dwFlags & WHDR_INQUEUE))
        {
            waveOutReset(WaveOut);
        }
        if (Prepared)
        {
            waveOutUnprepareHeader(WaveOut, &Header, sizeof(Header));
        }
        MmResult = waveOutClose(WaveOut);
        if (MmResult != MMSYSERR_NOERROR)
        {
            DPRINT("[VEAMM/SOUND] waveOutClose failed: result=%u\n", MmResult);
        }
    }
    CloseHandle(TimerEvent);
    CloseHandle(WaveEvent);
    return Result;
}

static DWORD
WINAPI
SndAsyncWorker(
    IN PVOID Parameter
)
{
    PSOUND_CONTEXT Context = (PSOUND_CONTEXT)Parameter;
    BOOL Result = SndPlayContext(Context);

    if (Context->Asynchronous)
    {
        SndAcquireLock(&gSoundStateLock);
        if (gCurrentSound == Context)
        {
            gCurrentSound = NULL;
        }
        SndReleaseLock(&gSoundStateLock);
    }
    HeapFree(GetProcessHeap(), 0, Context->Image);
    HeapFree(GetProcessHeap(), 0, Context);
    return 0;
}

static BOOL
SndStopCurrent(
    IN BOOL NoStop
)
{
    SndAcquireLock(&gSoundStateLock);
    if (NoStop && gCurrentSound != NULL)
    {
        SndReleaseLock(&gSoundStateLock);
        return FALSE;
    }
    if (gCurrentSound)
    {
        gCurrentSound->StopRequested = TRUE;
    }
    SndReleaseLock(&gSoundStateLock);

    if (gSoundThread)
    {
        WaitForSingleObject(gSoundThread, INFINITE);
        CloseHandle(gSoundThread);
        gSoundThread = NULL;
    }
    return TRUE;
}

static BOOL
SndLoadFile(
    IN  PSTR FileName,
    OUT PUCHAR *Image,
    OUT PULONG ImageSize
)
{
    CHAR Path[MAX_PATH];
    ULONG Index = 0;
    if (!FileName || FileName[0] == '\0')
    {
        DPRINT("[VEAMM/SOUND] Empty sound filename\n");
        return FALSE;
    }

    BOOLEAN HasDrive = (FileName[0] != '\0' && FileName[1] != '\0' &&
                    (FileName[2] == ':' || FileName[3] == ':' || FileName[4] == ':'));

    if (FileName[0] != '/' && !HasDrive)
    {
        Path[Index++] = '/';
    }

    while (Index < MAX_PATH - 1 && *FileName)
    {
        Path[Index++] = *FileName++;
    }
    if (*FileName != '\0')
    {
        DPRINT("[VEAMM/SOUND] Sound filename exceeds MAX_PATH\n");
        return FALSE;
    }
    Path[Index] = '\0';

    HANDLE File = CreateFileA(
        Path,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (!File || File == INVALID_HANDLE_VALUE)
    {
        DPRINT("[VEAMM/SOUND] CreateFileA failed for '%s': handle=%p\n", Path, File);
        return FALSE;
    }

    ULONG HighSize = 0;
    ULONG Size = GetFileSize(File, &HighSize);
    if (Size == (ULONG)-1 || HighSize != 0 || Size < sizeof(RIFF_HEADER))
    {
        DPRINT("[VEAMM/SOUND] Invalid WAV file size: low=%lu high=%lu\n",
               Size, HighSize);
        CloseHandle(File);
        return FALSE;
    }

    PUCHAR Buffer = (PUCHAR)HeapAlloc(GetProcessHeap(), 0, Size);
    if (!Buffer)
    {
        DPRINT("[VEAMM/SOUND] WAV image allocation failed: size=%lu\n", Size);
        CloseHandle(File);
        return FALSE;
    }

    ULONG BytesRead = 0;
    BOOL ReadSuccess = ReadFile(File, Buffer, Size, &BytesRead, NULL);
    CloseHandle(File);
    if (!ReadSuccess || BytesRead != Size)
    {
        DPRINT("[VEAMM/SOUND] WAV read failed: success=%u read=%lu expected=%lu\n",
               ReadSuccess, BytesRead, Size);
        HeapFree(GetProcessHeap(), 0, Buffer);
        return FALSE;
    }

    *Image = Buffer;
    *ImageSize = Size;
    return TRUE;
}

BOOL
WINAPI
PlaySoundA(
    IN PSTR pszSound,
    IN HMODULE hmod,
    IN DWORD fdwSound
)
{
    UNREFERENCED_PARAMETER(hmod);

    SndAcquireLock(&gSoundApiLock);
    if (!pszSound || (fdwSound & SND_PURGE))
    {
        BOOL Stopped = SndStopCurrent(FALSE);
        SndReleaseLock(&gSoundApiLock);
        return Stopped;
    }

    if ((fdwSound & ~SOUND_SUPPORTED_FLAGS) != 0 ||
        ((fdwSound & SND_LOOP) && !(fdwSound & SND_ASYNC)) ||
        ((fdwSound & SND_MEMORY) && (fdwSound & SND_FILENAME)))
    {
        DPRINT("[VEAMM/SOUND] Unsupported PlaySoundA flags: 0x%08lX\n", fdwSound);
        SndReleaseLock(&gSoundApiLock);
        return FALSE;
    }

    if (!SndStopCurrent((fdwSound & SND_NOSTOP) != 0))
    {
        SndReleaseLock(&gSoundApiLock);
        return FALSE;
    }

    PUCHAR Image = NULL;
    ULONG ImageSize = 0;
    if (fdwSound & SND_MEMORY)
    {
        if (!pszSound)
        {
            SndReleaseLock(&gSoundApiLock);
            return FALSE;
        }

        PRIFF_HEADER Riff = (PRIFF_HEADER)pszSound;
        if (!SndFourCcEquals(Riff->ChunkId, "RIFF") ||
            Riff->ChunkSize > (ULONG)-1 - 8)
        {
            SndReleaseLock(&gSoundApiLock);
            return FALSE;
        }
        ImageSize = Riff->ChunkSize + 8;
        Image = (PUCHAR)HeapAlloc(GetProcessHeap(), 0, ImageSize);
        if (!Image)
        {
            SndReleaseLock(&gSoundApiLock);
            return FALSE;
        }
        RtlCopyMemory(Image, (PVOID)pszSound, ImageSize);
    }
    else if (!SndLoadFile(pszSound, &Image, &ImageSize))
    {
        SndReleaseLock(&gSoundApiLock);
        return FALSE;
    }

    PSOUND_CONTEXT Context =
        (PSOUND_CONTEXT)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Context));
    if (!Context)
    {
        DPRINT("[VEAMM/SOUND] Playback context allocation failed\n");
        HeapFree(GetProcessHeap(), 0, Image);
        SndReleaseLock(&gSoundApiLock);
        return FALSE;
    }

    Context->Image = Image;
    Context->ImageSize = ImageSize;
    Context->Loop = (fdwSound & SND_LOOP) != 0;
    Context->Asynchronous = (fdwSound & SND_ASYNC) != 0;
    if (!SndParseWave(
            Image,
            ImageSize,
            &Context->Format,
            &Context->DataOffset,
            &Context->DataLength))
    {
        DPRINT("[VEAMM/SOUND] PlaySoundA rejected invalid/unsupported WAV data\n");
        HeapFree(GetProcessHeap(), 0, Image);
        HeapFree(GetProcessHeap(), 0, Context);
        SndReleaseLock(&gSoundApiLock);
        return FALSE;
    }

    if (Context->Asynchronous)
    {
        SndAcquireLock(&gSoundStateLock);
        gCurrentSound = Context;
        SndReleaseLock(&gSoundStateLock);

        DWORD ThreadId = 0;
        gSoundThread = CreateThread(
            NULL,
            0,
            SndAsyncWorker,
            Context,
            0,
            &ThreadId
        );
        if (!gSoundThread)
        {
            DPRINT("[VEAMM/SOUND] Failed to create asynchronous playback thread\n");
            SndAcquireLock(&gSoundStateLock);
            gCurrentSound = NULL;
            SndReleaseLock(&gSoundStateLock);
            HeapFree(GetProcessHeap(), 0, Image);
            HeapFree(GetProcessHeap(), 0, Context);
            SndReleaseLock(&gSoundApiLock);
            return FALSE;
        }

        SndReleaseLock(&gSoundApiLock);
        return TRUE;
    }

    BOOL Result = SndPlayContext(Context);
    HeapFree(GetProcessHeap(), 0, Image);
    HeapFree(GetProcessHeap(), 0, Context);
    SndReleaseLock(&gSoundApiLock);
    return Result;
}

