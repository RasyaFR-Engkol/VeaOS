/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : timer.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veamm_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file timer.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _MM_TIMER_SLOT {
    BOOL           InUse;
    volatile BOOL  Cancelled;
    UINT           TimerId;
    UINT           Delay;
    UINT           Resolution;
    UINT           Flags;
    LPTIMECALLBACK Callback;
    DWORD_PTR      UserData;
    HANDLE         ThreadHandle;
} MM_TIMER_SLOT, *PMM_TIMER_SLOT;

static MM_TIMER_SLOT gTimerSlots[MM_MAX_TIMERS];
static LONG          gTimerLock = 0;
static UINT          gNextTimerId = 1;
static UINT          gCurrentPeriod = 0;
static UINT          gPeriodRefCount[32];

/* PRIVATE ****************************************************************/

static VOID
MmpAcquireLock(
    VOID
)
{
    while (__InterlockedCompareExchange(&gTimerLock, 1, 0) != 0)
    {
        Sleep(0);
    }
}

static VOID
MmpReleaseLock(
    VOID
)
{
    _InterlockedExchange(&gTimerLock, 0);
}

static DWORD
WINAPI
MmpTimerWorkerThread(
    IN PVOID Parameter
)
{
    PMM_TIMER_SLOT Slot = (PMM_TIMER_SLOT)Parameter;
    BOOL IsPeriodic = ((Slot->Flags & TIME_PERIODIC) != 0);
    UINT CallbackType = (Slot->Flags & 0x0030);
    DWORD NextTarget = timeGetTime() + Slot->Delay;

    for (;;)
    {
        if (Slot->Cancelled)
        {
            break;
        }

        DWORD Now = timeGetTime();
        LONG Remaining = (LONG)(NextTarget - Now);
        if (Remaining > 0)
        {
            Sleep((DWORD)Remaining);
            continue;
        }

        if (Slot->Cancelled)
        {
            break;
        }

        /* Eksekusi callback sesuai mode */
        if (CallbackType == TIME_CALLBACK_EVENT_SET)
        {
            if (Slot->Callback != NULL)
            {
                SetEvent((HANDLE)Slot->Callback);
            }
        }
        else if (CallbackType == TIME_CALLBACK_EVENT_PULSE)
        {
            if (Slot->Callback != NULL)
            {
                PulseEvent((HANDLE)Slot->Callback);
            }
        }
        else
        {
            if (Slot->Callback != NULL)
            {
                Slot->Callback(Slot->TimerId, 0, Slot->UserData, 0, 0);
            }
        }

        if (!IsPeriodic)
        {
            break;
        }

        NextTarget += Slot->Delay;

        /* Cegah spiral kalau sistem sempat lag terlalu lama */
        Now = timeGetTime();
        if ((LONG)(Now - NextTarget) > (LONG)Slot->Delay)
        {
            NextTarget = Now + Slot->Delay;
        }
    }

    MmpAcquireLock();
    if (!IsPeriodic || Slot->Cancelled)
    {
        if (Slot->ThreadHandle != NULL)
        {
            CloseHandle(Slot->ThreadHandle);
            Slot->ThreadHandle = NULL;
        }
        Slot->InUse = FALSE;
    }
    MmpReleaseLock();

    return 0;
}

/* PUBLIC *****************************************************************/

MMRESULT
WINAPI
timeGetDevCaps(
    OUT LPTIMECAPS ptc,
    IN  UINT       cbtc
)
{
    if (!ptc || cbtc < sizeof(TIMECAPS))
    {
        return TIMERR_STRUCT;
    }

    ptc->wPeriodMin = MM_TIMER_MIN_PERIOD;
    ptc->wPeriodMax = MM_TIMER_MAX_PERIOD;
    return TIMERR_NOERROR;
}

MMRESULT
WINAPI
timeBeginPeriod(
    IN UINT uPeriod
)
{
    if (uPeriod < MM_TIMER_MIN_PERIOD || uPeriod > MM_TIMER_MAX_PERIOD)
    {
        return TIMERR_NOCANDO;
    }

    MmpAcquireLock();
    if (uPeriod < 32)
    {
        gPeriodRefCount[uPeriod]++;
        if (gCurrentPeriod == 0 || uPeriod < gCurrentPeriod)
        {
            gCurrentPeriod = uPeriod;
            /* TODO: Sambungkan ke VzSetTimerResolution(uPeriod * 10000, TRUE, ...) jika syscall sudah ada */
        }
    }
    MmpReleaseLock();

    return TIMERR_NOERROR;
}

MMRESULT
WINAPI
timeEndPeriod(
    IN UINT uPeriod
)
{
    if (uPeriod < MM_TIMER_MIN_PERIOD || uPeriod > MM_TIMER_MAX_PERIOD)
    {
        return TIMERR_NOCANDO;
    }

    MmpAcquireLock();
    if (uPeriod < 32)
    {
        if (gPeriodRefCount[uPeriod] == 0)
        {
            MmpReleaseLock();
            return TIMERR_NOCANDO;
        }

        gPeriodRefCount[uPeriod]--;

        /* Cari resolusi terkecil yang masih aktif */
        UINT NewMin = 0;
        for (UINT i = 1; i < 32; i++)
        {
            if (gPeriodRefCount[i] > 0)
            {
                NewMin = i;
                break;
            }
        }
        gCurrentPeriod = NewMin;
    }
    MmpReleaseLock();

    return TIMERR_NOERROR;
}

DWORD
WINAPI
timeGetTime(
    VOID
)
{
    return GetTickCount();
}

MMRESULT
WINAPI
timeSetEvent(
    IN UINT           uDelay,
    IN UINT           uResolution,
    IN LPTIMECALLBACK lpTimeProc,
    IN DWORD_PTR      dwUser,
    IN UINT           fuEvent
)
{
    if (uDelay < MM_TIMER_MIN_PERIOD || uDelay > MM_TIMER_MAX_PERIOD || !lpTimeProc)
    {
        return 0;
    }

    MmpAcquireLock();

    PMM_TIMER_SLOT FreeSlot = NULL;
    for (UINT i = 0; i < MM_MAX_TIMERS; i++)
    {
        if (!gTimerSlots[i].InUse)
        {
            FreeSlot = &gTimerSlots[i];
            break;
        }
    }

    if (!FreeSlot)
    {
        MmpReleaseLock();
        return 0;
    }

    UINT AssignedId = gNextTimerId++;
    if (AssignedId == 0)
    {
        AssignedId = gNextTimerId++;
    }

    FreeSlot->InUse        = TRUE;
    FreeSlot->Cancelled    = FALSE;
    FreeSlot->TimerId      = AssignedId;
    FreeSlot->Delay        = uDelay;
    FreeSlot->Resolution   = uResolution;
    FreeSlot->Flags        = fuEvent;
    FreeSlot->Callback     = lpTimeProc;
    FreeSlot->UserData     = dwUser;
    FreeSlot->ThreadHandle = NULL;

    DWORD ThreadId = 0;
    HANDLE hThread = CreateThread(NULL, 0, MmpTimerWorkerThread, FreeSlot, 0, &ThreadId);
    if (!hThread)
    {
        FreeSlot->InUse = FALSE;
        MmpReleaseLock();
        return 0;
    }

    FreeSlot->ThreadHandle = hThread;
    MmpReleaseLock();

    return AssignedId;
}

MMRESULT
WINAPI
timeKillEvent(
    IN UINT uTimerID
)
{
    if (uTimerID == 0)
    {
        return TIMERR_NOCANDO;
    }

    HANDLE ThreadToWait = NULL;
    BOOL SyncKill = FALSE;

    MmpAcquireLock();
    for (UINT i = 0; i < MM_MAX_TIMERS; i++)
    {
        if (gTimerSlots[i].InUse && gTimerSlots[i].TimerId == uTimerID)
        {
            gTimerSlots[i].Cancelled = TRUE;
            SyncKill = ((gTimerSlots[i].Flags & TIME_KILL_SYNCHRONOUS) != 0);
            if (SyncKill)
            {
                ThreadToWait = gTimerSlots[i].ThreadHandle;
            }
            MmpReleaseLock();

            if (SyncKill && ThreadToWait != NULL)
            {
                WaitForSingleObject(ThreadToWait, INFINITE);
            }
            return TIMERR_NOERROR;
        }
    }
    MmpReleaseLock();

    return TIMERR_NOCANDO;
}

/* EOF */