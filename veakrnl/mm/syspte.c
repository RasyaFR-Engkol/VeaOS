/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : syspte.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : SysPTE
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file syspte.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

PMMPTE MmSystemPteBase;
PMMPTE MmSystemPtesStart[MaximumPtePoolTypes];
PMMPTE MmSystemPtesEnd[MaximumPtePoolTypes];
MMPTE MmFirstFreeSystemPte[MaximumPtePoolTypes];
ULONG MmTotalFreeSystemPtes[MaximumPtePoolTypes];
ULONG MmTotalSystemPtes;
ULONG MiNumberOfExtraSystemPdes;
const ULONG MmSysPteIndex[5] = { 1, 2, 4, 8, 16 };
const UCHAR MmSysPteTables[] = { 0, // 1
                                 0, // 1
                                 1, // 2
                                 2, 2, // 4
                                 3, 3, 3, 3, // 8
                                 4, 4, 4, 4, 4, 4, 4, 4 // 16
                               };
LONG MmSysPteListBySizeCount[5];
KSPIN_LOCK MmSystemSpaceLock;

/* PRIVATE ****************************************************************/

static FORCEINLINE ULONG
MmpGetPteClusterSize(IN PMMPTE Pte)
{
    if (Pte->List.OneEntry)
    {
        return 1;
    }

    Pte++;
    return (ULONG)Pte->List.NextEntry;
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
MiInitializeSystemPtes(
    IN PMMPTE StartingPte,
    IN ULONG NumberOfPtes,
    IN MMSYSTEM_PTE_POOL_TYPE PoolType
)
{
    for (ULONG i = 0; i < NumberOfPtes; i++)
    {
        if (StartingPte[i].Hard.Valid)
        {
            KsBugCheckEx(
                MEMORY_MANAGEMENT_ERROR,
                0x53505445, /* 'SPTE' */
                (ULONG_PTR)MiPteToAddress(&StartingPte[i]),
                StartingPte[i].Long,
                PoolType
            );
        }
    }
    
    MmSystemPteBase = MiAddressToPte(0);
    MmSystemPtesStart[PoolType] = StartingPte;
    MmSystemPtesEnd[PoolType] = StartingPte + NumberOfPtes - 1;

    RtlZeroMemory(StartingPte, NumberOfPtes * sizeof(MMPTE));

    /* Cluster pertama berisi seluruh rentang PTE yang tersedia */
    StartingPte->List.OneEntry = 0;
    StartingPte->List.NextEntry = MM_EMPTY_PTE_LIST;

    MmFirstFreeSystemPte[PoolType].Long = 0;
    MmFirstFreeSystemPte[PoolType].List.NextEntry = (ULONG)(StartingPte - MmSystemPteBase);

    /* PTE kedua menyimpan jumlah total PTE dalam cluster ini */
    StartingPte++;
    StartingPte->Long = 0;
    StartingPte->List.NextEntry = NumberOfPtes;

    MmTotalFreeSystemPtes[PoolType] = NumberOfPtes;

    if (PoolType == SystemPteSpace)
    {
        MmTotalSystemPtes = NumberOfPtes;
    }
}

PMMPTE
VEAPI
MiReserveAlignedSystemPtes(
    IN ULONG NumberOfPtes,
    IN MMSYSTEM_PTE_POOL_TYPE SystemPtePoolType,
    IN ULONG Alignment
)
{
    KIRQL OldIrql;
    PMMPTE PreviousPte;
    PMMPTE NextPte = NULL;
    PMMPTE ReturnPte;
    ULONG ClusterSize = 0;

    if (NumberOfPtes == 0 || Alignment > PAGE_SIZE)
    {
        return NULL;
    }

    KsAcquireSpinLock(&MmSystemSpaceLock, &OldIrql);

    /* 1. Cari cluster terkecil yang muat (list terurut dari kecil ke besar) */
    PreviousPte = &MmFirstFreeSystemPte[SystemPtePoolType];
    while (PreviousPte->List.NextEntry != MM_EMPTY_PTE_LIST)
    {
        NextPte = MmSystemPteBase + PreviousPte->List.NextEntry;
        ClusterSize = MmpGetPteClusterSize(NextPte);

        if (NumberOfPtes <= ClusterSize)
        {
            break;
        }

        PreviousPte = NextPte;
    }

    /* Tidak ada cluster yang cukup besar */
    if (PreviousPte->List.NextEntry == MM_EMPTY_PTE_LIST)
    {
        KsReleaseSpinLock(&MmSystemSpaceLock, OldIrql);
        return NULL;
    }

    /* 2. Lepas cluster terpilih dari linked list */
    PreviousPte->List.NextEntry = NextPte->List.NextEntry;

    if (ClusterSize == NumberOfPtes)
    {
        /* Ukuran pas: pakai seluruh cluster dan nol-kan metadatanya */
        ReturnPte = NextPte;
        if (NextPte->List.OneEntry == 0)
        {
            NextPte->Long = 0;
            NextPte++;
        }
        NextPte->Long = 0;
    }
    else
    {
        /* Pecah cluster: potong dari bagian ekor (tail) cluster */
        ClusterSize -= NumberOfPtes;
        ReturnPte = NextPte + ClusterSize;

        if (ClusterSize == 1)
        {
            NextPte->List.OneEntry = 1;
            ReturnPte->Long = 0;
        }
        else
        {
            NextPte++;
            NextPte->List.NextEntry = ClusterSize;
        }

        /* 3. Sisipkan kembali sisa cluster ke posisi yang sesuai urutan ukuran */
        PreviousPte = &MmFirstFreeSystemPte[SystemPtePoolType];
        while (PreviousPte->List.NextEntry != MM_EMPTY_PTE_LIST)
        {
            NextPte = MmSystemPteBase + PreviousPte->List.NextEntry;
            if (ClusterSize <= MmpGetPteClusterSize(NextPte))
            {
                break;
            }
            PreviousPte = NextPte;
        }

        NextPte = ReturnPte - ClusterSize;
        NextPte->List.NextEntry = PreviousPte->List.NextEntry;
        PreviousPte->List.NextEntry = (ULONG)(NextPte - MmSystemPteBase);
    }

    MmTotalFreeSystemPtes[SystemPtePoolType] -= NumberOfPtes;

    KsReleaseSpinLock(&MmSystemSpaceLock, OldIrql);

    /* Pastikan tidak ada entri TLB basi untuk rentang VA yang baru di-reserve */
    ULONG_PTR BaseVa = (ULONG_PTR)MiPteToAddress(ReturnPte);
    for (ULONG i = 0; i < NumberOfPtes; i++)
    {
        MMI_INVALIDATE_TLB(BaseVa + (i * PAGE_SIZE));
    }

    return ReturnPte;
}

PMMPTE
VEAPI
MiReserveSystemPtes(
    IN ULONG NumberOfPtes,
    IN MMSYSTEM_PTE_POOL_TYPE SystemPtePoolType
)
{
    return MiReserveAlignedSystemPtes(NumberOfPtes, SystemPtePoolType, 0);
}

VOID
VEAPI
MiReleaseSystemPtes(
    IN PMMPTE StartingPte,
    IN ULONG NumberOfPtes,
    IN MMSYSTEM_PTE_POOL_TYPE SystemPtePoolType
)
{
    KIRQL OldIrql;
    ULONG ClusterSize;
    PMMPTE PreviousPte;
    PMMPTE NextPte;
    PMMPTE InsertPte = NULL;

    RtlZeroMemory(StartingPte, NumberOfPtes * sizeof(MMPTE));

    KsAcquireSpinLock(&MmSystemSpaceLock, &OldIrql);

    MmTotalFreeSystemPtes[SystemPtePoolType] += NumberOfPtes;
    PreviousPte = &MmFirstFreeSystemPte[SystemPtePoolType];

    /* Telusuri list untuk menggabungkan (coalesce) cluster yang bersebelahan */
    while (PreviousPte->List.NextEntry != MM_EMPTY_PTE_LIST)
    {
        NextPte = MmSystemPteBase + PreviousPte->List.NextEntry;
        ClusterSize = MmpGetPteClusterSize(NextPte);

        if ((NextPte + ClusterSize == StartingPte) ||
            (StartingPte + NumberOfPtes == NextPte))
        {
            NumberOfPtes += ClusterSize;
            if (NextPte < StartingPte)
            {
                StartingPte = NextPte;
            }

            PreviousPte->List.NextEntry = NextPte->List.NextEntry;
            if (NextPte->List.OneEntry == 0)
            {
                NextPte->Long = 0;
                NextPte++;
            }
            NextPte->Long = 0;
            InsertPte = NULL;
        }
        else
        {
            if ((InsertPte == NULL) && (NumberOfPtes <= ClusterSize))
            {
                InsertPte = PreviousPte;
            }
            PreviousPte = NextPte;
        }
    }

    if (InsertPte == NULL)
    {
        InsertPte = PreviousPte;
    }

    if (NumberOfPtes != 1)
    {
        StartingPte->List.OneEntry = 0;
        NextPte = StartingPte + 1;
        NextPte->List.NextEntry = NumberOfPtes;
    }
    else
    {
        StartingPte->List.OneEntry = 1;
    }

    StartingPte->List.NextEntry = InsertPte->List.NextEntry;
    InsertPte->List.NextEntry = (ULONG)(StartingPte - MmSystemPteBase);

    KsReleaseSpinLock(&MmSystemSpaceLock, OldIrql);
}

/* EOF */