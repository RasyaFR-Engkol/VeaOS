#include <veakrnl.h>

PVOID
VEAPI
MmAllocatePoolPages(POOL_TYPE PoolType, ULONG NumberOfPages)
{
    ULONG ReservedPages;
    ULONG VirtualAddress;
    ULONG CurrentVa;
    ULONG MappedPages = 0;
 
    if (PoolType >= MaxPoolType ||
        NumberOfPages == 0 ||
        NumberOfPages == (ULONG)-1)
    {
        return NULL;
    }
 
    /* Keep one unmapped page after each pool allocation as an overrun guard. */
    ReservedPages = NumberOfPages + 1;
    PMMPTE StartPte = MiReserveSystemPtes(ReservedPages, NonPagedPoolExpansion);
    if (!StartPte)
    {
        kdp_print("MM FATAL: Failed to reserve PTEs for Pool!\n\r");
        return NULL;
    }
    VirtualAddress = (ULONG)MiPteToAddress(StartPte);
    if (VirtualAddress == 0) {
        kdp_print("MM FATAL: Failed to get Virtual Range for Pool!\n\r");
        return NULL;
    }
 
    CurrentVa = VirtualAddress;
 
    for (ULONG i = 0; i < NumberOfPages; i++) {
        ULONG PhysPage = MmAllocatePhysicalPage();
        if (PhysPage == 0) {
            kdp_print("MM: Out of physical memory during pool allocation.\n\r");
            goto Failure;
        }
 
        if (!MmpEnsurePageTable(CurrentVa)) {
            MmFreePhysicalPage(PhysPage);
            goto Failure;
        }
 
        PMMPTE Pte = MiAddressToPte(CurrentVa);
        if (Pte->Hard.Valid) {
            MmFreePhysicalPage(PhysPage);
            goto Failure;
        }
 
        MMI_WRITE_PTE_VALID(Pte, PhysPage >> 12);
        MMI_INVALIDATE_TLB(CurrentVa);
 
        MappedPages++;
        CurrentVa += PAGE_SIZE;
    }
 
    {
        ULONG GuardVa = VirtualAddress + NumberOfPages * PAGE_SIZE;
 
        if (MiAddressToPde(GuardVa)->Hard.Valid &&
            MiAddressToPte(GuardVa)->Hard.Valid)
        {
            KsBugCheckEx(BAD_POOL_HEADER, 14, GuardVa,
                         MiAddressToPte(GuardVa)->Long, NumberOfPages);
            return NULL;
        }
    }
 
    return (PVOID)VirtualAddress;
 
Failure:
    if (MappedPages != 0)
    {
        MmFreePoolPages((PVOID)VirtualAddress, MappedPages);
    }
    else
    {
        MiReleaseSystemPtes(StartPte, ReservedPages, NonPagedPoolExpansion);
    }
    return NULL;
}


PVOID
VEAPI
MmAllocatePoolPage(POOL_TYPE PoolType)
{
    // Cukup panggil versi jamaknya dengan jumlah 1 Page
    return MmAllocatePoolPages(PoolType, 1);
}

PVOID
VEAPI
MmAllocateContiguousMemory(
    IN SIZE_T NumberOfBytes,
    IN PHYSICAL_ADDRESS HighestAcceptableAddress
)
{
    ULONG PageCount;
    ULONG PhysicalAddress;
    ULONGLONG LastPhysicalAddress;
    PVOID VirtualAddress;

    if (NumberOfBytes == 0 || NumberOfBytes > 0xFFFFFFFFUL - (PAGE_SIZE - 1))
    {
        return NULL;
    }

    PageCount = ((ULONG)NumberOfBytes + PAGE_SIZE - 1) / PAGE_SIZE;
    PhysicalAddress = MmAllocateContiguousPhysicalPages(PageCount);
    if (PhysicalAddress == 0)
    {
        return NULL;
    }

    LastPhysicalAddress = (ULONGLONG)PhysicalAddress +
                          ((ULONGLONG)PageCount * PAGE_SIZE) - 1;
    if (LastPhysicalAddress > (ULONGLONG)HighestAcceptableAddress.QuadPart)
    {
        MmFreeContiguousPhysicalPages(PhysicalAddress, PageCount);
        return NULL;
    }

    PMMPTE BasePte = MiReserveSystemPtes(PageCount + 1, SystemPteSpace);
    if (!BasePte)
    {
        MmFreeContiguousPhysicalPages(PhysicalAddress, PageCount);
        return NULL;
    }
    BasePte[0].Long = PageCount;
    PMMPTE DataPte = BasePte + 1;
    VirtualAddress = MiPteToAddress(DataPte);

    for (ULONG i = 0; i < PageCount; i++)
    {
        MMPTE TempPte;
        MI_MAKE_VALID_PTE(TempPte, (PhysicalAddress >> 12) + i, 0, 1);
        MI_WRITE_VALID_PTE(&DataPte[i], TempPte);
        MMI_INVALIDATE_TLB((ULONG)VirtualAddress + (i * PAGE_SIZE));
    }
    return VirtualAddress;
}

VOID
VEAPI
MmFreeContiguousMemory(IN PVOID BaseAddress)
{
    PHYSICAL_ADDRESS BasePhysicalAddress;
    PHYSICAL_ADDRESS CurrentPhysicalAddress;
    ULONG PageCount;

    if (BaseAddress == NULL)
    {
        return;
    }

    PMMPTE DataPte = MiAddressToPte(BaseAddress);
    PMMPTE MetaPte = DataPte - 1;
    PageCount = MetaPte->Long;
    if (PageCount == 0 || MetaPte->Hard.Valid)
    {
        kdp_print("MM WARNING: Tried to free an invalid contiguous allocation!\n\r");
        return;
    }

    BasePhysicalAddress = MmGetPhysicalAddress(BaseAddress);
    if (BasePhysicalAddress.QuadPart == 0 ||
        (BasePhysicalAddress.LowPart & (PAGE_SIZE - 1)) != 0)
    {
        kdp_print("MM WARNING: Contiguous allocation has no valid physical base!\n\r");
        return;
    }

    for (ULONG i = 0; i < PageCount; i++)
    {
        MI_ERASE_PTE(&DataPte[i]);
        MMI_INVALIDATE_TLB((ULONG)BaseAddress + (i * PAGE_SIZE));
    }

    MiReleaseSystemPtes(MetaPte, PageCount + 1, SystemPteSpace);
    MmFreeContiguousPhysicalPages(BasePhysicalAddress.LowPart, PageCount);
}

VOID
VEAPI
MmFreePoolPages(PVOID BaseAddress, ULONG NumberOfPages)
{
    if (BaseAddress == NULL || NumberOfPages == 0) return;
 
    ULONG CurrentVa = (ULONG)BaseAddress;
 
    // 1. Unmap Physical Pages satu per satu
    for (ULONG i = 0; i < NumberOfPages; i++, CurrentVa += PAGE_SIZE) {
        /* PDE harus valid dulu, kalau tidak membaca PTE lewat recursive mapping fault */
        if (!MiAddressToPde(CurrentVa)->Hard.Valid) {
            continue;
        }
 
        PMMPTE Pte = MiAddressToPte(CurrentVa);
        if (Pte->Hard.Valid) {
            ULONG PhysPage = Pte->Hard.PageFrameNumber << PAGE_SHIFT;
 
            // Hapus isi PTE sepenuhnya biar nggak ada sisa akses
            MI_ERASE_PTE(Pte);
            MMI_INVALIDATE_TLB(CurrentVa);
 
            // Do not recycle the frame until its old virtual mapping is gone.
            MmFreePhysicalPage(PhysPage);
        }
    }
 
    MiReleaseSystemPtes(MiAddressToPte(BaseAddress), NumberOfPages + 1, NonPagedPoolExpansion);
}


VOID
VEAPI
MmFreePoolPage(PVOID BaseAddress)
{
    MmFreePoolPages(BaseAddress, 1);
}