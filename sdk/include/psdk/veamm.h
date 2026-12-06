#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <winuser.h>

typedef UINT MMRESULT;
typedef UINT *LPUINT;

/* Return codes */
#define TIMERR_BASE        96
#define TIMERR_NOERROR     0
#define TIMERR_NOCANDO     (TIMERR_BASE + 1)
#define TIMERR_STRUCT      (TIMERR_BASE + 33)

/* timeSetEvent flags */
#define TIME_ONESHOT                0x0000
#define TIME_PERIODIC               0x0001
#define TIME_CALLBACK_FUNCTION      0x0000
#define TIME_CALLBACK_EVENT_SET     0x0010
#define TIME_CALLBACK_EVENT_PULSE   0x0020
#define TIME_KILL_SYNCHRONOUS       0x0100

typedef struct _TIMECAPS {
    UINT wPeriodMin;
    UINT wPeriodMax;
} TIMECAPS, *PTIMECAPS, *LPTIMECAPS;

typedef VOID (CALLBACK *LPTIMECALLBACK)(
    UINT      uTimerID,
    UINT      uMsg,
    DWORD_PTR dwUser,
    DWORD_PTR dw1,
    DWORD_PTR dw2
);

DEFINE_HANDLE(HWAVEOUT);
typedef HWAVEOUT *LPHWAVEOUT;

#define WAVE_MAPPER             ((UINT)-1)

#define MMSYSERR_NOERROR        0
#define MMSYSERR_ERROR          1
#define MMSYSERR_BADDEVICEID    2
#define MMSYSERR_ALLOCATED      4
#define MMSYSERR_INVALHANDLE    5
#define MMSYSERR_NODRIVER       6
#define MMSYSERR_NOMEM          7
#define MMSYSERR_NOTSUPPORTED   8
#define MMSYSERR_INVALPARAM     11

#define WAVERR_BASE             32
#define WAVERR_BADFORMAT        (WAVERR_BASE + 0)
#define WAVERR_STILLPLAYING     (WAVERR_BASE + 1)
#define WAVERR_UNPREPARED       (WAVERR_BASE + 2)

/* Callback Flags (fdwOpen) */
#define CALLBACK_TYPEMASK       0x00070000l
#define CALLBACK_NULL           0x00000000l
#define CALLBACK_WINDOW         0x00010000l
#define CALLBACK_TASK           0x00020000l
#define CALLBACK_FUNCTION       0x00030000l
#define CALLBACK_THREAD         CALLBACK_TASK
#define CALLBACK_EVENT          0x00050000l

/* WaveOut Messages */
#define MM_WOM_OPEN             0x3BB
#define MM_WOM_CLOSE            0x3BC
#define MM_WOM_DONE             0x3BD
#define WOM_OPEN                MM_WOM_OPEN
#define WOM_CLOSE               MM_WOM_CLOSE
#define WOM_DONE                MM_WOM_DONE

/* WAVEHDR dwFlags */
#define WHDR_DONE               0x00000001
#define WHDR_PREPARED           0x00000002
#define WHDR_BEGINLOOP          0x00000004
#define WHDR_ENDLOOP            0x00000008
#define WHDR_INQUEUE            0x00000010

/* Supported Formats */
#define WAVE_FORMAT_PCM         1
#define WAVE_FORMAT_4S16        0x00000800

/* PlaySound flags */
#define SND_SYNC                0x00000000
#define SND_ASYNC               0x00000001
#define SND_NODEFAULT            0x00000002
#define SND_MEMORY              0x00000004
#define SND_LOOP                0x00000008
#define SND_NOSTOP              0x00000010
#define SND_PURGE               0x00000040
#define SND_APPLICATION         0x00000080
#define SND_NOWAIT              0x00002000
#define SND_ALIAS               0x00010000
#define SND_FILENAME            0x00020000
#define SND_RESOURCE            0x00040004
#define SND_SENTRY              0x00080000
#define SND_RING                0x00100000
#define SND_SYSTEM              0x00200000

#pragma pack(push, 1)
typedef struct _WAVEFORMATEX {
    WORD  wFormatTag;
    WORD  nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD  nBlockAlign;
    WORD  wBitsPerSample;
    WORD  cbSize;
} WAVEFORMATEX, *PWAVEFORMATEX, *LPWAVEFORMATEX;
typedef const WAVEFORMATEX *LPCWAVEFORMATEX;
#pragma pack(pop)

typedef struct _WAVEHDR {
    PSTR              lpData;
    DWORD              dwBufferLength;
    DWORD              dwBytesRecorded;
    DWORD_PTR          dwUser;
    DWORD              dwFlags;
    DWORD              dwLoops;
    struct _WAVEHDR   *lpNext;
    DWORD_PTR          reserved;
} WAVEHDR, *PWAVEHDR, *LPWAVEHDR;

typedef struct _WAVEOUTCAPSA {
    WORD      wMid;
    WORD      wPid;
    UINT      vDriverVersion;
    CHAR      szPname[32];
    DWORD     dwFormats;
    WORD      wChannels;
    WORD      wReserved1;
    DWORD     dwSupport;
} WAVEOUTCAPSA, *PWAVEOUTCAPSA, *LPWAVEOUTCAPSA;

#define MM_TIMER_MIN_PERIOD     1
#define MM_TIMER_MAX_PERIOD     1000000
#define MM_MAX_TIMERS           16

MMRESULT WINAPI timeGetDevCaps(LPTIMECAPS ptc, UINT cbtc);
MMRESULT WINAPI timeBeginPeriod(UINT uPeriod);
MMRESULT WINAPI timeEndPeriod(UINT uPeriod);
DWORD    WINAPI timeGetTime(VOID);

MMRESULT WINAPI timeSetEvent(
    UINT           uDelay,
    UINT           uResolution,
    LPTIMECALLBACK lpTimeProc,
    DWORD_PTR      dwUser,
    UINT           fuEvent
);
MMRESULT WINAPI timeKillEvent(UINT uTimerID);

UINT     WINAPI waveOutGetNumDevs(VOID);
MMRESULT WINAPI waveOutGetDevCapsA(UINT_PTR uDeviceID, LPWAVEOUTCAPSA pwoc, UINT cbwoc);
MMRESULT WINAPI waveOutOpen(LPHWAVEOUT phwo, UINT uDeviceID, LPCWAVEFORMATEX pwfx,
                            DWORD_PTR dwCallback, DWORD_PTR dwInstance, DWORD fdwOpen);
MMRESULT WINAPI waveOutClose(HWAVEOUT hwo);
MMRESULT WINAPI waveOutPrepareHeader(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh);
MMRESULT WINAPI waveOutUnprepareHeader(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh);
MMRESULT WINAPI waveOutWrite(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh);
MMRESULT WINAPI waveOutPause(HWAVEOUT hwo);
MMRESULT WINAPI waveOutRestart(HWAVEOUT hwo);
MMRESULT WINAPI waveOutReset(HWAVEOUT hwo);
MMRESULT WINAPI waveOutGetVolume(HWAVEOUT hwo, PDWORD pdwVolume);
MMRESULT WINAPI waveOutSetVolume(HWAVEOUT hwo, DWORD dwVolume);

BOOL WINAPI PlaySoundA(PSTR pszSound, HMODULE hmod, DWORD fdwSound);

#ifdef __cplusplus
}
#endif

