/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : fastmutex.c
   CREATOR     : VeaOS Team
   PURPOSE     : UL fast mutex routines
 --------------------------------------------------------------------- */

#include <veakrnl.h>

static VOID
UlfAcquireFastMutex(
    IN OUT PFAST_MUTEX FastMutex,
    IN BOOLEAN         RaiseIrql
)
{
    KIRQL OldIrql = KeGetCurrentIrql();

    if (RaiseIrql)
    {
        ASSERTATION(OldIrql <= APC_LEVEL);
        OldIrql = KeRaiseIrql(APC_LEVEL);
    }

    if (InterlockedDecrement((PLONG)&FastMutex->Count) != 0)
    {
        InterlockedIncrement((PLONG)&FastMutex->Contention);
        VEASTATUS Status = KsWaitForSingleObject(&FastMutex->Event);
        if (Status != STATUS_SUCCESS)
        {
            KsBugCheckEx(
                INVALID_OBJECT_STATE,
                (ULONG_PTR)FastMutex,
                (ULONG_PTR)Status,
                0,
                0
            );
        }
    }

    FastMutex->Owner = PtGetCurrentThread();
    if (RaiseIrql)
    {
        FastMutex->OldIrql = OldIrql;
    }
}

static VOID
UlfReleaseFastMutex(
    IN OUT PFAST_MUTEX FastMutex,
    IN BOOLEAN         LowerIrql
)
{
    KIRQL OldIrql = PASSIVE_LEVEL;

    if (LowerIrql)
    {
        OldIrql = (KIRQL)FastMutex->OldIrql;
    }

    FastMutex->Owner = NULL;
    if (InterlockedIncrement((PLONG)&FastMutex->Count) <= 0)
    {
        KsSetEvent(&FastMutex->Event, FALSE);
    }

    if (LowerIrql)
    {
        KeLowerIrql(OldIrql);
    }
}

VOID
VEAFAST
UlInitializeFastMutex(
    OUT PFAST_MUTEX FastMutex
)
{
    FastMutex->Count = 1;
    FastMutex->Owner = NULL;
    FastMutex->Contention = 0;
    FastMutex->OldIrql = PASSIVE_LEVEL;
    KsInitializeEvent(&FastMutex->Event, SynchronizationEvent, FALSE);
}

VOID
VEAFAST
UlAcquireFastMutex(
    IN OUT PFAST_MUTEX FastMutex
)
{
    UlfAcquireFastMutex(FastMutex, TRUE);
}

VOID
VEAFAST
UlAcquireFastMutexUnsafe(
    IN OUT PFAST_MUTEX FastMutex
)
{
    UlfAcquireFastMutex(FastMutex, FALSE);
}

BOOLEAN
VEAFAST
UlTryToAcquireFastMutex(
    IN OUT PFAST_MUTEX FastMutex
)
{
    KIRQL OldIrql = KeGetCurrentIrql();

    ASSERTATION(OldIrql <= APC_LEVEL);
    OldIrql = KeRaiseIrql(APC_LEVEL);

    if (__InterlockedCompareExchange(&FastMutex->Count, 0, 1) != 1)
    {
        KeLowerIrql(OldIrql);
        return FALSE;
    }

    FastMutex->Owner = PtGetCurrentThread();
    FastMutex->OldIrql = OldIrql;
    return TRUE;
}

VOID
VEAFAST
UlReleaseFastMutex(
    IN OUT PFAST_MUTEX FastMutex
)
{
    UlfReleaseFastMutex(FastMutex, TRUE);
}

VOID
VEAFAST
UlReleaseFastMutexUnsafe(
    IN OUT PFAST_MUTEX FastMutex
)
{
    UlfReleaseFastMutex(FastMutex, FALSE);
}

/* EOF */
