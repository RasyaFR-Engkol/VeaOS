/* VeaOS SPDX License ----------------------------------------------------
    SPDX-License-Identifier: GPL-2.0-only
    LICENSE     : GNU General Public License v2.0
    FILE        : time.c
    CREATOR     : RasyaFR-Engkol
    MAINTAINER  : VeaOS Team
    PURPOSE     : Part of KS used to handling system time and another related
                  to time system
----- Effective since 07-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
    * DATE          : 26-07-2026
    * AUTHOR        : Rasya Fadhillah R
    * REVISION      : Creating file veakrnl/ks/time.c
* --------------------------------------------------------------------- */

// EXTERN
VOID
VEAPI
KsiCheckTimerExpiration(
    IN ULONGLONG CurrentSystemTime
);

// Variable used to save System Time Data
ULONGLONG KsTickCount = 0;
ULONGLONG KsSystemTime = 0;
LIST_ENTRY KsTimerListHead;
KDPC KiTimerExpireDpc;
KSPIN_LOCK KsTimerListLock;
ULONGLONG KsInterruptTime = 0;

ULONGLONG
VEAPI
KsiAdvanceSystemTime(
    IN ULONG Increment
)
{
    // Tambahkan durasi tick ke waktu sistem absolut
    KsSystemTime += Increment;

    return KsSystemTime;
}

ULONGLONG
VEAPI
KsQuerySystemTime(VOID)
{
    ULONGLONG SystemTime;
    ULONG_PTR Flags;

    Flags = __ReadEFlags();
    __Stop();

    SystemTime = KsSystemTime;

    __WriteEFlags(Flags);
    return SystemTime;
}

ULONGLONG
VEAPI
KsQuerySystemTimeNs(VOID)
{
    ULONGLONG SystemTime;
    ULONG_PTR Flags;

    // Matikan interupsi sebentar agar pembacaan 64-bit di CPU 32-bit atomik
    Flags = __ReadEFlags();
    __Stop();

    SystemTime = KsSystemTime;

    __WriteEFlags(Flags);

    // Konversi dari unit 100-ns ke Nanosecond murni (x 100)
    return SystemTime * 100ULL;
}

ULONGLONG
VEAPI
KsQueryInterruptTime(VOID)
{
    ULONGLONG InterruptTime;
    ULONG_PTR Flags;

    Flags = __ReadEFlags();
    __Stop();

    InterruptTime = KsInterruptTime;

    __WriteEFlags(Flags);
    return InterruptTime;
}

VOID
VEAPI
KsWriteSystemTime(
    OUT PKSYSTEM_TIME SystemTime,
    IN ULONGLONG NewTime
)
{
    LONG High = (LONG)(NewTime >> 32);
    ULONG Low = (ULONG)(NewTime & 0xFFFFFFFFULL);

    /* Urutan wajib protokol lock-free NT: High1Time -> LowPart -> High2Time */
    SystemTime->High1Time = High;
    __asm__ __volatile__("" ::: "memory");
    SystemTime->LowPart = Low;
    __asm__ __volatile__("" ::: "memory");
    SystemTime->High2Time = High;
}

VOID
VEAPI
KsSetSystemTime(
    IN PLARGE_INTEGER NewTime,
    OUT PLARGE_INTEGER OldTime OPTIONAL
)
{
    LARGE_INTEGER LocalTime;
    TIME_FIELDS TimeFields;
    ULONG_PTR Flags;
    LONGLONG Bias;

    Flags = __ReadEFlags();
    __Stop();

    if (OldTime != NULL)
    {
        OldTime->QuadPart = (LONGLONG)KsSystemTime;
    }

    /* Perbarui waktu UTC absolut kernel & halaman SharedUserData */
    KsSystemTime = (ULONGLONG)NewTime->QuadPart;
    if (KiUserSharedData != NULL)
    {
        KsWriteSystemTime((PKSYSTEM_TIME)&KiUserSharedData->SystemTime, KsSystemTime);
    }

    /* Cek jika ada timer di KsTimerListHead yang jatuh tempo akibat perubahan jam */
    if (!IsListEmpty(&KsTimerListHead))
    {
        PKTIMER FirstTimer = CONTAINING_RECORD(KsTimerListHead.Flink, KTIMER, TimerListEntry);
        if (FirstTimer->DueTime.QuadPart <= KsSystemTime)
        {
            KsInsertQueueDpc(&KiTimerExpireDpc, NULL, NULL);
        }
    }

    __WriteEFlags(Flags);

    /* Konversi UTC -> Waktu Lokal dan simpan ke chip CMOS RTC agar tahan reboot */
    if (KiUserSharedData != NULL)
    {
        Bias = ((LONGLONG)KiUserSharedData->TimeZoneBias.High1Time << 32) |
               KiUserSharedData->TimeZoneBias.LowPart;
        LocalTime.QuadPart = NewTime->QuadPart - Bias;
        RtlTimeToTimeFields(&LocalTime, &TimeFields);
        HctSetRealTimeClock(&TimeFields);
    }
}

VOID
VEAPI
KsStallExecutionProcessor(
    IN ULONG Microseconds
)
{
    HctStallExecutionProcessor(Microseconds);
}

VOID
VEAFAST
KsUpdateSystemTime(
    IN PKTRAP_FRAME RegisterFrame,
    IN ULONG Increment,
    IN KIRQL Irql
)
{
    PKPCR CurrentPcr = KeGetPcr();
    ULONGLONG NewSystemTime;
    ULONGLONG NewInterruptTime;
    
    // Change system time now
    KsTickCount += Increment;
    KsInterruptTime += Increment;
    NewInterruptTime = KsInterruptTime;
    NewSystemTime = KsiAdvanceSystemTime(Increment);

    if (KiUserSharedData)
    {
        KsiWriteSharedSystemTime(&KiUserSharedData->InterruptTime, NewInterruptTime);
        KsiWriteSharedSystemTime(&KiUserSharedData->SystemTime, NewSystemTime);
        KsiWriteSharedSystemTime(&KiUserSharedData->TickCount, KsiTick.QuadPart);
        KiUserSharedData->TickCountLowDeprecated = KsiTick.LowPart;
    }

    if (!IsListEmpty(&KsTimerListHead))
    {
        PKTIMER FirstTimer = CONTAINING_RECORD(KsTimerListHead.Flink, KTIMER, TimerListEntry);
        if ((ULONGLONG)FirstTimer->DueTime.QuadPart <= NewInterruptTime)
        {
            KsInsertQueueDpc(&KiTimerExpireDpc, NULL, NULL);
        }
    }
}

VOID
VEAPI
KsiInitializeTimerList(VOID)
{
    // Initialize ListHead
    InitializeListHead(&KsTimerListHead);
    KsInitializeSpinlock(&KsTimerListLock);
}

VOID
VEAPI
KsInitializeTimer(
    OUT PKTIMER Timer
)
{
    // Zero-init supaya semua field, termasuk Active, dalam state bersih
    RtlZeroMemory(Timer, sizeof(KTIMER));
    InitializeListHead(&Timer->Header.WaitListHead);
    KsInitializeSpinlock((PKSPIN_LOCK)&Timer->Header.Lock);
    Timer->Header.Type = TimerSynchronizationObject;
    Timer->Active = FALSE;
}

/*
 * Insert Timer ke KsTimerListHead, posisi diurutkan ascending
 * berdasarkan DueTime. Dipanggil di dalam KsSetTimer dan
 * KsiCheckTimerExpiration (untuk re-arm periodic timer).
 * Caller wajib sudah di DISPATCH_LEVEL.
 */
static
VOID
VEAPI
KsiInsertTimerSorted(
    IN PKTIMER Timer
)
{
    PLIST_ENTRY Entry;
    PKTIMER ExistingTimer;

    // Cari posisi pertama yang DueTime-nya lebih besar dari Timer
    for (Entry = KsTimerListHead.Flink;
         Entry != &KsTimerListHead;
         Entry = Entry->Flink)
    {
        ExistingTimer = CONTAINING_RECORD(Entry, KTIMER, TimerListEntry);
        if (ExistingTimer->DueTime.QuadPart > Timer->DueTime.QuadPart)
        {
            break;
        }
    }

    // Sisipkan Timer sebelum Entry (atau di akhir kalau Entry == head)
    Timer->TimerListEntry.Flink = Entry;
    Timer->TimerListEntry.Blink = Entry->Blink;
    Entry->Blink->Flink = &Timer->TimerListEntry;
    Entry->Blink = &Timer->TimerListEntry;
}

BOOLEAN
VEAPI
KsSetTimer(
    IN OUT PKTIMER Timer,
    IN LARGE_INTEGER DueTime,
    IN LONG Period OPTIONAL,
    IN PKDPC Dpc OPTIONAL
)
{
    KIRQL OldIrql;
    BOOLEAN WasActive;
    ULONGLONG CurrentInterruptTime;

    KsAcquireSpinLock(&KsTimerListLock, &OldIrql);

    // Kalau timer sudah armed, cabut dulu dari list sebelum re-arm
    WasActive = Timer->Active;
    if (WasActive)
    {
        RemoveEntryList(&Timer->TimerListEntry);
    }

    // Konversi relative DueTime ke absolute
    CurrentInterruptTime = KsQueryInterruptTime();
    if (DueTime.QuadPart < 0)
    {
        Timer->DueTime.QuadPart = CurrentInterruptTime - DueTime.QuadPart;
    }
    else
    {
        Timer->DueTime.QuadPart = DueTime.QuadPart;
    }

    Timer->Period = Period;
    Timer->Dpc = Dpc;
    Timer->Header.SignalState = 0;
    Timer->Active = TRUE;

    KsiInsertTimerSorted(Timer);

    KsReleaseSpinLock(&KsTimerListLock, OldIrql);

    return WasActive;
}

BOOLEAN
VEAPI
KsCancelTimer(
    IN OUT PKTIMER Timer
)
{
    KIRQL OldIrql;
    BOOLEAN WasActive;

    KsAcquireSpinLock(&KsTimerListLock, &OldIrql);

    WasActive = Timer->Active;
    if (WasActive)
    {
        RemoveEntryList(&Timer->TimerListEntry);
        Timer->Active = FALSE;
    }

    KsReleaseSpinLock(&KsTimerListLock, OldIrql);

    return WasActive;
}

VOID
VEAPI
KsiCheckTimerExpiration(
    IN ULONGLONG CurrentSystemTime
)
{
    PLIST_ENTRY Entry;
    PKTIMER Timer;
    KIRQL TimerListIrql;
    KIRQL DispatcherIrql;

    KsAcquireSpinLock(&KsTimerListLock, &TimerListIrql);

    while (!IsListEmpty(&KsTimerListHead))
    {
        Entry = KsTimerListHead.Flink;
        Timer = CONTAINING_RECORD(Entry, KTIMER, TimerListEntry);

        // Timer pertama belum due, berarti sisanya juga belum (sorted)
        if (Timer->DueTime.QuadPart > CurrentSystemTime)
        {
            break;
        }

        RemoveEntryList(&Timer->TimerListEntry);
        Timer->Active = FALSE;

        DispatcherIrql = KsAcquireDispatcherLock();
        Timer->Header.SignalState = 1;
        if (!IsListEmpty(&Timer->Header.WaitListHead))
            KsWaitTest(&Timer->Header);
        KsReleaseDispatcherLock(DispatcherIrql);

        // Queue DPC-nya kalau ada, biar diproses di luar interrupt context
        if (Timer->Dpc != NULL)
        {
            KsInsertQueueDpc(Timer->Dpc, NULL, NULL);
        }

        // Re-arm otomatis kalau periodic timer
        if (Timer->Period > 0)
        {
            Timer->DueTime.QuadPart = CurrentSystemTime + ((ULONGLONG)Timer->Period * 10000ULL);
            Timer->Active = TRUE;
            KsiInsertTimerSorted(Timer);
        }
    }

    KsReleaseSpinLock(&KsTimerListLock, TimerListIrql);
}

VOID
VEAPI
KsiTimerExpirationDpcRoutine(
    IN PKDPC Dpc,
    IN PVOID DeferredContext,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
)
{
    ULONGLONG CurrentInterruptTime = KsQueryInterruptTime();

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(DeferredContext);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    KsiCheckTimerExpiration(CurrentInterruptTime);
}

/* EOF */