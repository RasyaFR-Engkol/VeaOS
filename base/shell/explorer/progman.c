/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : progman.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Progman
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <explorer.h>
#include <psdk/ks.h>
#include <psdk/audfile.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file progman.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static CHAR gWallpaperPath[MAX_PATH];
static HBITMAP ghWallpaperBmp = NULL;
static BITMAP  gWallpaperInfo;

/* PRIVATE ****************************************************************/

static VOID
ExpProgmanUnloadWallpaper(VOID)
{
    if (ghWallpaperBmp != NULL)
    {
        DeleteObject(ghWallpaperBmp);
        ghWallpaperBmp = NULL;
    }

    RtlZeroMemory(&gWallpaperInfo, sizeof(gWallpaperInfo));
}

static VOID
ExpProgmanReloadWallpaper(
    IN HWND hWnd
)
{
    ExpProgmanUnloadWallpaper();
    RtlZeroMemory(gWallpaperPath, sizeof(gWallpaperPath));

    if (SystemParametersInfoA(SPI_GETDESKWALLPAPER,
                              sizeof(gWallpaperPath),
                              gWallpaperPath,
                              0) && gWallpaperPath[0] != '\0')
    {
        DPRINT("Progman: Wallpaper path = '%s'\n", gWallpaperPath);

        ghWallpaperBmp = (HBITMAP)LoadImageA(
            NULL,
            gWallpaperPath,
            IMAGE_BITMAP,
            0,
            0,
            LR_LOADFROMFILE
        );

        if (ghWallpaperBmp != NULL)
        {
            if (GetObjectA(ghWallpaperBmp, sizeof(BITMAP), &gWallpaperInfo) == 0)
            {
                DPRINT("Progman: GetObjectA gagal untuk wallpaper\n");
                ExpProgmanUnloadWallpaper();
            }
            else
            {
                DPRINT("Progman: Wallpaper loaded (%ldx%ld, %u bpp)\n",
                       gWallpaperInfo.bmWidth,
                       gWallpaperInfo.bmHeight,
                       gWallpaperInfo.bmBitsPixel);
            }
        }
        else
        {
            DPRINT("Progman: LoadImageA gagal memuat '%s'\n", gWallpaperPath);
        }
    }
    else
    {
        DPRINT("Progman: Tidak ada wallpaper, pakai COLOR_DESKTOP\n");
    }

    InvalidateRect(hWnd, NULL, TRUE);
}

/* PUBLIC *****************************************************************/

LRESULT
CALLBACK
ExpProgmanWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
            ExpProgmanReloadWallpaper(hWnd);
            return 0;

        case WM_ERASEBKGND:
        {
            /* Jika ada wallpaper full-screen, biarkan WM_PAINT yang menggambar agar tidak flicker */
            if (ghWallpaperBmp != NULL)
            {
                return 1;
            }

            HDC hDC = (HDC)wParam;
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            FillRect(hDC, &rcClient, (HBRUSH)(COLOR_DESKTOP + 1));
            return 1;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hDC = BeginPaint(hWnd, &ps);
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            INT ClientW = rcClient.right - rcClient.left;
            INT ClientH = rcClient.bottom - rcClient.top;
            BOOL Drawn = FALSE;

            if (ghWallpaperBmp != NULL &&
                gWallpaperInfo.bmWidth > 0 &&
                gWallpaperInfo.bmHeight > 0)
            {
                HDC hMemDC = CreateCompatibleDC(hDC);
                if (hMemDC != NULL)
                {
                    HGDIOBJ hOldBmp = SelectObject(hMemDC, ghWallpaperBmp);

                    Drawn = StretchBlt(
                        hDC,
                        0,
                        0,
                        ClientW,
                        ClientH,
                        hMemDC,
                        0,
                        0,
                        gWallpaperInfo.bmWidth,
                        gWallpaperInfo.bmHeight,
                        SRCCOPY
                    );

                    if (hOldBmp != NULL)
                    {
                        SelectObject(hMemDC, hOldBmp);
                    }
                    DeleteDC(hMemDC);
                }
            }

            if (!Drawn)
            {
                FillRect(hDC, &ps.rcPaint, (HBRUSH)(COLOR_DESKTOP + 1));
            }

            EndPaint(hWnd, &ps);
            return 0;
        }
        
        case WM_WINDOWPOSCHANGING:
        {
            /* Paksa Progman selalu stay di paling bawah Z-order */
            PWINDOWPOS pPos = (PWINDOWPOS)lParam;
            if (pPos)
            {
                pPos->hwndInsertAfter = HWND_BOTTOM;
            }
            return 0;
        }

        case WM_CLOSE:
            /* Jangan biarkan Alt+F4 menutup desktop; nanti bisa picu Shutdown dialog */
            return 0;

        default:
            return DefWindowProcA(hWnd, Msg, wParam, lParam);
    }
}

static const SHORT gSineTable64[64] = {
         0,   1606,   3196,   4756,   6270,   7723,   9102,  10394,
     11585,  12665,  13623,  14449,  15137,  15679,  16069,  16305,
     16384,  16305,  16069,  15679,  15137,  14449,  13623,  12665,
     11585,  10394,   9102,   7723,   6270,   4756,   3196,   1606,
         0,  -1606,  -3196,  -4756,  -6270,  -7723,  -9102, -10394,
    -11585, -12665, -13623, -14449, -15137, -15679, -16069, -16305,
    -16384, -16305, -16069, -15679, -15137, -14449, -13623, -12665,
    -11585, -10394,  -9102,  -7723,  -6270,  -4756,  -3196,  -1606
};

static VOID
ExpFillSinePcmStereo16(
    SHORT *Buffer,
    ULONG FrameCount,
    ULONG SampleRate,
    ULONG FreqHz,
    ULONG *PhaseAccum
)
{
    ULONG Step = (ULONG)(((ULONGLONG)FreqHz << 16) / SampleRate);
    ULONG Phase = *PhaseAccum;
    ULONG i;

    for (i = 0; i < FrameCount; i++)
    {
        ULONG Idx = (Phase >> 10) & 63;
        SHORT Sample = gSineTable64[Idx];

        Buffer[i * 2 + 0] = Sample;
        Buffer[i * 2 + 1] = Sample;
        Phase += Step;
    }

    *PhaseAccum = Phase;
}

static
BOOLEAN
ExpParseWavBuffer(
    IN PUCHAR FileBuf,
    IN ULONG FileSize,
    OUT PWAV_FMT_CHUNK OutFmt,
    OUT PUCHAR *OutPcmData,
    OUT PULONG OutPcmSize
)
{
    PRIFF_HEADER Riff;
    ULONG Offset;
    BOOLEAN HasFmt = FALSE;
    BOOLEAN HasData = FALSE;

    if (!FileBuf || FileSize < sizeof(RIFF_HEADER)) {
        return FALSE;
    }

    Riff = (PRIFF_HEADER)FileBuf;
    if (RtlCompareMemory(Riff->ChunkId, "RIFF", 4) != 4 ||
        RtlCompareMemory(Riff->Format, "WAVE", 4) != 4) {
        return FALSE;
    }

    Offset = sizeof(RIFF_HEADER);
    while (Offset + sizeof(WAV_CHUNK_HEADER) <= FileSize) {
        PWAV_CHUNK_HEADER Chunk = (PWAV_CHUNK_HEADER)(FileBuf + Offset);
        ULONG DataOffset = Offset + sizeof(WAV_CHUNK_HEADER);

        if (DataOffset + Chunk->Size > FileSize) {
            break;
        }

        if (RtlCompareMemory(Chunk->Id, "fmt ", 4) == 4) {
            if (Chunk->Size < sizeof(WAV_FMT_CHUNK)) {
                return FALSE;
            }
            RtlCopyMemory(OutFmt, FileBuf + DataOffset, sizeof(WAV_FMT_CHUNK));
            if (OutFmt->AudioFormat != WAV_FORMAT_PCM) {
                return FALSE;
            }
            HasFmt = TRUE;
        } else if (RtlCompareMemory(Chunk->Id, "data", 4) == 4) {
            *OutPcmData = FileBuf + DataOffset;
            *OutPcmSize = Chunk->Size;
            HasData = TRUE;
        }

        if (HasFmt && HasData) {
            return TRUE;
        }

        /* RIFF chunk selalu word-aligned (genap) */
        Offset = DataOffset + ((Chunk->Size + 1) & ~1UL);
    }

    return FALSE;
}

static ULONG
VEAPI
ExpAudioTestThread(PVOID Parameter)
{
    HANDLE hFile;
    HANDLE hAudio;
    HANDLE hEvent;
    HANDLE hHeap;
    PUCHAR FileBuf = NULL;
    PUCHAR PcmData = NULL;
    ULONG FileSize = 0;
    ULONG PcmSize = 0;
    DWORD BytesRead = 0;
    DWORD BytesReturned = 0;
    WAV_FMT_CHUNK WavFmt;
    AUD_MINIPORT_CAPS Caps;
    AUD_FORMAT_PARAMS Fmt;
    AUD_VOLUME_PARAMS Vol;
    AUD_STREAM_STATE State;
    KS_STREAM_POSITION Pos;
    const ULONG MaxChunkBytes = 2048;
    ULONG TotalBytesSent = 0;
    ULONG StallCount = 0;

    (void)Parameter;

    /* 1. Buka dan baca D1P1:/VeaOS/Media/startup.wav ke memory */
    hFile = CreateFileA(
        "D1P1:/VeaOS/Media/startup.wav",
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return 10;
    }

    FileSize = GetFileSize(hFile, NULL);
    if (FileSize == 0 || FileSize == INVALID_FILE_SIZE)
    {
        CloseHandle(hFile);
        return 11;
    }

    hHeap = RtlGetProcessHeap();
    FileBuf = (PUCHAR)RtlAllocateHeap(hHeap, 0, FileSize);
    if (FileBuf == NULL)
    {
        CloseHandle(hFile);
        return 12;
    }

    if (!ReadFile(hFile, FileBuf, FileSize, &BytesRead, NULL) || BytesRead != FileSize)
    {
        RtlFreeHeap(hHeap, 0, FileBuf);
        CloseHandle(hFile);
        return 13;
    }
    CloseHandle(hFile);

    RtlZeroMemory(&WavFmt, sizeof(WavFmt));
    if (!ExpParseWavBuffer(FileBuf, FileSize, &WavFmt, &PcmData, &PcmSize) || PcmSize == 0)
    {
        RtlFreeHeap(hHeap, 0, FileBuf);
        return 14;
    }

    /* 2. Buka audio stream dan atur format sesuai header WAV */
    hAudio = CreateFileA(
        "dev:KStream0",
        VEA_GENERIC_READ | VEA_GENERIC_WRITE,
        0,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hAudio == INVALID_HANDLE_VALUE)
    {
        RtlFreeHeap(hHeap, 0, FileBuf);
        return 1;
    }

    RtlZeroMemory(&Caps, sizeof(Caps));
    if (!DeviceIoControl(hAudio, IOCTL_KS_GET_CAPS, NULL, 0, &Caps, sizeof(Caps), &BytesReturned, NULL))
    {
        CloseHandle(hAudio);
        RtlFreeHeap(hHeap, 0, FileBuf);
        return 2;
    }

    Fmt.SampleRate    = WavFmt.SampleRate;
    Fmt.BitsPerSample = WavFmt.BitsPerSample;
    Fmt.Channels      = WavFmt.NumChannels;
    if (!DeviceIoControl(hAudio, IOCTL_KS_SET_FORMAT, &Fmt, sizeof(Fmt), NULL, 0, &BytesReturned, NULL))
    {
        CloseHandle(hAudio);
        RtlFreeHeap(hHeap, 0, FileBuf);
        return 3;
    }

    Vol.Left  = 100;
    Vol.Right = 100;
    Vol.Mute  = FALSE;
    DeviceIoControl(hAudio, IOCTL_KS_SET_VOLUME, &Vol, sizeof(Vol), NULL, 0, &BytesReturned, NULL);

    hEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (hEvent != NULL)
    {
        DeviceIoControl(hAudio, IOCTL_KS_REGISTER_EVENT, &hEvent, sizeof(HANDLE), NULL, 0, &BytesReturned, NULL);
    }

    /* 3. Pre-fill ring buffer awal sebelum DMA dimulai */
    while (TotalBytesSent < PcmSize)
    {
        ULONG Remaining = PcmSize - TotalBytesSent;
        ULONG BytesToWrite = (Remaining < MaxChunkBytes) ? Remaining : MaxChunkBytes;

        RtlZeroMemory(&Pos, sizeof(Pos));
        if (!DeviceIoControl(hAudio, IOCTL_KS_GET_POSITION, NULL, 0, &Pos, sizeof(Pos), &BytesReturned, NULL))
        {
            break;
        }
        if (Pos.AvailableBytes < BytesToWrite)
        {
            break;
        }

        if (!DeviceIoControl(hAudio, IOCTL_KS_WRITE_PCM, PcmData + TotalBytesSent, BytesToWrite, NULL, 0, &BytesReturned, NULL) ||
            BytesReturned == 0)
        {
            break;
        }
        TotalBytesSent += BytesReturned;
    }

    State = AUD_STATE_RUNNING;
    if (!DeviceIoControl(hAudio, IOCTL_KS_SET_STATE, &State, sizeof(State), NULL, 0, &BytesReturned, NULL))
    {
        if (hEvent != NULL) CloseHandle(hEvent);
        CloseHandle(hAudio);
        RtlFreeHeap(hHeap, 0, FileBuf);
        return 4;
    }

    /* 4. Streaming sisa payload PCM sampai selesai */
    while (TotalBytesSent < PcmSize)
    {
        ULONG Remaining = PcmSize - TotalBytesSent;
        ULONG BytesToWrite = (Remaining < MaxChunkBytes) ? Remaining : MaxChunkBytes;

        RtlZeroMemory(&Pos, sizeof(Pos));
        if (!DeviceIoControl(hAudio, IOCTL_KS_GET_POSITION, NULL, 0, &Pos, sizeof(Pos), &BytesReturned, NULL))
        {
            break;
        }

        if (Pos.AvailableBytes >= BytesToWrite)
        {
            if (DeviceIoControl(hAudio, IOCTL_KS_WRITE_PCM, PcmData + TotalBytesSent, BytesToWrite, NULL, 0, &BytesReturned, NULL) &&
                BytesReturned > 0)
            {
                TotalBytesSent += BytesReturned;
                StallCount = 0;
                continue;
            }
        }

        if (++StallCount > 300)
        {
            break;
        }

        if (hEvent != NULL)
        {
            WaitForSingleObject(hEvent, 10);
        }
        else
        {
            Sleep(10);
        }
    }

    /* Tunggu sisa buffer di DMA selesai diputar sebelum stop */
    Sleep(200);

    State = AUD_STATE_STOPPED;
    DeviceIoControl(hAudio, IOCTL_KS_SET_STATE, &State, sizeof(State), NULL, 0, &BytesReturned, NULL);

    if (hEvent != NULL)
    {
        CloseHandle(hEvent);
    }
    CloseHandle(hAudio);
    RtlFreeHeap(hHeap, 0, FileBuf);
    return 0;
}

HWND
VEAPI
ExpInitProgman(VOID)
{
    WNDCLASSEXA wc;
    HWND hWnd;
    INT ScreenWidth;
    INT ScreenHeight;
    HANDLE hAudioThread;
    HINSTANCE hInstance = GetModuleHandleA(NULL);

    RtlZeroMemory(&wc, sizeof(WNDCLASSEXA));
    wc.cbSize        = sizeof(WNDCLASSEXA);
    wc.style         = CS_DBLCLKS;
    wc.lpfnWndProc   = ExpProgmanWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_DESKTOP + 1);
    wc.lpszClassName = PROGMAN_CLASS_NAME;

    if (!RegisterClassExA(&wc))
    {
        return NULL;
    }

    ScreenWidth  = GetSystemMetrics(SM_CXSCREEN);
    ScreenHeight = GetSystemMetrics(SM_CYSCREEN);

    hWnd = CreateWindowExA(
        WS_EX_TOOLWINDOW,
        PROGMAN_CLASS_NAME,
        "Program Manager",
        WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0,
        0,
        ScreenWidth,
        ScreenHeight,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (hWnd == NULL)
    {
        return NULL;
    }

    SetWindowPos(
        hWnd,
        HWND_BOTTOM,
        0,
        0,
        ScreenWidth,
        ScreenHeight,
        SWP_NOACTIVATE | SWP_SHOWWINDOW
    );

    UpdateWindow(hWnd);

    return hWnd;
}

/* EOF */