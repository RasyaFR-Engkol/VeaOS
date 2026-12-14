#include <veakrnl.h>

extern KSPIN_LOCK MmSystemSpaceLock;
KSPIN_LOCK MmVmmLock;
RTL_AVL_TREE MmSectionBasedTree;
static PMM_VAD MmVadFreeList = NULL;

LONG 
VEAPI
MmpCompareVad(PRTL_BALANCED_NODE NodeA, PRTL_BALANCED_NODE NodeB) 
{
    PMM_VAD VadA = (PMM_VAD)NodeA;
    PMM_VAD VadB = (PMM_VAD)NodeB;

    if (VadA->StartingVpn < VadB->StartingVpn) return -1;
    if (VadA->StartingVpn > VadB->StartingVpn) return 1;
    return 0;
}

BOOLEAN
VEAPI
MmInitializeVmm(VOID)
{
    ULONG PipBytes = MmTotalPages * sizeof(PIP);
    ULONG SysPteStartVa = ((ULONG)MmPipDatabase + PipBytes + 0x3FFFFF) & ~0x3FFFFF;
    if (SysPteStartVa < 0xC2000000UL)
    {
        SysPteStartVa = 0xC2000000UL;
    }

    ULONG SysPteEndVa   = 0xCF000000UL; /* Tepat di bawah KPCR/GDT/Stack (0xD0000000) */
    ULONG PoolExpStartVa = 0xD0800000UL; /* Di atas KPCR/GDT/TSS (0xD03AE000) */
    ULONG PoolExpEndVa   = 0xDF000000UL; /* Di bawah MI_TEMP_ZERO_VA (0xDFC00000) */

    ULONG SysPteCount  = (SysPteEndVa - SysPteStartVa) >> PAGE_SHIFT;
    ULONG PoolExpCount = (PoolExpEndVa - PoolExpStartVa) >> PAGE_SHIFT;

    KsInitializeSpinlock(&MmVmmLock);
    KsInitializeSpinlock(&MmSystemSpaceLock);
    KsInitializeSpinlock(&MmKernelMemoryAreaLock);

    RtlInitializeAvlTree(&MmKernelMemoryAreaTree);
    MmKernelMemoryAreaTree.CompareRoutine = MmpCompareVad;

    MiInitializeSystemPtes(MiAddressToPte(SysPteStartVa), SysPteCount, SystemPteSpace);
    MiInitializeSystemPtes(MiAddressToPte(PoolExpStartVa), PoolExpCount, NonPagedPoolExpansion);

    return TRUE;
}

PMM_VAD
VEAPI
MmpAllocateVadNode(VOID)
{
    KIRQL OldIrql;

    /* 1. Fast-path: ambil dari free-list jika ada bekas VAD yang di-free */
    KsAcquireSpinLock(&MmVmmLock, &OldIrql);
    if (MmVadFreeList)
    {
        PMM_VAD ReusedNode = MmVadFreeList;
        MmVadFreeList = (PMM_VAD)ReusedNode->CoreNode.Left;
        KsReleaseSpinLock(&MmVmmLock, OldIrql);

        RtlZeroMemory(ReusedNode, sizeof(MM_VAD));
        return ReusedNode;
    }
    KsReleaseSpinLock(&MmVmmLock, OldIrql);

    /* 2. Alokasi langsung dari NonPagedPool (aman karena pool sudah pakai SysPTE) */
    PMM_VAD NewNode = (PMM_VAD)UlAllocatePoolWithTag(NonPagedPool, sizeof(MM_VAD), ' daV');
    if (!NewNode)
    {
        DPRINT("VMM FATAL: Out of NonPagedPool for MM_VAD node!\n");
        return NULL;
    }

    RtlZeroMemory(NewNode, sizeof(MM_VAD));
    return NewNode;
}

VOID
VEAPI
MmpFreeVadNode(PMM_VAD VadNode)
{
    KIRQL OldIrql;

    if (!VadNode) return;

    RtlZeroMemory(VadNode, sizeof(MM_VAD));

    KsAcquireSpinLock(&MmVmmLock, &OldIrql);
    VadNode->CoreNode.Left = (PRTL_BALANCED_NODE)MmVadFreeList;
    MmVadFreeList = VadNode;
    KsReleaseSpinLock(&MmVmmLock, OldIrql);
}

PMM_VAD 
VEAPI
MmpFindVadByVpn(PRTL_BALANCED_NODE Node, ULONG Vpn)
{
    while (Node != NULL) {
        PMM_VAD Vad = (PMM_VAD)Node;
        
        // Cek apakah VPN berada di dalam rentang VAD ini
        if (Vpn >= Vad->StartingVpn && Vpn <= Vad->EndingVpn) {
            return Vad; 
        }
        
        // Telusuri ke kiri atau ke kanan
        if (Vpn < Vad->StartingVpn) {
            Node = Node->Left;
        } else {
            Node = Node->Right;
        }
    }
    
    return NULL;
}

static
PRTL_BALANCED_NODE
VEAPI
MmpGetFirstAvlNode(IN PRTL_AVL_TREE Tree)
{
    PRTL_BALANCED_NODE Node = Tree ? Tree->Root : NULL;
    while (Node && Node->Left)
    {
        Node = Node->Left;
    }
    return Node;
}

LONG VEAPI MmpCompareBasedNode(PRTL_BALANCED_NODE NodeA, PRTL_BALANCED_NODE NodeB)
{
    PSECTION SecA = (PSECTION)NodeA;
    PSECTION SecB = (PSECTION)NodeB;

    if (SecA->Address.StartingVpn < SecB->Address.StartingVpn) return -1;
    if (SecA->Address.StartingVpn > SecB->Address.StartingVpn) return 1;
    return 0;
}

VEASTATUS
VEAPI
MiFindEmptyAddressRangeDownBasedTree(
    IN SIZE_T Size,
    IN ULONG_PTR HighestAddress,
    IN ULONG Alignment,
    IN PRTL_AVL_TREE Tree,
    OUT ULONG_PTR *BaseAddress
)
{
    ULONG_PTR TargetAddress = HighestAddress - Size;
    TargetAddress &= ~(Alignment - 1);

    if (!Tree->Root)
    {
        *BaseAddress = TargetAddress;
        return STATUS_SUCCESS;
    }

    // Cari gap kosong dengan mengiterasi node dari kanan ke kiri (Top-Down)
    PRTL_BALANCED_NODE Current = Tree->Root;
    ULONG_PTR Candidate = TargetAddress;

    while (Current)
    {
        PSECTION Sec = (PSECTION)Current;
        ULONG_PTR SecStart = Sec->Address.StartingVpn;
        ULONG_PTR SecEnd = Sec->Address.EndingVpn;

        // Jika bentrok dengan section yang ada, geser alamat ke bawah section ini
        if (Candidate < SecEnd && (Candidate + Size) > SecStart)
        {
            Candidate = (SecStart - Size) & ~(Alignment - 1);
            Current = Tree->Root; // Reset pencarian dari root untuk alamat baru
            continue;
        }

        Current = Current->Left;
    }

    if (Candidate < 0x00010000) // Di bawah 64KB User Space
    {
        return STATUS_NO_MEMORY;
    }

    *BaseAddress = Candidate;
    return STATUS_SUCCESS;
}

VOID
VEAPI
MiInsertBasedSection(IN PSECTION Section)
{
    if (!MmSectionBasedTree.CompareRoutine)
    {
        MmSectionBasedTree.CompareRoutine = MmpCompareBasedNode;
    }

    RtlInsertElementAvl(&MmSectionBasedTree, (PRTL_BALANCED_NODE)Section);
}

VOID
VEAPI
MmpInitializeProcessVadTree(IN PEPROCESS Process)
{
    Process->VadRoot.Root = NULL;
    Process->VadRoot.Leftmost = NULL;
    Process->VadRoot.CompareRoutine = MmpCompareVad;
    KsInitializeSpinlock(&Process->VadLock);
    Process->VmDeleted = FALSE;
    Process->CommitCharge = 0;
    Process->CommitChargePeak = 0;
    Process->AddressSpaceInitialized = TRUE;
}

PRTL_AVL_TREE
VEAPI
MmpGetVadTree(IN PEPROCESS Process, IN ULONG Vpn, OUT PKSPIN_LOCK *Lock)
{
    (VOID)Vpn;

    if (Process == NULL || !Process->AddressSpaceInitialized)
    {
        *Lock = NULL;
        return NULL;
    }

    *Lock = &Process->VadLock;
    return &Process->VadRoot;
}

PMM_VAD
VEAPI
MmpFindOverlappingVad(IN PRTL_AVL_TREE Tree, IN ULONG StartVpn, IN ULONG EndVpn)
{
    PRTL_BALANCED_NODE Node = Tree->Root;
 
    while (Node)
    {
        PMM_VAD Vad = (PMM_VAD)Node;
 
        if (StartVpn <= Vad->EndingVpn && EndVpn >= Vad->StartingVpn)
        {
            return Vad;
        }
 
        Node = (EndVpn < Vad->StartingVpn) ? Node->Left : Node->Right;
    }
 
    return NULL;
}

static
ULONG
VEAPI
MmpFindGapInTree(IN PRTL_AVL_TREE Tree, IN ULONG PageCount,
                 IN ULONG LowVpn, IN ULONG HighVpnExclusive, IN ULONG AlignPages)
{
    ULONG Candidate = (LowVpn + AlignPages - 1) & ~(AlignPages - 1);
    PRTL_BALANCED_NODE Node = MmpGetFirstAvlNode(Tree);
 
    while (Node)
    {
        PMM_VAD Vad = (PMM_VAD)Node;
 
        if (Vad->EndingVpn >= Candidate)
        {
            if (Vad->StartingVpn > Candidate &&
                (Vad->StartingVpn - Candidate) >= PageCount)
            {
                break;  /* celah sebelum VAD ini cukup */
            }
 
            Candidate = (Vad->EndingVpn + 1 + AlignPages - 1) & ~(AlignPages - 1);
        }
 
        Node = RtlGetNextNodeAvl(Node);
    }
 
    if (Candidate + PageCount < Candidate ||            /* overflow */
        Candidate + PageCount > HighVpnExclusive)
    {
        return 0;
    }
 
    return Candidate;
}

VEASTATUS
VEAPI
MmpInsertVadAt(IN PRTL_AVL_TREE Tree, IN PKSPIN_LOCK Lock, IN PMM_VAD Vad)
{
    KIRQL OldIrql;

    KsAcquireSpinLock(Lock, &OldIrql);

    if (MmpFindOverlappingVad(Tree, Vad->StartingVpn, Vad->EndingVpn))
    {
        KsReleaseSpinLock(Lock, OldIrql);
        return STATUS_CONFLICTING_ADDRESSES;
    }

    RtlInsertElementAvl(Tree, (PRTL_BALANCED_NODE)Vad);

    KsReleaseSpinLock(Lock, OldIrql);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
MmpInsertVadAnywhere(IN PRTL_AVL_TREE Tree, IN PKSPIN_LOCK Lock,
                     IN PMM_VAD Vad, IN ULONG PageCount,
                     IN ULONG LowVpn, IN ULONG HighVpnExclusive,
                     IN ULONG AlignPages)
{
    KIRQL OldIrql;
    ULONG Vpn;

    if (PageCount == 0 || AlignPages == 0 || (AlignPages & (AlignPages - 1)))
    {
        return STATUS_INVALID_PARAMETER;
    }

    KsAcquireSpinLock(Lock, &OldIrql);

    Vpn = MmpFindGapInTree(Tree, PageCount, LowVpn, HighVpnExclusive, AlignPages);
    if (Vpn == 0)
    {
        KsReleaseSpinLock(Lock, OldIrql);
        return STATUS_NO_MEMORY;
    }

    Vad->StartingVpn = Vpn;
    Vad->EndingVpn = Vpn + PageCount - 1;

    RtlInsertElementAvl(Tree, (PRTL_BALANCED_NODE)Vad);

    KsReleaseSpinLock(Lock, OldIrql);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
MmCopyVirtualMemory(
    IN PEPROCESS SourceProcess,
    IN PVOID SourceAddress,
    IN PEPROCESS TargetProcess,
    IN PVOID TargetAddress,
    IN SIZE_T BufferSize,
    IN KPROCESSOR_MODE PreviousMode,
    OUT PSIZE_T NumberOfBytesCopied
)
{
    PEPROCESS CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
    PVOID KernelBuffer = NULL;
    SIZE_T AllocSize = 0;
    SIZE_T BytesRemaining = BufferSize;
    SIZE_T TotalCopied = 0;
    PUCHAR SrcPtr = (PUCHAR)SourceAddress;
    PUCHAR DstPtr = (PUCHAR)TargetAddress;

    if (BufferSize == 0)
    {
        if (NumberOfBytesCopied) *NumberOfBytesCopied = 0;
        return STATUS_SUCCESS;
    }

    // Alokasikan transit buffer di NonPagedPool (Maksimal 64KB per chunk)
    // Memori NonPagedPool (0xC0000000+) terlihat identik di SELURUH CR3 proses!
    AllocSize = min(BufferSize, 64 * 1024);
    KernelBuffer = UlAllocatePoolWithTag(NonPagedPool, AllocSize, 'pCmM');
    if (!KernelBuffer)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    while (BytesRemaining > 0)
    {
        SIZE_T CurrentChunk = min(BytesRemaining, AllocSize);

        if (SourceProcess != CurrentProcess)
        {
            PtAttachProcess((PKPROCESS)SourceProcess);
        }

        RtlCopyMemory(KernelBuffer, SrcPtr, CurrentChunk);

        if (SourceProcess != CurrentProcess)
        {
            PtDetachProcess();
        }

        if (TargetProcess != CurrentProcess)
        {
            PtAttachProcess((PKPROCESS)TargetProcess);
        }

        RtlCopyMemory(DstPtr, KernelBuffer, CurrentChunk);

        if (TargetProcess != CurrentProcess)
        {
            PtDetachProcess();
        }

        SrcPtr += CurrentChunk;
        DstPtr += CurrentChunk;
        BytesRemaining -= CurrentChunk;
        TotalCopied += CurrentChunk;
    }

    UlFreePool(KernelBuffer);

    if (NumberOfBytesCopied)
    {
        *NumberOfBytesCopied = TotalCopied;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaAllocateVirtualMemory(
    IN HANDLE ProcessHandle,
    IN OUT PVOID *UBaseAddress,
    IN ULONG_PTR ZeroBits,
    IN OUT PSIZE_T URegionSize,
    IN ULONG AllocationType,
    IN ULONG Protect
)
{
    PEPROCESS Process = NULL;
    PMM_VAD Vad = NULL, FoundVad = NULL;
    VEASTATUS Status = STATUS_SUCCESS;
    PVOID PBaseAddress = NULL;
    SIZE_T PRegionSize = 0;
    ULONG_PTR StartingAddress = 0, EndingAddress = 0;
    ULONG PageCount = 0;
    ULONG ProtectionMask = 0;
    BOOLEAN Attached = FALSE;
    PEPROCESS CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    /* 1. Validasi Parameter Dasar */
    if (!UBaseAddress || !URegionSize)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (ZeroBits > 21)
    {
        return STATUS_INVALID_PARAMETER_3;
    }

    if (AllocationType & ~(MEM_COMMIT | MEM_RESERVE | MEM_RESET | MEM_TOP_DOWN | MEM_LARGE_PAGES))
    {
        return STATUS_INVALID_PARAMETER_5;
    }

    if (!(AllocationType & (MEM_COMMIT | MEM_RESERVE | MEM_RESET)))
    {
        return STATUS_INVALID_PARAMETER_5;
    }

    /* 2. Konversi Proteksi ke Internal MM Mask */
    ProtectionMask = MiMakeProtectionMask(Protect);
    if (ProtectionMask == MM_INVALID_PROTECTION)
    {
        return STATUS_INVALID_PAGE_PROTECTION;
    }

    /* 3. Salin Parameter Input dengan Aman sesuai PreviousMode */
    if (PreviousMode == UserMode)
    {
        if ((ULONG_PTR)UBaseAddress >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            (ULONG_PTR)URegionSize  >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        _VEA_TRY
        {
            PBaseAddress = *UBaseAddress;
            PRegionSize  = *URegionSize;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return GetExceptionCode();
        }
        _VEA_END;
    }
    else
    {
        PBaseAddress = *UBaseAddress;
        PRegionSize  = *URegionSize;
    }

    if (PRegionSize == 0)
    {
        return STATUS_INVALID_PARAMETER_4;
    }

    /* Pastikan alokasi tetap berada di dalam User Space */
    if ((ULONG_PTR)PBaseAddress > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
    {
        return STATUS_INVALID_PARAMETER_2;
    }

    if (((ULONG_PTR)MM_HIGHEST_USER_ADDRESS + 1 - (ULONG_PTR)PBaseAddress) < PRegionSize)
    {
        return STATUS_INVALID_PARAMETER_4;
    }

    /* 4. Dapatkan Object EPROCESS & Attach CR3 jika Beda Proses */
    if (ProcessHandle == NtCurrentProcess() || ProcessHandle == (HANDLE)-1)
    {
        Process = CurrentProcess;
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_VM_OPERATION,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&Process
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    if (!Process)
    {
        return STATUS_INVALID_HANDLE;
    }

    if (CurrentProcess != Process)
    {
        PtAttachProcess((PKPROCESS)Process);
        Attached = TRUE;
    }

    /* -----------------------------------------------------------------
     * JALUR A: RESERVATION BARU (PBaseAddress == NULL Atau MEM_RESERVE)
     * ----------------------------------------------------------------- */
    if (!PBaseAddress || (AllocationType & MEM_RESERVE))
    {
        Vad = MmpAllocateVadNode();
        if (!Vad)
        {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            goto Exit;
        }

        Vad->u.VadFlags.Protection    = ProtectionMask;
        Vad->u.VadFlags.MemCommit     = (AllocationType & MEM_COMMIT) ? 1 : 0;
        Vad->u.VadFlags.PrivateMemory = 1;
        Vad->u.VadFlags.VadType       = 0;
        Vad->ControlArea              = NULL;

        if (!PBaseAddress)
        {
            PRegionSize = ALIGN_UP_BY(PRegionSize, PAGE_SIZE);
            PageCount = (ULONG)(PRegionSize >> PAGE_SHIFT);

            Status = MmpInsertVadAnywhere(
                &Process->VadRoot,
                &Process->VadLock,
                Vad,
                PageCount,
                MM_LOWEST_USER_VPN,
                MM_HIGHEST_USER_VPN + 1,
                MM_VAD_ALIGN_64K
            );

            if (!VEA_SUCCESS(Status))
            {
                MmpFreeVadNode(Vad);
                goto Exit;
            }

            StartingAddress = (ULONG_PTR)Vad->StartingVpn << PAGE_SHIFT;
        }
        else
        {
            StartingAddress = PAGE_ALIGN_DOWN((ULONG_PTR)PBaseAddress);
            EndingAddress   = PAGE_ROUND_UP((ULONG_PTR)PBaseAddress + PRegionSize) - 1;

            Vad->StartingVpn = StartingAddress >> PAGE_SHIFT;
            Vad->EndingVpn   = EndingAddress >> PAGE_SHIFT;
            PageCount        = (Vad->EndingVpn - Vad->StartingVpn) + 1;
            PRegionSize      = PageCount << PAGE_SHIFT;

            Status = MmpInsertVadAt(&Process->VadRoot, &Process->VadLock, Vad);

            if (!VEA_SUCCESS(Status))
            {
                MmpFreeVadNode(Vad);
                goto Exit;
            }
        }

        if (AllocationType & MEM_COMMIT)
        {
            for (ULONG_PTR va = StartingAddress; va <= StartingAddress + PRegionSize - 1; va += PAGE_SIZE)
            {
                if (MmpEnsurePageTable(va))
                {
                    PMMPTE Pte = MiAddressToPte(va);
                    if (Pte->Hard.Valid && (Pte->Hard.PageFrameNumber < 256))
                    {
                        MI_ERASE_PTE(Pte);
                        MMI_INVALIDATE_TLB(va);
                    }
                }
            }
        }

        Status = STATUS_SUCCESS;
        goto Exit;
    }

    /* -----------------------------------------------------------------
     * JALUR B: COMMIT PADA VAD YANG SUDAH DI-RESERVE SEBELUMNYA
     * ----------------------------------------------------------------- */
    StartingAddress = PAGE_ALIGN_DOWN((ULONG_PTR)PBaseAddress);
    EndingAddress   = PAGE_ROUND_UP((ULONG_PTR)PBaseAddress + PRegionSize) - 1;
    PRegionSize     = (EndingAddress - StartingAddress) + 1;

    FoundVad = MmpFindOverlappingVad(
        &Process->VadRoot,
        StartingAddress >> PAGE_SHIFT,
        EndingAddress >> PAGE_SHIFT
    );

    if (!FoundVad)
    {
        Status = STATUS_CONFLICTING_ADDRESSES;
        goto Exit;
    }

    if ((StartingAddress >> PAGE_SHIFT) < FoundVad->StartingVpn ||
        (EndingAddress >> PAGE_SHIFT) > FoundVad->EndingVpn)
    {
        Status = STATUS_CONFLICTING_ADDRESSES;
        goto Exit;
    }

    FoundVad->u.VadFlags.MemCommit = 1;
    FoundVad->u.VadFlags.Protection = ProtectionMask;

    for (ULONG_PTR va = StartingAddress; va <= EndingAddress; va += PAGE_SIZE)
    {
        if (MmpEnsurePageTable(va))
        {
            PMMPTE Pte = MiAddressToPte(va);
            if (Pte->Hard.Valid && (Pte->Hard.PageFrameNumber < 256))
            {
                MI_ERASE_PTE(Pte);
                MMI_INVALIDATE_TLB(va);
            }
        }
    }

    Status = STATUS_SUCCESS;

Exit:
    /* Kembalikan CR3 ke proses pemanggil (smss.elf) SEBELUM menyentuh pointer output */
    if (Attached)
    {
        PtDetachProcess();
    }

    if (Process && ProcessHandle != NtCurrentProcess() && ProcessHandle != (HANDLE)-1)
    {
        ObDereferenceObject(Process);
    }

    /* Tulis kembali hasil alokasi ke buffer pemanggil jika sukses */
    if (VEA_SUCCESS(Status))
    {
        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                *UBaseAddress = (PVOID)StartingAddress;
                *URegionSize  = PRegionSize;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Status = GetExceptionCode();
            }
            _VEA_END;
        }
        else
        {
            *UBaseAddress = (PVOID)StartingAddress;
            *URegionSize  = PRegionSize;
        }
    }

    return Status;
}

VEASTATUS
VEAPI
VeaReadVirtualMemory(
    IN HANDLE ProcessHandle,
    IN PVOID BaseAddress,
    OUT PVOID Buffer,
    IN SIZE_T NumberOfBytesToRead,
    OUT PSIZE_T NumberOfBytesRead OPTIONAL
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PEPROCESS TargetProcess = NULL;
    VEASTATUS Status = STATUS_SUCCESS;
    SIZE_T BytesRead = 0;

    // 1. Validasi Pointer & Bound Checking untuk User Mode Callers
    if (PreviousMode != KernelMode)
    {
        // Cegah Integer Overflow & Pembacaan ke Area Kernel (>= 0xC0000000)
        if ((((ULONG_PTR)BaseAddress + NumberOfBytesToRead) < (ULONG_PTR)BaseAddress) ||
            (((ULONG_PTR)Buffer + NumberOfBytesToRead) < (ULONG_PTR)Buffer) ||
            (((ULONG_PTR)BaseAddress + NumberOfBytesToRead) > 0xC0000000) ||
            (((ULONG_PTR)Buffer + NumberOfBytesToRead) > 0xC0000000))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    if (NumberOfBytesToRead == 0)
    {
        if (NumberOfBytesRead) *NumberOfBytesRead = 0;
        return STATUS_SUCCESS;
    }

    // 2. Dapatkan Object EPROCESS Target dari Handle Table
    if (ProcessHandle == NtCurrentProcess() || ProcessHandle == (HANDLE)-1)
    {
        TargetProcess = (PEPROCESS)PtGetCurrentProcess();
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_VM_READ,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&TargetProcess
        );
        if (!VEA_SUCCESS(Status)) return Status;
    }

    // 3. Eksekusi Pembacaan Memori
    // Source: TargetProcess (BaseAddress) -> Target: CurrentProcess (Buffer)
    Status = MmCopyVirtualMemory(
        TargetProcess,
        BaseAddress,
        (PEPROCESS)PtGetCurrentProcess(),
        Buffer,
        NumberOfBytesToRead,
        PreviousMode,
        &BytesRead
    );

    if (ProcessHandle != NtCurrentProcess() && ProcessHandle != (HANDLE)-1)
    {
        ObDereferenceObject(TargetProcess);
    }

    if (VEA_SUCCESS(Status) && NumberOfBytesRead)
    {
        *NumberOfBytesRead = BytesRead;
    }

    return Status;
}

VEASTATUS
VEAPI
VeaWriteVirtualMemory(
    IN HANDLE ProcessHandle,
    IN PVOID BaseAddress,
    IN PVOID Buffer,
    IN SIZE_T NumberOfBytesToWrite,
    OUT PSIZE_T NumberOfBytesWritten OPTIONAL
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PEPROCESS TargetProcess = NULL;
    VEASTATUS Status = STATUS_SUCCESS;
    SIZE_T BytesWritten = 0;

    // 1. Validasi Pointer & Bound Checking untuk User Mode Callers
    if (PreviousMode != KernelMode)
    {
        // Cegah Integer Overflow & Penulisan ke Area Kernel (>= 0xC0000000)
        if ((((ULONG_PTR)BaseAddress + NumberOfBytesToWrite) < (ULONG_PTR)BaseAddress) ||
            (((ULONG_PTR)Buffer + NumberOfBytesToWrite) < (ULONG_PTR)Buffer) ||
            (((ULONG_PTR)BaseAddress + NumberOfBytesToWrite) > 0xC0000000) ||
            (((ULONG_PTR)Buffer + NumberOfBytesToWrite) > 0xC0000000))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    if (NumberOfBytesToWrite == 0)
    {
        if (NumberOfBytesWritten) *NumberOfBytesWritten = 0;
        return STATUS_SUCCESS;
    }

    // 2. Dapatkan Object EPROCESS Target dari Handle Table
    if (ProcessHandle == NtCurrentProcess() || ProcessHandle == (HANDLE)-1)
    {
        TargetProcess = (PEPROCESS)PtGetCurrentProcess();
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_VM_WRITE,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&TargetProcess
        );
        if (!VEA_SUCCESS(Status)) return Status;
    }

    // 3. Eksekusi Penulisan Memori
    // Source: CurrentProcess (Buffer) -> Target: TargetProcess (BaseAddress)
    Status = MmCopyVirtualMemory(
        (PEPROCESS)PtGetCurrentProcess(),
        Buffer,
        TargetProcess,
        BaseAddress,
        NumberOfBytesToWrite,
        PreviousMode,
        &BytesWritten
    );

    if (ProcessHandle != NtCurrentProcess() && ProcessHandle != (HANDLE)-1)
    {
        ObDereferenceObject(TargetProcess);
    }

    if (VEA_SUCCESS(Status) && NumberOfBytesWritten)
    {
        *NumberOfBytesWritten = BytesWritten;
    }

    return Status;
}

static
VOID
VEAPI
MmpUnmapAndFreePageRange(
    IN ULONG_PTR StartVa,
    IN ULONG_PTR EndVa
)
{
    for (ULONG_PTR va = StartVa; va <= EndVa; va += PAGE_SIZE)
    {
        PMMPDE Pde = MiAddressToPde(va);
        if (!Pde->Hard.Valid) continue;

        PMMPTE Pte = MiAddressToPte(va);
        if (Pte->Hard.Valid)
        {
            ULONG PhysPage = Pte->Hard.PageFrameNumber << PAGE_SHIFT;

            MI_ERASE_PTE(Pte);
            MMI_INVALIDATE_TLB(va);
            MmFreePhysicalPage(PhysPage);
        }
        else if (Pte->Long != 0)
        {
            MI_ERASE_PTE(Pte);
            MMI_INVALIDATE_TLB(va);
        }
    }
}

VEASTATUS
VEAPI
VeaFreeVirtualMemory(
    IN HANDLE ProcessHandle,
    IN OUT PVOID *UBaseAddress,
    IN OUT PSIZE_T URegionSize,
    IN ULONG FreeType
)
{
    PEPROCESS Process = NULL;
    PMM_VAD Vad = NULL, NewVad = NULL;
    VEASTATUS Status = STATUS_SUCCESS;
    PVOID PBaseAddress = NULL;
    SIZE_T PRegionSize = 0;
    ULONG_PTR StartingAddress = 0, EndingAddress = 0;
    ULONG_PTR StartVpn = 0, EndVpn = 0;
    BOOLEAN Attached = FALSE;
    KIRQL OldIrql;
    PEPROCESS CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    /* 1. Validasi Parameter FreeType (Harus MEM_RELEASE atau MEM_DECOMMIT secara eksklusif) */
    if ((FreeType != MEM_RELEASE && FreeType != MEM_DECOMMIT) || (FreeType == (MEM_RELEASE | MEM_DECOMMIT)))
    {
        return STATUS_INVALID_PARAMETER_4;
    }

    if (!UBaseAddress || !URegionSize)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PBaseAddress = *UBaseAddress;
    PRegionSize = *URegionSize;

    /* MEM_RELEASE wajib menentukan RegionSize 0 (Free All) atau BaseAddress yang valid */
    if ((FreeType & MEM_RELEASE) && (PRegionSize == 0) && (PBaseAddress == NULL))
    {
        return STATUS_INVALID_PARAMETER_2;
    }

    /* Validasi rentang alamat User Space (< 0xC0000000) */
    if ((ULONG_PTR)PBaseAddress >= 0xC0000000)
    {
        return STATUS_INVALID_PARAMETER_2;
    }

    if ((0xC0000000 - (ULONG_PTR)PBaseAddress) < PRegionSize)
    {
        return STATUS_INVALID_PARAMETER_3;
    }

    /* 2. Dapatkan Object EPROCESS & Attach CR3 jika Beda Proses */
    if (ProcessHandle == NtCurrentProcess() || ProcessHandle == (HANDLE)-1)
    {
        Process = CurrentProcess;
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_VM_OPERATION,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&Process
        );
        if (!VEA_SUCCESS(Status)) return Status;
    }

    if (CurrentProcess != Process)
    {
        PtAttachProcess((PKPROCESS)Process);
        Attached = TRUE;
    }

    /* 3. Hitung Alamat Awal & Cari Node VAD yang Menaunginya */
    StartingAddress = PAGE_ALIGN_DOWN((ULONG_PTR)PBaseAddress);
    StartVpn = StartingAddress >> PAGE_SHIFT;

    KsAcquireSpinLock(&Process->VadLock, &OldIrql);
    Vad = MmpFindVadByVpn(Process->VadRoot.Root, StartVpn);
    KsReleaseSpinLock(&Process->VadLock, OldIrql);

    if (!Vad)
    {
        DPRINT("[MM/FREE] ERROR: No VAD found at address 0x%08X!\n", StartingAddress);
        Status = STATUS_MEMORY_NOT_ALLOCATED;
        goto Exit;
    }

    /* Memori yang bisa di-free via API ini wajib Private Memory & Bukan VAD Terproteksi */
    if (!Vad->u.VadFlags.PrivateMemory || Vad->u.VadFlags.NoChange)
    {
        DPRINT("[MM/FREE] ERROR: Cannot free protected or section-backed VAD!\n");
        Status = STATUS_UNABLE_TO_DELETE_SECTION;
        goto Exit;
    }

    // =========================================================================
    // JALUR A: MEM_DECOMMIT (Membebaskan RAM Fisik, Tapi VAD Tetap Ada)
    // =========================================================================
    if (FreeType & MEM_DECOMMIT)
    {
        if (PRegionSize == 0)
        {
            if (StartVpn != Vad->StartingVpn)
            {
                Status = STATUS_FREE_VM_NOT_AT_BASE;
                goto Exit;
            }
            EndingAddress = (Vad->EndingVpn << PAGE_SHIFT) | (PAGE_SIZE - 1);
        }
        else
        {
            EndingAddress = PAGE_ROUND_UP((ULONG_PTR)PBaseAddress + PRegionSize) - 1;
        }

        EndVpn = EndingAddress >> PAGE_SHIFT;
        if (EndVpn > Vad->EndingVpn)
        {
            Status = STATUS_UNABLE_TO_FREE_VM;
            goto Exit;
        }

        if (RtlRawStringEqual((PCHAR)Process->ImageFileName, "VeaLogon.elf") &&
            ((EndingAddress - StartingAddress) + 1) == 0x10000)
        {
            DPRINT("[TRAP/64K-FREE] Base=0x%08X\n", StartingAddress);
            __asm__ volatile("int3");
        }

        MmpUnmapAndFreePageRange(StartingAddress, EndingAddress);

        PRegionSize = (EndingAddress - StartingAddress) + 1;
        *UBaseAddress = (PVOID)StartingAddress;
        *URegionSize = PRegionSize;
        Status = STATUS_SUCCESS;
        goto Exit;
    }

    // =========================================================================
    // JALUR B: MEM_RELEASE (Membebaskan Virtual Address & Menghapus/Memotong VAD)
    // =========================================================================
    if (FreeType & MEM_RELEASE)
    {
        PMM_VAD VadToFree = NULL;

        if (PRegionSize != 0)
        {
            EndingAddress = PAGE_ROUND_UP((ULONG_PTR)PBaseAddress + PRegionSize) - 1;
            EndVpn = EndingAddress >> PAGE_SHIFT;
        }

        /* Pre-alokasi NewVad di luar spinlock kalau kemungkinan butuh middle split */
        PMM_VAD SpareVad = NULL;
        if (PRegionSize != 0)
        {
            SpareVad = MmpAllocateVadNode();
        }

        KsAcquireSpinLock(&Process->VadLock, &OldIrql);

        Vad = MmpFindVadByVpn(Process->VadRoot.Root, StartVpn);
        if (!Vad)
        {
            KsReleaseSpinLock(&Process->VadLock, OldIrql);
            if (SpareVad) MmpFreeVadNode(SpareVad);
            Status = STATUS_MEMORY_NOT_ALLOCATED;
            goto Exit;
        }

        if (!Vad->u.VadFlags.PrivateMemory || Vad->u.VadFlags.NoChange)
        {
            KsReleaseSpinLock(&Process->VadLock, OldIrql);
            if (SpareVad) MmpFreeVadNode(SpareVad);
            Status = STATUS_UNABLE_TO_DELETE_SECTION;
            goto Exit;
        }

        if (PRegionSize == 0)
        {
            if (StartVpn != Vad->StartingVpn)
            {
                KsReleaseSpinLock(&Process->VadLock, OldIrql);
                Status = STATUS_FREE_VM_NOT_AT_BASE;
                goto Exit;
            }

            StartingAddress = Vad->StartingVpn << PAGE_SHIFT;
            EndingAddress = (Vad->EndingVpn << PAGE_SHIFT) | (PAGE_SIZE - 1);

            RtlDeleteElementAvl(&Process->VadRoot, (PRTL_BALANCED_NODE)Vad);
            VadToFree = Vad;
        }
        else
        {
            if (EndVpn > Vad->EndingVpn)
            {
                KsReleaseSpinLock(&Process->VadLock, OldIrql);
                if (SpareVad) MmpFreeVadNode(SpareVad);
                Status = STATUS_UNABLE_TO_FREE_VM;
                goto Exit;
            }

            if (StartVpn == Vad->StartingVpn && EndVpn == Vad->EndingVpn)
            {
                RtlDeleteElementAvl(&Process->VadRoot, (PRTL_BALANCED_NODE)Vad);
                VadToFree = Vad;
            }
            else if (StartVpn == Vad->StartingVpn)
            {
                Vad->StartingVpn = EndVpn + 1;
            }
            else if (EndVpn == Vad->EndingVpn)
            {
                Vad->EndingVpn = StartVpn - 1;
            }
            else
            {
                if (!SpareVad)
                {
                    KsReleaseSpinLock(&Process->VadLock, OldIrql);
                    Status = STATUS_INSUFFICIENT_RESOURCES;
                    goto Exit;
                }

                SpareVad->StartingVpn   = EndVpn + 1;
                SpareVad->EndingVpn     = Vad->EndingVpn;
                SpareVad->u.LongFlags   = Vad->u.LongFlags;
                SpareVad->u2.LongFlags2 = Vad->u2.LongFlags2;
                SpareVad->ControlArea   = NULL;

                Vad->EndingVpn = StartVpn - 1;
                RtlInsertElementAvl(&Process->VadRoot, (PRTL_BALANCED_NODE)SpareVad);
                SpareVad = NULL; /* Sudah masuk tree */
            }
        }

        KsReleaseSpinLock(&Process->VadLock, OldIrql);

        if (SpareVad) MmpFreeVadNode(SpareVad);

        /* Sekarang region VA sudah resmi lepas dari VadRoot; baru unmap halaman fisiknya */
        MmpUnmapAndFreePageRange(StartingAddress, EndingAddress);

        if (VadToFree)
        {
            MmpFreeVadNode(VadToFree);
        }

        PRegionSize = (EndingAddress - StartingAddress) + 1;
        *UBaseAddress = (PVOID)StartingAddress;
        *URegionSize = PRegionSize;
        Status = STATUS_SUCCESS;
    }

Exit:
    if (Attached)
    {
        PtDetachProcess();
    }

    if (Process && ProcessHandle != NtCurrentProcess() && ProcessHandle != (HANDLE)-1)
    {
        ObDereferenceObject(Process);
    }

    return Status;
}

/* EOF */