/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : wait.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Wait Purpose
 ----- Effective since 09-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-09-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file wait.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

typedef struct _KSI_WAIT_TIMER_CTX {
    PKTHREAD         Thread;
    volatile BOOLEAN Expired;
} KSI_WAIT_TIMER_CTX, *PKSI_WAIT_TIMER_CTX;

#define KsiIsNotificationObject(Header) \
    ((Header)->Type == EventNotificationObject || \
     (Header)->Type == ProcessObject || \
     (Header)->Type == ThreadObject)

static VOID
KsiRemoveThreadWaitBlocks(
    IN PKTHREAD Thread
)
{
    ULONG Index;
    PKWAIT_BLOCK WaitBlock;

    for (Index = 0; Index < THREAD_WAIT_OBJECTS; Index++)
    {
        WaitBlock = &Thread->WaitBlock[Index];

        if (WaitBlock->Object != NULL)
        {
        RemoveEntryList(&WaitBlock->WaitListEntry);
        InitializeListHead(&WaitBlock->WaitListEntry);
        WaitBlock->Object = NULL;
        }
    }

    Thread->WaitBlockList = NULL;
}

static BOOLEAN
KsiAreObjectsSignaled(
    IN ULONG ObjectCount,
    IN PVOID *Objects,
    IN KWAIT_TYPE WaitType,
    OUT PULONG SignaledIndex
)
{
    ULONG Index;
    PDISPATCHER_HEADER Header;

    if (WaitType == WaitAny)
    {
        for (Index = 0; Index < ObjectCount; Index++)
        {
        Header = (PDISPATCHER_HEADER)Objects[Index];
        if (Header != NULL && Header->SignalState > 0)
        {
            *SignaledIndex = Index;
            return TRUE;
        }
        }

        return FALSE;
    }

    for (Index = 0; Index < ObjectCount; Index++)
    {
        Header = (PDISPATCHER_HEADER)Objects[Index];
        if (Header == NULL || Header->SignalState <= 0)
        return FALSE;
    }

    *SignaledIndex = 0;
    return TRUE;
}

static VOID
KsiConsumeObjectSignals(
    IN ULONG ObjectCount,
    IN PVOID *Objects,
    IN KWAIT_TYPE WaitType,
    IN ULONG SignaledIndex
)
{
    ULONG Index;
    PDISPATCHER_HEADER Header;

    if (WaitType == WaitAny)
    {
        Header = (PDISPATCHER_HEADER)Objects[SignaledIndex];
        if (!KsiIsNotificationObject(Header))
        {
            Header->SignalState--;
        }
        return;
    }

    for (Index = 0; Index < ObjectCount; Index++)
    {
        Header = (PDISPATCHER_HEADER)Objects[Index];
        if (!KsiIsNotificationObject(Header))
        {
            Header->SignalState--;
        }
    }
}

static VOID
KsiAssignMutantOwner(
    IN PKTHREAD Thread,
    IN PDISPATCHER_HEADER Header
)
{
    PKMUTANT Mutant;

    if (Header->Type != MutantObject)
        return;

    Mutant = (PKMUTANT)Header;
    Mutant->OwnerThread = Thread;
    InsertTailList(&Thread->MutantListHead, &Mutant->MutantListEntry);
}

static BOOLEAN
KsiThreadWaitIsSatisfied(
    IN PKTHREAD Thread,
    IN PDISPATCHER_HEADER SignaledObject,
    OUT PULONG SignaledIndex
)
{
    ULONG Index;
    PKWAIT_BLOCK WaitBlock;
    PDISPATCHER_HEADER Header;

    if (Thread->WaitType == (UCHAR)WaitAny)
    {
        for (Index = 0; Index < THREAD_WAIT_OBJECTS; Index++)
        {
            WaitBlock = &Thread->WaitBlock[Index];
            if (WaitBlock->Object == (PVOID)SignaledObject)
            {
                *SignaledIndex = Index;
                return TRUE;
            }
        }

        return FALSE;
    }

    for (Index = 0; Index < THREAD_WAIT_OBJECTS; Index++)
    {
        WaitBlock = &Thread->WaitBlock[Index];
        if (WaitBlock->Object == NULL)
            break;

        Header = (PDISPATCHER_HEADER)WaitBlock->Object;
        if (Header->SignalState <= 0)
            return FALSE;
    }

    if (Index == 0)
        return FALSE;

    *SignaledIndex = 0;
    return TRUE;
}

static VOID
KsiSatisfyThreadWait(
    IN PKTHREAD Thread,
    IN ULONG SignaledIndex
)
{
    ULONG Index;
    ULONG ObjectCount;
    PVOID Objects[THREAD_WAIT_OBJECTS];
    PKWAIT_BLOCK WaitBlock;

    ObjectCount = 0;
    for (Index = 0; Index < THREAD_WAIT_OBJECTS; Index++)
    {
        WaitBlock = &Thread->WaitBlock[Index];
        if (WaitBlock->Object == NULL)
            break;

        Objects[ObjectCount++] = WaitBlock->Object;
    }

    KsiConsumeObjectSignals(
        ObjectCount,
        Objects,
        (KWAIT_TYPE)Thread->WaitType,
        SignaledIndex
    );

    for (Index = 0; Index < ObjectCount; Index++)
        KsiAssignMutantOwner(Thread, (PDISPATCHER_HEADER)Objects[Index]);

    Thread->WaitStatus = STATUS_SUCCESS;
    Thread->WaitBlock[SignaledIndex].WaitKey = (USHORT)SignaledIndex;
    KsiRemoveThreadWaitBlocks(Thread);
    PtWakeThread(Thread);
}

static VOID
VEAPI
KsiWaitTimeoutDpcRoutine(
    IN PKDPC Dpc,
    IN PVOID DeferredContext,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
)
{
    PKSI_WAIT_TIMER_CTX TimerCtx = (PKSI_WAIT_TIMER_CTX)DeferredContext;
    PKTHREAD Thread;
    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    if (!TimerCtx)
    {
        return;
    }

    Thread = TimerCtx->Thread;
    if (!Thread)
    {
        __MemoryBarrier();
        TimerCtx->Expired = TRUE;
        return;
    }

    OldIrql = KsAcquireDispatcherLock();

    if (Thread->State == Waiting &&
        Thread->WaitStatus == STATUS_PENDING)
    {
        KsiRemoveThreadWaitBlocks(Thread);
        Thread->WaitStatus = STATUS_TIMEOUT;
        PtWakeThread(Thread);
    }

    KsReleaseDispatcherLock(OldIrql);

    __MemoryBarrier();
    TimerCtx->Expired = TRUE;
}

static BOOLEAN
KsiIsSingleObjectSignaled(
    IN PKTHREAD Thread,
    IN PDISPATCHER_HEADER Header
)
{
    if (Header->Type == MutantObject)
    {
        PKMUTANT Mutant = (PKMUTANT)Header;
        return (Header->SignalState > 0 || Mutant->OwnerThread == Thread);
    }

    return (Header->SignalState > 0);
}

static VOID
KsiSatisfySingleObject(
    IN PKTHREAD Thread,
    IN PDISPATCHER_HEADER Header
)
{
    if (Header->Type == MutantObject)
    {
        PKMUTANT Mutant = (PKMUTANT)Header;
        Header->SignalState--;
        if (Header->SignalState == 0)
        {
            Mutant->OwnerThread = Thread;
            InsertTailList(&Thread->MutantListHead, &Mutant->MutantListEntry);
        }
        return;
    }

    if (!KsiIsNotificationObject(Header))
    {
        Header->SignalState--;
    }
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
KsWaitTest(
    IN PDISPATCHER_HEADER SignaledObject
)
{
    PLIST_ENTRY Entry;
    PLIST_ENTRY NextEntry;
    PKWAIT_BLOCK WaitBlock;
    PKTHREAD Thread;
    ULONG SignaledIndex;
    BOOLEAN NotificationObject;

    if (SignaledObject == NULL)
        return;

    NotificationObject = KsiIsNotificationObject(SignaledObject);
    Entry = SignaledObject->WaitListHead.Flink;

    while (Entry != &SignaledObject->WaitListHead)
    {
        NextEntry = Entry->Flink;
        WaitBlock = CONTAINING_RECORD(Entry, KWAIT_BLOCK, WaitListEntry);
        Thread = WaitBlock->Thread;

        if (Thread != NULL &&
            Thread->State == Waiting &&
            KsiThreadWaitIsSatisfied(Thread, SignaledObject, &SignaledIndex))
        {
            KsiSatisfyThreadWait(Thread, SignaledIndex);

            if (!NotificationObject && SignaledObject->SignalState <= 0)
                break;
        }

        Entry = NextEntry;
    }
}

VEASTATUS
VEAPI
KsWaitForSingleObject2(
    IN PVOID Object,
    IN KWAIT_REASON WaitReason,
    IN KPROCESSOR_MODE WaitMode,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
)
{
    PKTHREAD CurrentThread;
    PDISPATCHER_HEADER Header;
    PKWAIT_BLOCK WaitBlock;
    KSI_WAIT_TIMER_CTX TimerCtx;
    BOOLEAN TimerArmed = FALSE;
    BOOLEAN IsZeroTimeout = FALSE;
    KIRQL OldIrql;
    KIRQL WaitIrql;
    VEASTATUS WaitStatus;

    UNREFERENCED_PARAMETER(WaitReason);

    if (Object == NULL)
    {
        return STATUS_INVALID_PARAMETER;
    }

    CurrentThread = PtGetCurrentThread();
    if (CurrentThread == NULL)
    {
        return STATUS_INVALID_PARAMETER;
    }

    Header = (PDISPATCHER_HEADER)Object;
    WaitIrql = KeGetCurrentIrql();

    if (Timeout != NULL)
    {
        if (Timeout->QuadPart == 0)
        {
            IsZeroTimeout = TRUE;
        }
        else
        {
            /* Pasang timer di luar DispatcherLock untuk mencegah lock inversion */
            TimerCtx.Thread = CurrentThread;
            TimerCtx.Expired = FALSE;
            KsInitializeDpc(&CurrentThread->TimerDpc, KsiWaitTimeoutDpcRoutine, &TimerCtx);
            KsSetTimer(&CurrentThread->Timer, *Timeout, 0, &CurrentThread->TimerDpc);
            TimerArmed = TRUE;
        }
    }

    if (CurrentThread->WaitNext)
    {
        OldIrql = CurrentThread->WaitIrql;
        WaitIrql = OldIrql;
        CurrentThread->WaitNext = FALSE;
        CurrentThread->WaitIrql = PASSIVE_LEVEL;
    }
    else
    {
        OldIrql = KsAcquireDispatcherLock();
    }

    for (;;)
    {
        /* 1. Fast path: objek sudah signaled (atau mutant milik thread ini) */
        if (KsiIsSingleObjectSignaled(CurrentThread, Header))
        {
            KsiSatisfySingleObject(CurrentThread, Header);
            KsReleaseDispatcherLock(OldIrql);
            WaitStatus = STATUS_SUCCESS;
            goto CleanupTimer;
        }

        /* 2. Non-blocking poll (Timeout == 0) langsung return tanpa tidur */
        if (IsZeroTimeout)
        {
            KsReleaseDispatcherLock(OldIrql);
            WaitStatus = STATUS_TIMEOUT;
            goto CleanupTimer;
        }

        /* 3. Timer keburu expired sebelum thread sempat tidur */
        if (TimerArmed && TimerCtx.Expired)
        {
            KsReleaseDispatcherLock(OldIrql);
            WaitStatus = STATUS_TIMEOUT;
            goto CleanupTimer;
        }

        /* 4. Cek pending User APC jika wait bersifat Alertable di UserMode */
        if (Alertable && WaitMode == UserMode && CurrentThread->ApcState.UserApcPending)
        {
            KsReleaseDispatcherLock(OldIrql);
            WaitStatus = STATUS_USER_APC;
            goto CleanupTimer;
        }

        /* 5. Daftarkan WaitBlock[0] ke WaitListHead objek dan tidurkan thread */
        WaitBlock = &CurrentThread->WaitBlock[0];
        InitializeListHead(&WaitBlock->WaitListEntry);
        WaitBlock->Thread = CurrentThread;
        WaitBlock->Object = Object;
        WaitBlock->WaitResult = NULL;
        WaitBlock->WaitType = (UCHAR)WaitAny;
        InsertTailList(&Header->WaitListHead, &WaitBlock->WaitListEntry);

        CurrentThread->WaitBlockList = WaitBlock;
        CurrentThread->WaitType = (UCHAR)WaitAny;
        CurrentThread->WaitMode = WaitMode;
        CurrentThread->Alertable = Alertable;
        CurrentThread->WaitStatus = STATUS_PENDING;
        CurrentThread->WaitIrql = OldIrql;
        CurrentThread->State = Waiting;

        PtSwapThread(CurrentThread, KeGetCurrentPrcb());

        WaitStatus = (VEASTATUS)CurrentThread->WaitStatus;

        OldIrql = KsAcquireDispatcherLock();
        KsiRemoveThreadWaitBlocks(CurrentThread);

        /* Jika terbangun karena Kernel APC, ulangi loop sambil tetap memakai timer aktif */
        if (WaitStatus == STATUS_KERNEL_APC)
        {
            KsReleaseDispatcherLock(OldIrql);
            OldIrql = KsAcquireDispatcherLock();
            continue;
        }

        KsReleaseDispatcherLock(OldIrql);
        break;
    }

CleanupTimer:
    if (TimerArmed)
    {
        if (!KsCancelTimer(&CurrentThread->Timer))
        {
            /* Timer DPC may still be using TimerCtx on this stack. */
            while (!TimerCtx.Expired)
            {
                __YieldProcessor();
            }
            __MemoryBarrier();
        }
    }

    if (KeGetCurrentIrql() > WaitIrql)
    {
        KeLowerIrql(WaitIrql);
    }
    else if (KeGetCurrentIrql() < WaitIrql)
    {
        KeRaiseIrql(WaitIrql);
    }

    return WaitStatus;
}

VEASTATUS
VEAPI
KsWaitForSingleObject(
    IN PVOID Object
)
{
    return KsWaitForSingleObject2(
        Object,
        WrExecutive,
        KernelMode,
        FALSE,
        NULL
    );
}

VOID
VEAPI
KsSignalDispatcherObject(
    IN PDISPATCHER_HEADER Object
)
{
    KIRQL OldIrql;

    if (Object == NULL)
    {
        return;
    }

    OldIrql = KsAcquireDispatcherLock();
    if (Object->SignalState == 0)
    {
        Object->SignalState = 1;
        if (!IsListEmpty(&Object->WaitListHead))
        {
            KsWaitTest(Object);
        }
    }
    KsReleaseDispatcherLock(OldIrql);
}

static VEASTATUS
KsiReferenceWaitObjectByHandle(
    IN HANDLE Handle,
    IN KPROCESSOR_MODE AccessMode,
    OUT PVOID *Object
)
{
    POBJECT_TYPE WaitableTypes[] = {
        UlEventObjectType,
        PtEprocessType,
        PtEthreadType
    };
    VEASTATUS Status = STATUS_OBJECT_TYPE_MISMATCH;
    VEASTATUS LastStatus = Status;
    ULONG TypeCount = sizeof(WaitableTypes) / sizeof(WaitableTypes[0]);

    for (ULONG Index = 0; Index < TypeCount; Index++)
    {
        if (WaitableTypes[Index] == NULL)
        {
            continue;
        }

        Status = ObReferenceObjectByHandle(
            Handle,
            VEA_SYNCHRONIZE,
            WaitableTypes[Index],
            AccessMode,
            Object
        );
        if (VEA_SUCCESS(Status))
        {
            return Status;
        }
        if (Status != STATUS_OBJECT_TYPE_MISMATCH)
        {
            LastStatus = Status;
        }
    }

    return LastStatus;
}

VEASTATUS
VEAPI
VeaWaitForSingleObject(
    IN HANDLE Handle,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
)
{
    PVOID WaitObject = NULL;
    VEASTATUS Status;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    LARGE_INTEGER LocalTimeout;
    PLARGE_INTEGER CapturedTimeout = NULL;

    if (Timeout != NULL)
    {
        if (PreviousMode == UserMode)
        {
            if ((ULONG_PTR)Timeout >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
                ((ULONG_PTR)Timeout + sizeof(LARGE_INTEGER)) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
            {
                return STATUS_ACCESS_VIOLATION;
            }

            _VEA_TRY
            {
                LocalTimeout = *Timeout;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;

            CapturedTimeout = &LocalTimeout;
        }
        else
        {
            CapturedTimeout = Timeout;
        }
    }

    Status = KsiReferenceWaitObjectByHandle(
        Handle,
        PreviousMode,
        &WaitObject
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = KsWaitForSingleObject2(
        WaitObject,
        WrExecutive,
        PreviousMode,
        Alertable,
        CapturedTimeout
    );

    ObDereferenceObject(WaitObject);
    return Status;
}

VEASTATUS
VEAPI
VeaWaitForMultipleObjects(
    IN ULONG ObjectCount,
    IN PHANDLE Handles,
    IN KWAIT_TYPE WaitType,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
)
{
    HANDLE LocalHandles[THREAD_WAIT_OBJECTS];
    PVOID WaitObjects[THREAD_WAIT_OBJECTS] = { NULL };
    ULONG Index;
    VEASTATUS Status;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    LARGE_INTEGER LocalTimeout;
    PLARGE_INTEGER CapturedTimeout = NULL;

    if (ObjectCount == 0 || ObjectCount > THREAD_WAIT_OBJECTS ||
        Handles == NULL || (WaitType != WaitAny && WaitType != WaitAll))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (PreviousMode == UserMode)
    {
        ULONG_PTR HandlesAddress = (ULONG_PTR)Handles;
        ULONG_PTR HandlesSize = ObjectCount * sizeof(HANDLE);

        if (HandlesAddress >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            (HandlesAddress + HandlesSize) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        _VEA_TRY
        {
            RtlCopyMemory(LocalHandles, Handles, HandlesSize);
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        RtlCopyMemory(LocalHandles, Handles, ObjectCount * sizeof(HANDLE));
    }

    if (Timeout != NULL)
    {
        if (PreviousMode == UserMode)
        {
            if ((ULONG_PTR)Timeout >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
                ((ULONG_PTR)Timeout + sizeof(LARGE_INTEGER)) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
            {
                return STATUS_ACCESS_VIOLATION;
            }

            _VEA_TRY
            {
                LocalTimeout = *Timeout;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;

            CapturedTimeout = &LocalTimeout;
        }
        else
        {
            CapturedTimeout = Timeout;
        }
    }

    for (Index = 0; Index < ObjectCount; Index++)
    {
        Status = KsiReferenceWaitObjectByHandle(
            LocalHandles[Index],
            PreviousMode,
            &WaitObjects[Index]
        );
        if (!VEA_SUCCESS(Status))
        {
            while (Index > 0)
            {
                ObDereferenceObject(WaitObjects[--Index]);
            }
            return Status;
        }
    }

    Status = KsWaitForMultipleObjects(
        ObjectCount,
        WaitObjects,
        WaitType,
        PreviousMode,
        Alertable,
        CapturedTimeout
    );

    for (Index = 0; Index < ObjectCount; Index++)
    {
        ObDereferenceObject(WaitObjects[Index]);
    }

    return Status;
}

VEASTATUS
VEAPI
KsWaitForMultipleObjects(
    IN ULONG ObjectCount,
    IN PVOID *Objects,
    IN KWAIT_TYPE WaitType,
    IN KPROCESSOR_MODE WaitMode,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
)
{
    PKTHREAD CurrentThread;
    PKWAIT_BLOCK WaitBlock;
    KSI_WAIT_TIMER_CTX TimerCtx;
    BOOLEAN TimerArmed = FALSE;
    BOOLEAN IsZeroTimeout = FALSE;
    ULONG Index;
    ULONG SignaledIndex;
    KIRQL OldIrql;
    KIRQL WaitIrql;
    BOOLEAN WaitNext;
    VEASTATUS WaitStatus;

    if (ObjectCount == 0 || ObjectCount > THREAD_WAIT_OBJECTS || Objects == NULL)
        return STATUS_INVALID_PARAMETER;

    if (WaitType != WaitAny && WaitType != WaitAll)
        return STATUS_INVALID_PARAMETER;

    CurrentThread = PtGetCurrentThread();
    if (CurrentThread == NULL)
        return STATUS_INVALID_PARAMETER;

    WaitIrql = KeGetCurrentIrql();

    for (Index = 0; Index < ObjectCount; Index++)
    {
        if (Objects[Index] == NULL)
            return STATUS_INVALID_PARAMETER;
    }

    if (Timeout != NULL)
    {
        if (Timeout->QuadPart == 0)
        {
            IsZeroTimeout = TRUE;
        }
        else
        {
            TimerCtx.Thread = CurrentThread;
            TimerCtx.Expired = FALSE;
            KsInitializeDpc(&CurrentThread->TimerDpc, KsiWaitTimeoutDpcRoutine, &TimerCtx);
            KsSetTimer(&CurrentThread->Timer, *Timeout, 0, &CurrentThread->TimerDpc);
            TimerArmed = TRUE;
        }
    }

    WaitNext = CurrentThread->WaitNext;
    if (WaitNext)
    {
        OldIrql = CurrentThread->WaitIrql;
        WaitIrql = OldIrql;
        CurrentThread->WaitNext = FALSE;
        CurrentThread->WaitIrql = PASSIVE_LEVEL;
    }
    else
    {
        OldIrql = KsAcquireDispatcherLock();
    }

WaitStart:
    if (KsiAreObjectsSignaled(ObjectCount, Objects, WaitType, &SignaledIndex))
    {
        KsiConsumeObjectSignals(ObjectCount, Objects, WaitType, SignaledIndex);
        if (WaitType == WaitAny)
        {
            KsiAssignMutantOwner(
                CurrentThread,
                (PDISPATCHER_HEADER)Objects[SignaledIndex]
            );
        }
        else
        {
            for (Index = 0; Index < ObjectCount; Index++)
                KsiAssignMutantOwner(
                    CurrentThread,
                    (PDISPATCHER_HEADER)Objects[Index]
                );
        }
        KsReleaseDispatcherLock(OldIrql);
        WaitStatus = STATUS_SUCCESS;
        goto CleanupTimer;
    }

    if (IsZeroTimeout || (TimerArmed && TimerCtx.Expired))
    {
        KsReleaseDispatcherLock(OldIrql);
        WaitStatus = STATUS_TIMEOUT;
        goto CleanupTimer;
    }

    if (Alertable && WaitMode == UserMode && CurrentThread->ApcState.UserApcPending)
    {
        KsReleaseDispatcherLock(OldIrql);
        WaitStatus = STATUS_USER_APC;
        goto CleanupTimer;
    }

    for (Index = 0; Index < ObjectCount; Index++)
    {
        WaitBlock = &CurrentThread->WaitBlock[Index];
        InitializeListHead(&WaitBlock->WaitListEntry);
        WaitBlock->Thread = CurrentThread;
        WaitBlock->Object = Objects[Index];
        WaitBlock->WaitResult = NULL;
        WaitBlock->WaitType = (UCHAR)WaitType;
        InsertTailList(
            &((PDISPATCHER_HEADER)Objects[Index])->WaitListHead,
            &WaitBlock->WaitListEntry
        );
    }

    CurrentThread->WaitBlockList = &CurrentThread->WaitBlock[0];
    CurrentThread->WaitType = (UCHAR)WaitType;
    CurrentThread->WaitMode = WaitMode;
    CurrentThread->Alertable = Alertable;
    CurrentThread->WaitStatus = STATUS_PENDING;
    CurrentThread->WaitIrql = OldIrql;
    CurrentThread->State = Waiting;

    PtSwapThread(CurrentThread, KeGetCurrentPrcb());

    WaitStatus = (VEASTATUS)CurrentThread->WaitStatus;

    OldIrql = KsAcquireDispatcherLock();
    KsiRemoveThreadWaitBlocks(CurrentThread);

    if (WaitStatus == STATUS_KERNEL_APC)
    {
        KsReleaseDispatcherLock(OldIrql);
        OldIrql = KsAcquireDispatcherLock();
        goto WaitStart;
    }

    KsReleaseDispatcherLock(OldIrql);

CleanupTimer:
    if (TimerArmed)
    {
        if (!KsCancelTimer(&CurrentThread->Timer))
        {
            while (!TimerCtx.Expired)
            {
                __YieldProcessor();
            }
            __MemoryBarrier();
        }
    }

    /*
    - A thread resumed by the scheduler from a timer/DPC path can inherit
    - DISPATCH_LEVEL. Wait returns at the IRQL where the caller began waiting.
     */
    if (KeGetCurrentIrql() > WaitIrql)
    {
        KeLowerIrql(WaitIrql);
    }
    else if (KeGetCurrentIrql() < WaitIrql)
    {
        KeRaiseIrql(WaitIrql);
    }

    return WaitStatus;
}

VOID
VEAFAST
KsiAcquireGuardedMutex(
    IN OUT PKGUARDED_MUTEX GuardedMutex
)
{
    ULONG BitsToRemove, BitsToAdd;
    LONG OldValue, NewValue;

    GuardedMutex->Contention++;

    BitsToRemove = GM_LOCK_BIT;
    BitsToAdd = GM_LOCK_WAITER_INC;

    for (;;)
    {
        OldValue = GuardedMutex->Count;

        for (;;)
        {
            if (OldValue & GM_LOCK_BIT)
            {
                NewValue = OldValue ^ BitsToRemove;
                NewValue = __InterlockedCompareExchange(&GuardedMutex->Count,
                                                      NewValue,
                                                      OldValue);
                if (NewValue == OldValue) return;
            }
            else
            {
                NewValue = OldValue + BitsToAdd;
                NewValue = __InterlockedCompareExchange(&GuardedMutex->Count,
                                                      NewValue,
                                                      OldValue);
                if (NewValue == OldValue) break;
            }

            OldValue = NewValue;
        }

        KsWaitForGate(&GuardedMutex->Gate, WrGuardedMutex, KernelMode);

        BitsToRemove = GM_LOCK_BIT | GM_LOCK_WAITER_WOKEN;
        BitsToAdd = GM_LOCK_WAITER_WOKEN;
    }
}

/* EOF */