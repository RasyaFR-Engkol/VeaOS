#include <veakrnl.h>

PPIP MmPipDatabase = NULL;
ULONG MmTotalPages = 0;
PFN_NUMBER KiUserSharedDataPhysPage = 0;
PKUSER_SHARED_DATA KiUserSharedData = NULL;

BOOLEAN
VEAPI
MmInitializeUserSharedData(VOID)
{
    PMMPDE Pde;
    PMMPTE Pte;
    ULONG PtPhys;

    KiUserSharedDataPhysPage = MmAllocatePhysicalPage();
    if (KiUserSharedDataPhysPage == 0 || KiUserSharedDataPhysPage == 0xFFFFFFFF)
    {
        return FALSE;
    }

    Pde = MiAddressToPde(KI_USER_SHARED_DATA);
    if ((*(volatile ULONG *)Pde & 0x1) == 0)
    {
        PtPhys = MmAllocatePhysicalPage();
        if (PtPhys == 0 || PtPhys == 0xFFFFFFFF)
        {
            MmFreePhysicalPage(KiUserSharedDataPhysPage);
            KiUserSharedDataPhysPage = 0;
            return FALSE;
        }

        /* MmAllocatePhysicalPage() mengembalikan physical address -> geser >> 12 jadi PFN */
        MI_WRITE_PDE_VALID_VA(Pde, PtPhys >> PAGE_SHIFT, KI_USER_SHARED_DATA);
        MMI_INVALIDATE_TLB(MiAddressToPte(KI_USER_SHARED_DATA));

        /* Nolkan halaman Page Table baru lewat alamat virtual recursive-nya */
        RtlZeroMemory((PVOID)((ULONG_PTR)MiAddressToPte(KI_USER_SHARED_DATA) & ~(PAGE_SIZE - 1)),
                      PAGE_SIZE);
    }

    Pte = MiAddressToPte(KI_USER_SHARED_DATA);
    MMI_WRITE_PTE_VALID(Pte, KiUserSharedDataPhysPage >> PAGE_SHIFT);
    MMI_INVALIDATE_TLB(KI_USER_SHARED_DATA);

    KiUserSharedData = (PKUSER_SHARED_DATA)KI_USER_SHARED_DATA;
    RtlZeroMemory(KiUserSharedData, PAGE_SIZE);

    KiUserSharedData->TickCountMultiplier = (ULONG)(((ULONGLONG)TIMER_INCREMENT << 24) / 10000);
    return TRUE;
}

BOOLEAN 
VEAPI
MmInitialize(PBLOCK_BOOT_2 BlockBoot)
{

    if (UlpInitializationPhase == 0)
    {
        if(!MmInitializePip(BlockBoot))
        {
            return FALSE;
        }
        if (!MmInitializeKernelPageDirectory())
        {
            DPRINT("MM FATAL: Failed to initialize kernel page directory master\n");
            return FALSE;
        }
        MmInitializeVmm();

        MmInitializeUserSharedData();

        UlInitializePools();
        MmpInitializePageFaultReadAhead();

        if (!MiInitializePipBitmap())
        {
            DPRINT("MM FATAL: Failed to initialize PIP Bitmap\n");
            return FALSE;
        }

        MmpInitializeCowScratch();
    }
    else if (UlpInitializationPhase == 1)
    {
        MmInitSectionImplementation();
        
        MmInitializeZeroPageThreadEvent();
    }

    DPRINT("MmInitialize done in Phase %d\n", UlpInitializationPhase);

    return TRUE;
}