#include <veakrnl.h>

VOID
VEAPI
HctInitializeDoubleFault(VOID);

VOID
VEAPI
KsiDispatchException(
    IN PKTRAP_FRAME TrapFrame,
    IN ULONG Vector
);

VOID
VEAPI
HctHandleNMI(VOID);

VOID
VEAPI
ks_initialize_exception(VOID)
{
    HctInitializeIsr();

    for (ULONG i = 0; i < 0x19; i++)
    {
        HctRegisterInterruptToIsr(i, KsiDispatchException);
    }

    /* Initialize Double Fault */
    HctInitializeDoubleFault();
}

static
VEASTATUS
VEAPI
KspMapExceptionVectorToStatus(
    IN ULONG Vector
)
{
    switch (Vector)
    {
        case 0:  return STATUS_INTEGER_DIVIDE_BY_ZERO;   /* #DE */
        case 3:  return STATUS_BREAKPOINT;               /* #BP */
        case 6:  return STATUS_ILLEGAL_INSTRUCTION;      /* #UD */
        case 13: return STATUS_PRIVILEGED_INSTRUCTION;   /* #GP (atau STATUS_ACCESS_VIOLATION) */
        case 14: return STATUS_ACCESS_VIOLATION;         /* #PF */
        default: return STATUS_UNHANDLED_EXCEPTION;
    }
}

VOID
VEAPI
KsiDispatchException(
    IN PKTRAP_FRAME TrapFrame,
    IN ULONG Vector
)
{
    BOOLEAN IsUserMode = ((TrapFrame->SegCs & 3) == 3);
    ULONG Cr2 = 0;

    if (Vector == 1)
    {
        ULONG Dr6 = 0, Cr3 = 0;
        __asm__ volatile("mov %%dr6, %0\n\tmov %%cr3, %1" : "=r"(Dr6), "=r"(Cr3));
        if (Dr6 & 0x1)
        {
            ULONG Caller = (TrapFrame->Ebp >= 0x80000000UL && TrapFrame->Ebp < 0xFFFFF000UL)
                        ? *(PULONG)(TrapFrame->Ebp + 4) : 0;
            DPRINT("[WATCH/PTE] Hit! EIP=0x%08X Caller=0x%08X CR3=0x%08X\n",
                TrapFrame->Eip, Caller, Cr3);
            __asm__ volatile("mov %0, %%dr6" :: "r"(0UL));
            return;
        }
    }

    /* 1. Tangani Page Fault (Demand Paging & COW) untuk User maupun Kernel */
    if (Vector == KS_EXCEPTION_PAGE_FAULT)
    {
        __asm__ __volatile__("mov %%cr2, %0" : "=r" (Cr2));

        BOOLEAN WriteFault = (TrapFrame->ErrCode & 2) != 0;
        BOOLEAN WasPresent = (TrapFrame->ErrCode & 1) != 0;

        if (MmAccessFault(Cr2, WriteFault, WasPresent))
        {
            return;
        }
    }

    /* 2. Jalur Ring 3 (User Mode): jangan pernah BugCheck kernel! */
    if (IsUserMode)
    {
        VEASTATUS ExitStatus = KspMapExceptionVectorToStatus(Vector);

        // TODO:
        // jika user-mode SEH / KsiUserExceptionDispatcher sudah aktif,
        // lempar konteks ke Ring 3 di sini sebelum memutuskan terminate. 

        DPRINT("[EX/USER] Process '%s' crashed! Vector=%u, EIP=0x%08X, CR2=0x%08X, Err=0x%X -> Terminating (0x%08X)\n",
               ((PEPROCESS)PtGetCurrentProcess())->ImageFileName,
               Vector,
               TrapFrame->Eip,
               Cr2,
               TrapFrame->ErrCode,
               ExitStatus);

        ULONG TopStack = 0;
        _VEA_TRY
        {
            if (TrapFrame->HardwareEsp < (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
            {
                TopStack = *(PULONG)TrapFrame->HardwareEsp;
            }
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            TopStack = 0xDEADDEAD;
        }
        _VEA_END;

        DPRINT("[EX/USER] EAX=0x%08X EBX=0x%08X EBP=0x%08X ESP=0x%08X [ESP]=0x%08X\n",
               TrapFrame->Eax, TrapFrame->Ebx, TrapFrame->Ebp,
               TrapFrame->HardwareEsp, TopStack);

        if (Vector == 14 && TrapFrame->Eip == 0 && TrapFrame->HardwareEsp < 0xC0000000)
        {
            ULONG StackVa = TrapFrame->HardwareEsp;
            PMMPDE Pde = MiAddressToPde(StackVa);
            if (Pde->Hard.Valid)
            {
                PMMPTE Pte = MiAddressToPte(StackVa);
                ULONG Pfn = Pte->Hard.PageFrameNumber;
                DPRINT("[EX/STACK-DIAG] VA=0x%08X PTE=0x%08X (V=%u W=%u D=%u PFN=%u) PIP(State=%u Ref=%u Share=%u)\n",
                    StackVa,
                    Pte->Long,
                    Pte->Hard.Valid,
                    Pte->Hard.Write,
                    Pte->Hard.Dirty,
                    Pfn,
                    (Pfn < MmTotalPages) ? MmPipDatabase[Pfn].State : 0xFF,
                    (Pfn < MmTotalPages) ? MmPipDatabase[Pfn].ReferenceCount : 0xFFFF,
                    (Pfn < MmTotalPages) ? MmPipDatabase[Pfn].ShareCount : 0xFFFF);
            }
        }

        asm volatile ("int $3");

        VzTerminateProcess(NtCurrentProcess(), ExitStatus);
        return;
    }

    /* 3. Jalur Ring 0 (Kernel Mode) */
    if (Vector == KS_EXCEPTION_BREAKPOINT)
    {
        if (KdpHandleDebug(TrapFrame, Vector))
        {
            return;
        }
    }

    if (KsiDispatchSehException(TrapFrame, KspMapExceptionVectorToStatus(Vector)))
    {
        return;
    }

    if (Vector == KS_EXCEPTION_PAGE_FAULT)
    {
        KsBugCheckEx(PAGE_FAULT_IN_NONPAGED_AREA, (ULONG_PTR)Cr2, Vector, TrapFrame->ErrCode, 0);
        return;
    }
    else if (Vector == KS_EXCEPTION_NMI)
    {
        HctHandleNMI();
    }

    KsBugCheckEx(KMODE_EXCEPTION_NOT_HANDLED, Vector, TrapFrame->ErrCode, TrapFrame->Eip, 0);
}

/* EOF */