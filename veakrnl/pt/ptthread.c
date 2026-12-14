#include <veakrnl.h>

ULONG PtUniqueThreadId = 0x10;
extern KRUNQUEUE PtRunQueue[MAX_CPU];

VOID
VEAPI
PtEnqueueThreadCfs(
    PKRUNQUEUE RunQueue, 
    PKTHREAD Thread
);

VOID
VEAPI
PtpExitThread(
    VEASTATUS ExitStatus
);

ULONG
VEAPI
PtCounterUniqueThreadId(VOID)
{
    PtUniqueThreadId += 4;
    return PtUniqueThreadId;
}

static inline VOID
PtpInitializeThreadFpuState(
    IN PKTHREAD Thread
)
{
    ULONG_PTR RawAddr = (ULONG_PTR)Thread->FxSaveBuffer;
    Thread->FxSaveArea = (PFXSAVE_FORMAT)((RawAddr + 15) & ~15UL);

    RtlZeroMemory(Thread->FxSaveArea, sizeof(FXSAVE_FORMAT));
    Thread->FxSaveArea->ControlWord = 0x037F;     /* Default x87 FCW (mask all exceptions) */
    Thread->FxSaveArea->TagWord     = 0x00;       /* Abridged FTW */
    Thread->FxSaveArea->MxCsr       = 0x00001F80; /* Default SSE MXCSR (mask all exceptions) */
}

VOID
VEAPI
PtpTerminateThreadApc(
    IN PKAPC Apc,
    IN OUT PKNORMAL_ROUTINE *NormalRoutine,
    IN OUT PVOID *NormalContext,
    IN OUT PVOID *SystemArgument1,
    IN OUT PVOID *SystemArgument2
)
{
    VEASTATUS ExitStatus = (VEASTATUS)(ULONG_PTR)(*SystemArgument1);

    DPRINT("[APC/TERM] Thread %p (%s) executing PtpTerminateThreadApc!\n",
       PtGetCurrentThread(), ((PEPROCESS)PtGetCurrentProcess())->ImageFileName);

    UNREFERENCED_PARAMETER(NormalRoutine);
    UNREFERENCED_PARAMETER(NormalContext);
    UNREFERENCED_PARAMETER(SystemArgument2);

    /* Bebaskan struktur KAPC yang dialokasikan saat antre */
    UlFreePool(Apc);

    /* Sekarang kita sudah berada di konteks thread target, aman untuk exit! */
    PtpExitThread(ExitStatus);
}

VOID
VEAPI
PiThreadStartup(VOID)
{
    PKTHREAD Thread = PtGetCurrentThread();
    PKSTART_FRAME StartFrame = (PKSTART_FRAME)((ULONG_PTR)Thread->KernelStack + sizeof(KSWITCH_FRAME));

    KeLowerIrql(PASSIVE_LEVEL);

    if (StartFrame->UserThread)
    {
        if (StartFrame->SystemRoutine)
        {
            StartFrame->SystemRoutine(StartFrame->StartRoutine, StartFrame->StartContext);
        }

        RiServiceExit(Thread->TrapFrame);
    }
    else
    {
        if (StartFrame->SystemRoutine)
        {
            StartFrame->SystemRoutine(StartFrame->StartRoutine, StartFrame->StartContext);
        }
        else if (StartFrame->StartRoutine)
        {
            StartFrame->StartRoutine(StartFrame->StartContext);
        }

        // PROTEKSI INTEGRITAS KERNEL:
        // System Thread TIDAK BOLEH melakukan return! Jika return, hentikan sistem dengan BugCheck.
        KsBugCheckEx(
            ABNORMAL_SYSTEM_THREAD_TERMINATION,
            (ULONG_PTR)StartFrame->StartRoutine,
            (ULONG_PTR)Thread,
            0,
            0
        );
    }
}

VOID
VEAPI
PtpSystemThreadStartup(
    IN PKSTART_ROUTINE StartRoutine,
    IN PVOID StartContext
)
{

    KeLowerIrql(PASSIVE_LEVEL);

    if (StartRoutine)
    {
        StartRoutine(StartContext);
    }

    PtpExitThread(STATUS_SUCCESS);
}

VOID
VEAPI
PtpUserThreadStartup(
    IN PKSTART_ROUTINE StartRoutine,
    IN PVOID StartContext
)
{
    PETHREAD Thread = (PETHREAD)PtGetCurrentThread();
    PKTRAP_FRAME TrapFrame;
    BOOLEAN DeadThread = FALSE;
    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(StartContext);

    KeLowerIrql(PASSIVE_LEVEL);

    if (Thread->Settings.DeadThread)
    {
        DeadThread = TRUE;
    }

    // Ambil TrapFrame yang sudah dialokasikan di puncak Kernel Stack (bukan InitialStack!)
    TrapFrame = Thread->Tcb.TrapFrame;
    if (!TrapFrame)
    {
        TrapFrame = (PKTRAP_FRAME)((ULONG_PTR)Thread->Tcb.InitialStack - sizeof(KTRAP_FRAME));
        Thread->Tcb.TrapFrame = TrapFrame;
    }

    // Pastikan target akhir setelah LdrpInit (VzContinue) mengarah ke e_entry ELF (StartRoutine)
    if (StartRoutine)
    {
        TrapFrame->Eip = (ULONG_PTR)StartRoutine;
        TrapFrame->Eax = (ULONG_PTR)StartRoutine;
    }
    TrapFrame->PreviousPreviousMode = UserMode;

    if (!DeadThread)
    {
        OldIrql = KeRaiseIrql(APC_LEVEL);

        KsiInitializeUserApc(
            TrapFrame,
            PtpSystemSoEntryPoint,
            NULL,
            PtpSystemSoBase,
            NULL
        );

        KeLowerIrql(OldIrql);
    }
    else
    {
        PtpTerminateThread(Thread, STATUS_THREAD_IS_TERMINATING, TRUE);
    }

    // WAJIB: Terjun ke Ring 3 via KsiFastCallExitHandler (jangan return ke PiThreadStartup!)
    RiServiceExit(TrapFrame);
}


VOID
VEAPI
PtpExitThread(
    VEASTATUS ExitStatus
)
{
    PKTHREAD KThread = PtGetCurrentThread();
    if (!KThread)
    {
        // Safety net jika dipanggil di luar konteks thread valid
        for (;;) { __Halt(); }
    }

    PETHREAD CurrentThread = CONTAINING_RECORD(KThread, ETHREAD, Tcb);
    PEPROCESS ParentProcess = NULL;
    BOOLEAN ProcessExiting = FALSE;
    ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

    CurrentThread->ExitStatus = ExitStatus;
    CurrentThread->Settings.DeadThread = TRUE;

    BOOLEAN WasInProcessList = !IsListEmpty(&CurrentThread->ThreadListEntry);
    if (WasInProcessList)
    {
        RemoveEntryList(&CurrentThread->ThreadListEntry);
        InitializeListHead(&CurrentThread->ThreadListEntry);
    }
    PtpRestoreInterrupts(Flags);

    KsSignalDispatcherObject(&CurrentThread->Tcb.Dispatcher);

    if (CurrentThread->Tcb.ApcState.Process)
    {
        ParentProcess = CONTAINING_RECORD(
            CurrentThread->Tcb.ApcState.Process,
            EPROCESS,
            Pcb
        );

        if (WasInProcessList &&
            InterlockedDecrement((PLONG)&ParentProcess->ActiveThreads) == 0)
        {
            if (ParentProcess->ExitStatus == STATUS_PENDING)
            {
                ParentProcess->ExitStatus = ExitStatus;
            }
            ParentProcess->Settings.ProcessDelete = TRUE;
            ProcessExiting = TRUE;
        }
    }

    if ((ULONG_PTR)CurrentThread->Tcb.ServiceTable == (ULONG_PTR)KsServiceTableDescriptorShadow &&
        PtpVeapiCallouts.ThreadCallout != NULL)
    {
        PtpVeapiCallouts.ThreadCallout((PETHREAD)CurrentThread, VeapiThreadCalloutExit);
    }

    if (ProcessExiting &&
        ParentProcess != PtSystemProcess &&
        PtpVeapiCallouts.ProcessCallout != NULL)
    {
        VEASTATUS CalloutStatus = PtpVeapiCallouts.ProcessCallout(ParentProcess, FALSE);
        if (!VEA_SUCCESS(CalloutStatus))
        {
            DPRINT("Process exit callout failed for %p: 0x%x\n", ParentProcess, CalloutStatus);
        }
    }

    DPRINT("[EXIT-1] Start PtpExitThread Tid=%p ProcRef=%ld ThdRef=%ld\n",
           CurrentThread->Cid.UniqueThread,
           OBJECT_TO_OBJECT_HEADER(ParentProcess)->ReferenceCount,
           OBJECT_TO_OBJECT_HEADER(CurrentThread)->ReferenceCount);

    if (ProcessExiting)
    {
        KIRQL ListIrql;
        HANDLE Pid;

        /* Tahan referensi agar EPROCESS tidak di-free saat UlDestroyHandle */
        ObReferenceObject(ParentProcess);

        PtpRemoveProcessFromJob(ParentProcess);

        /* Cabut dari daftar proses aktif begitu thread terakhir exit */
        ListIrql = KsAcquireDispatcherLock();
        if (!IsListEmpty(&ParentProcess->ActiveProcessLinks) &&
            ParentProcess->ActiveProcessLinks.Flink != NULL)
        {
            RemoveEntryList(&ParentProcess->ActiveProcessLinks);
            InitializeListHead(&ParentProcess->ActiveProcessLinks);
        }
        KsReleaseDispatcherLock(ListIrql);

        /* Simpan & nol-kan UniqueProcessId sebelum entry CID dihancurkan */
        Pid = ParentProcess->UniqueProcessId;
        ParentProcess->UniqueProcessId = NULL;
        if (Pid)
        {
            UlDestroyHandle(PtpCidTable, Pid);
        }

        DPRINT("[EXIT-2] After Cid Destroy ProcRef=%ld\n",
               OBJECT_TO_OBJECT_HEADER(ParentProcess)->ReferenceCount);

        KsSignalDispatcherObject(&ParentProcess->Pcb.Dispatcher);

        /* Pindah CR3 ke SystemProcess sebelum melepas ref terakhir ParentProcess */
        if (ParentProcess != PtSystemProcess)
        {
            ULONG_PTR SwapFlags = PtpSaveAndDisableInterrupts();
            CurrentThread->Tcb.ApcState.Process = &PtSystemProcess->Pcb;
            __WriteCR3(PtSystemProcess->Pcb.DirectoryTableBase);
            PtpRestoreInterrupts(SwapFlags);
        }
        
        ObDereferenceObject(ParentProcess);
    }

    /* Tahan 1 referensi untuk PtpReaperThreadRoutine sebelum CID table melepas referensinya */
    ObReferenceObject(CurrentThread);
    if (CurrentThread->Cid.UniqueThread)
    {
        UlDestroyHandle(PtpCidTable, CurrentThread->Cid.UniqueThread);
        CurrentThread->Cid.UniqueThread = NULL;
    }

    DPRINT("[EXIT-3] Pushing to Reaper ThdRef=%ld\n",
           OBJECT_TO_OBJECT_HEADER(CurrentThread)->ReferenceCount);

    Flags = PtpSaveAndDisableInterrupts();
    CurrentThread->Settings.DeadThread = TRUE;
    CurrentThread->Tcb.State = Terminated;
    InsertTailList(&PtDeadThreadListHead, &CurrentThread->ThreadListEntry);
    PtYieldThread();
    PtpRestoreInterrupts(Flags);

    for (;;)
    {
        __Halt();
    }
}

VOID
VEAPI
PiInitializeThread(
    IN PKTHREAD Thread,
    IN PVOID KernelStack,
    IN PVOID InitialStack,
    IN PVOID StackLimit,
    IN CHAR Priority
)
{
    RtlZeroMemory(Thread, sizeof(KTHREAD));

    Thread->Dispatcher.Type = ThreadObject;
    Thread->Dispatcher.Size = sizeof(KTHREAD) / sizeof(ULONG);
    Thread->Dispatcher.SignalState = 0;
    InitializeListHead(&Thread->Dispatcher.WaitListHead);

    Thread->KernelStack = KernelStack;
    Thread->InitialStack = InitialStack;
    Thread->StackLimit = StackLimit;
    Thread->Priority = Priority;
    Thread->State = Initialized;
    Thread->LargeStack = FALSE;

    Thread->ApcStatePointer[OriginalApcEnvironment] = &Thread->ApcState;
    Thread->ApcStatePointer[AttachedApcEnvironment] = &Thread->SavedApcState;
    Thread->ApcStateIndex = OriginalApcEnvironment;

    InitializeListHead(&Thread->ApcState.ApcListHead[KernelMode]);
    InitializeListHead(&Thread->ApcState.ApcListHead[UserMode]);
    InitializeListHead(&Thread->SavedApcState.ApcListHead[KernelMode]);
    InitializeListHead(&Thread->SavedApcState.ApcListHead[UserMode]);

    KsInitializeSpinlock(&Thread->ApcQueueLock);
    InitializeListHead(&Thread->MutantListHead);
    InitializeListHead(&Thread->WaitListEntry);

    Thread->ApcQueueable = TRUE;
    Thread->KernelApcDisable = 0;
    Thread->SpecialApcDisable = 0;
    Thread->Alertable = FALSE;
    Thread->WaitMode = KernelMode;

    PtpInitializeThreadFpuState(Thread);
}

PVOID
VEAPI
PtpSetupInitialThreadContext(
    IN PKTHREAD Thread,
    IN PVOID UserStack,
    IN PKSYSTEM_ROUTINE SystemRoutine,
    IN PKSTART_ROUTINE StartRoutine,
    IN PVOID StartContext,
    IN KPROCESSOR_MODE ProcessorMode
)
{
    if (ProcessorMode == UserMode)
    {
        PKUINIT_FRAME InitFrame = (PKUINIT_FRAME)((ULONG_PTR)Thread->InitialStack - sizeof(KUINIT_FRAME));
        RtlZeroMemory(InitFrame, sizeof(KUINIT_FRAME));

        // 1. Setup TrapFrame untuk Ring 3
        PKTRAP_FRAME TrapFrame = &InitFrame->TrapFrame;
        TrapFrame->SegCs = KGDT32_R3_CODE | 3;
        TrapFrame->SegDs = KGDT32_R3_DATA | 3;
        TrapFrame->SegEs = KGDT32_R3_DATA | 3;
        TrapFrame->SegFs = KGDT32_R0_PCR;
        TrapFrame->HardwareSegSs = KGDT32_R3_DATA | 3;
        TrapFrame->HardwareEsp = (ULONG)UserStack;
        TrapFrame->Eip = (ULONG)StartRoutine;
        TrapFrame->EFlags = 0x202; // IF=1
        TrapFrame->PreviousPreviousMode = UserMode;

        Thread->TrapFrame = TrapFrame;
        Thread->PreviousMode = UserMode;

        // 2. Setup StartFrame
        InitFrame->StartFrame.SystemRoutine = SystemRoutine;
        InitFrame->StartFrame.StartRoutine = StartRoutine;
        InitFrame->StartFrame.StartContext = StartContext;
        InitFrame->StartFrame.UserThread = TRUE;

        // 3. Setup Context Switch Frame
        InitFrame->CtxSwitchFrame.SwapReturnAddress = (ULONG)PiThreadStartup;
        InitFrame->CtxSwitchFrame.EFlags = 0x202;

        return &InitFrame->CtxSwitchFrame;
    }
    else
    {
        PKKINIT_FRAME InitFrame = (PKKINIT_FRAME)((ULONG_PTR)Thread->InitialStack - sizeof(KKINIT_FRAME));
        RtlZeroMemory(InitFrame, sizeof(KKINIT_FRAME));

        Thread->TrapFrame = NULL;
        Thread->PreviousMode = KernelMode;

        // 1. Setup StartFrame
        InitFrame->StartFrame.SystemRoutine = SystemRoutine;
        InitFrame->StartFrame.StartRoutine = StartRoutine;
        InitFrame->StartFrame.StartContext = StartContext;
        InitFrame->StartFrame.UserThread = FALSE;

        // 2. Setup Context Switch Frame
        InitFrame->CtxSwitchFrame.SwapReturnAddress = (ULONG)PiThreadStartup;
        InitFrame->CtxSwitchFrame.EFlags = 0x202;

        return &InitFrame->CtxSwitchFrame;
    }
}

VEASTATUS
VEAPI
PtCreateSystemThread(
    OUT PHANDLE ThreadHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN HANDLE ProcessHandle OPTIONAL,
    OUT PCLIENT_ID ClientId OPTIONAL,
    IN PKSTART_ROUTINE StartRoutine,
    IN PVOID StartContext OPTIONAL
)
{
    /* 
     * Memanggil PtpCreateThread dengan:
     * - TargetProcess = NULL (karena akan fallback ke PtSystemProcess jika ProcessHandle NULL)
     * - ThreadContext = NULL (Tanda bahwa ini System Thread, bukan User Thread)
     * - InitialTeb     = NULL (System Thread tidak membutuhkan TEB)
     * - CreateSuspended = FALSE
     */
    return PtpCreateThread(
        ThreadHandle,
        DesiredAccess,
        ObjectAttributes,
        ProcessHandle,
        NULL,               // TargetProcess (Fallback ke PtSystemProcess)
        ClientId,
        NULL,               // ThreadContext (NULL = Kernel/System Thread)
        NULL,               // InitialTeb
        FALSE,              // CreateSuspended
        StartRoutine,
        StartContext
    );
}

PETHREAD
VEAPI
PtCreateSystemThreadForMainProcess(
    IN PKSTART_ROUTINE StartRoutine,
    IN PVOID StartContext,
    IN POOL_TYPE PoolType
)
{
    UNREFERENCED_PARAMETER(PoolType); // PoolType sudah dialokasikan otomatis oleh PtpInitThread

    HANDLE ThreadHandle;
    VEASTATUS Status;
    PETHREAD Thread = NULL;

    Status = PtCreateSystemThread(
        &ThreadHandle,
        THREAD_ALL_ACCESS,
        NULL,
        NULL,                               // ProcessHandle NULL -> default ke PtSystemProcess
        NULL,                               // ClientId
        StartRoutine,
        StartContext
    );

    if (VEA_SUCCESS(Status))
    {
        // Dapatkan pointer PETHREAD dari Handle
        Status = ObReferenceObjectByHandle(
            ThreadHandle,
            THREAD_ALL_ACCESS,
            PtEthreadType,
            KernelMode,
            (PVOID*)&Thread
        );

        // Tutup handle lokal kernel setelah pointer objek di-reference
        VeaClose(ThreadHandle);

        if (!VEA_SUCCESS(Status))
        {
            return NULL;
        }
    }

    return Thread;
}

VOID
VEAPI
PtInitializeHandBuildThread(
    IN PKTHREAD InitialThread, 
    IN PKPROCESS Process,
    IN PVOID StackBase, 
    IN ULONG StackSize, 
    IN PVOID StartAddress
)
{
    // 1. Setup Stack Boundaries
    InitialThread->InitialStack = (PVOID)((PUCHAR)StackBase + StackSize);
    InitialThread->StackLimit = StackBase;
    
    InitialThread->ContextSwitches = 0;
    InitialThread->Priority = 0;
    InitialThread->State = Running; 
    InitialThread->TrapFrame = NULL;
    InitialThread->Queue = NULL;
    InitialThread->ServiceTable = KsServiceTableDescriptor;
    InitializeListHead(&InitialThread->MutantListHead);
    InitialThread->Irql = PASSIVE_LEVEL;
    KsInitializeTimer(&InitialThread->Timer);
    InitializeListHead(&InitialThread->WaitListEntry);

    // 2. Attach ke Process
    InitialThread->ApcState.Process = Process;

    if (Process && IsListEmpty(&InitialThread->WaitListEntry))
    {
        InsertTailList(&Process->ThreadListHead, &InitialThread->WaitListEntry);
    }

    PtpInitializeThreadFpuState(InitialThread);

    // 3. Setup Context Switch Frame
    if (StartAddress != NULL) 
    {
        InitialThread->KernelStack = PtpSetupInitialThreadContext(
            InitialThread,                      // <-- Oper PKTHREAD di sini!
            NULL,                               // No User Stack
            (PVOID)PtpSystemThreadStartup,      // SystemRoutine Wrapper
            (PVOID)StartAddress,                // StartRoutine Target
            NULL,                               // No StartContext
            KernelMode
        );
    } 
    else 
    {
        InitialThread->KernelStack = InitialThread->InitialStack;
    }
}

VOID
VEAPI
PtpReaperThreadRoutine(
    PVOID Context
)
{
    UNREFERENCED_PARAMETER(Context);

    KeLowerIrql(PASSIVE_LEVEL);
    DPRINT("PtpReaperThreadRoutine()\n");

    for (;;)
    {
        ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

        if (!IsListEmpty(&PtDeadThreadListHead))
        {
            // Ambil thread paling depan dari list mati
            PLIST_ENTRY Entry = RemoveHeadList(&PtDeadThreadListHead);
            PETHREAD DeadThread = CONTAINING_RECORD(Entry, ETHREAD, ThreadListEntry);

            PtpRestoreInterrupts(Flags);

            // Bebaskan Kernel Stack (Aman karena CPU udah gak pake stack ini)
            if (DeadThread->Tcb.StackLimit)
            {
                MmDeleteKernelStack(DeadThread->Tcb.InitialStack, DeadThread->Tcb.LargeStack);
                DeadThread->Tcb.StackLimit = NULL;
                DeadThread->Tcb.KernelStack = NULL;
            }

            if (DeadThread->Tcb.InCfsTree)
            {
                DPRINT("[CFS-ERR] DeadThread %p masih di CfsTree saat akan di-free!\n", DeadThread);
                // PtDequeueThreadCfs(&PtRunQueue[0], &DeadThread->Tcb);
            }

            POBJECT_HEADER ThdHdr = OBJECT_TO_OBJECT_HEADER(DeadThread);
            ULONG ThdRemRef = ObDereferenceObject(DeadThread);
            DPRINT("[REAPER] DeadThread=%p ThdRemRef=%lu ThdReferenceCount=%lu\n",
                DeadThread, ThdRemRef, ThdRemRef ? ThdHdr->ReferenceCount : 0);
        }
        else
        {
            PtpRestoreInterrupts(Flags);

            // Kalau list kosong, mengalah dulu biar nggak bikin CPU 100%
            PtYieldThread();
        }
    }
}

VEASTATUS
VEAPI
PtpInitThread(
    IN OUT PKTHREAD Thread,
    IN PVOID Environment OPTIONAL,
    IN PKSYSTEM_ROUTINE SystemRoutine,
    IN PKSTART_ROUTINE StartRoutine OPTIONAL,
    IN PVOID StartContext OPTIONAL,
    IN PKTRAP_FRAME TrapFrame OPTIONAL,
    IN PTEB Teb OPTIONAL,
    IN PKPROCESS Process
)
{
    PVOID StackBase;
    PVOID InitialStack;
    PVOID StackLimit;
    PVOID KernelStack;
    KPROCESSOR_MODE Mode;
    UCHAR Prio;

    UNREFERENCED_PARAMETER(Environment);

    //
    // 1. Alokasikan Kernel Stack standar (12 KB + 1 Guard Page unmapped di dasar stack)
    //
    InitialStack = MmCreateKernelStack(FALSE, 0);
    if (!InitialStack)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    StackLimit = (PVOID)((ULONG_PTR)InitialStack - KERNEL_STACK_SIZE);

    //
    // 2. Inisialisasi struktur dasar KTHREAD (List, Spinlock, APC State, IRQL)
    //
    PiInitializeThread(
        Thread,
        NULL, // KernelStack diisi setelah Context Setup
        InitialStack,
        StackLimit,
        Process->BasePriority
    );

    //
    // 3. Attach Thread ke Objek Proses Induk & Atur Service Table
    //
    Thread->ApcState.Process = Process;
    Thread->ServiceTable = KsServiceTableDescriptor;
    Thread->Teb = (PVOID)Teb;
    
    Prio = Process->BasePriority;
    if (Prio > 31) Prio = 31;

    Thread->Weight = PtpPriorityToWeight[Prio];
    Thread->VRuntime = 0;
    KsInitializeTimer(&Thread->Timer);

    //
    // 4. Rakit Stack Context Frame (UserMode vs KernelMode)
    //
    if (TrapFrame != NULL)
    {
        // Thread User Mode (Dibuat via NtCreateThreadEx / PtpCreateThread dengan Context)
        Mode = UserMode;

        /* FIX: Oper 6 parameter lengkap termasuk SystemRoutine (PtpUserThreadStartup) */
        KernelStack = PtpSetupInitialThreadContext(
            Thread,
            (PVOID)TrapFrame->HardwareEsp,
            (PVOID)SystemRoutine,             // PtpUserThreadStartup
            (PVOID)TrapFrame->Eip,            // EIP User Mode (Entry point)
            StartContext,                     // Argument / Context
            Mode
        );
    }
    else
    {
        // Thread Kernel Mode (System Thread)
        Mode = KernelMode;

        /* FIX: Oper 6 parameter lengkap untuk System Thread */
        KernelStack = PtpSetupInitialThreadContext(
            Thread,
            NULL,
            (PVOID)SystemRoutine,             // PtpSystemThreadStartup
            (PVOID)StartRoutine,              // Routine asli (misal UlpWorkerEntryPoint)
            StartContext,                     // Context (CriticalWorkQueue, DelayedWorkQueue, dll)
            Mode
        );

        Thread->TrapFrame = NULL;
    }

    Thread->KernelStack = KernelStack;
    return STATUS_SUCCESS;
}

VOID
VEAPI
PtUninitThread(
    IN PKTHREAD Thread
)
{
    if (!Thread) return;

    //
    // Bebaskan Kernel Stack jika sudah sempat dialokasikan
    //
    if (Thread->StackLimit)
    {
        UlFreePool(Thread->StackLimit);
        Thread->StackLimit = NULL;
        Thread->InitialStack = NULL;
        Thread->KernelStack = NULL;
    }

    Thread->State = Terminated;
    Thread->ApcState.Process = NULL;
}

VOID
VEAPI
PtpStartThread(
    IN PKTHREAD Thread
)
{
    if (!Thread) return;

    //
    // Hitung ulang Weight CFS berdasarkan Priority KTHREAD
    //
    PtSetThreadPriority(Thread, Thread->Priority);

    //
    // Set status thread menjadi Initialized / Ready
    //
    if (Thread->State != Running)
    {
        Thread->State = Ready;
    }
}

VOID
VEAPI
PtpReadyThread(
    IN PKTHREAD Thread
)
{
    PKPRCB Prcb;

    if (!Thread) return;

    //
    // Ambil RunQueue CPU yang mengeksekusi instruksi ini dan Enqueue ke CFS Tree
    //
    Prcb = KeGetCurrentPrcb();
    PtEnqueueThreadCfs(&PtRunQueue[Prcb->Number], Thread);
}

VEASTATUS
VEAPI
PtpCreateThread(
    OUT PHANDLE ThreadHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjAttr OPTIONAL,
    IN HANDLE ProcessHandle,
    IN PEPROCESS TargetProcess,
    OUT PCLIENT_ID ClientId,
    IN PKTRAP_FRAME ThreadContext, // IN NT, CONTEXT not KTRAP_FRAME
    IN PINITIAL_TEB InitialTeb,
    IN BOOLEAN CreateSuspended,
    IN PKSTART_ROUTINE StartRoutine OPTIONAL,
    IN PVOID StartContext OPTIONAL
)
// +++
//
// Routine Description:
// Creatig new Thread that attached to Process, then start the Thread afterward or even 
// suspend it according to BOOLEAN CreateSuspended
// 
// Parameters:
// PHANDLE ThreadHandle: 
//      Parameter to returning created Thread Handle
// 
// ACCESS_MASK DesiredAccess:
//      DesiredAccess for step in creating Thread
// 
// POBJECT_ATTRIBUTES ObjAttr:
//      Pointer to Object Attribute describing Attribute for Thread Object
// 
// HANDLE ProcessHandle:
//      Handle pointing toward process
// 
// PEPROCESS TargetProcess:
//      Pointer to EPROCESS in memory
// 
// PCLIENT_ID ClientId:
//      Pointer out to Client ID parameter
// 
// PKTRAP_FRAME ThreadContext:
//      Thread Context to start with
// 
// PINITIAL_TEB InitialTeb:
//      Pointer to Initial Teb 
// 
// BOOLEAN CreateSuspended:
//      Suspend the Thread after creating it
// 
// PKSTART_ROUTINE StartRoutine:
//      StartRoutine to run after Thread started
// 
// PVOID StartContext:
//      Context that will passed to Thread after Thread has running
// 
// Return VEASTATUS:
// STATUS_SUCCESS:
//      Thread successfully Created
// 
// STATUS_INVALID_HANDLE:
//      Handle were invalid for Thread making
// 
// STATUS_INSUFFICIENT_RESOURCES:
//      Memory/Resource were run out for creating Handle or allocating memory
// 
// STATUS_PROCESS_IS_TERMINATING:
//      Passing Process that gonna terminating soon
// 
// +++
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    VEASTATUS Status;
    PEPROCESS Process;
    PETHREAD Thread;
    HANDLE_TABLE_ENTRY CidEntry;
    PTEB TebBase = NULL;
    ACCESS_STATE LocalAccessState;
    PACCESS_STATE AccessState = &LocalAccessState;
    AUX_ACCESS_DATA AuxData;
    HANDLE hThread;

    //
    // The one who actually call with StartRoutine is only kernel. So set PreviousMode
    // to kernel to grant ALL ACCESS freely
    //

    if (StartRoutine) PreviousMode = KernelMode;

    //
    // Should be mentioned with handle to process because Thread needs to be linked and
    // attached to process. reference the process with ObReferenceObjectByHandle. If no
    // ProcessHandle, the argument should pass TargetProcess instead to attach Thread
    // to some Thread (this is called attaching to another). Make sure UserMode didn't 
    // create System Thread and also not trying to attaching to Kernel Process
    //

    if (ProcessHandle)
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_CREATE_THREAD,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&Process
        );
    }
    else
    {
        if (StartRoutine)
        {
            if (!TargetProcess) TargetProcess = PtSystemProcess;

            ObReferenceObject(TargetProcess);
            Process = TargetProcess;
            Status = STATUS_SUCCESS;
        }
        else
        {
            Status = STATUS_INVALID_HANDLE;
        }
    }

    if (!VEA_SUCCESS(Status)) return Status;

    if ((PreviousMode) != KernelMode && (Process == PtSystemProcess))
    {
        ObDereferenceObject(Process);
        return STATUS_INVALID_HANDLE; 
    }

    //
    // Create the Thread Object, and then Initialize them. Set Exit Status to PENDING
    // cause we wait for the Thread to exit and then give us the Real Status. Initialize
    // CID alias Client Id for tracking Thread ID. Make sure ID given or if not, just 
    // return
    //

    Status = ObCreateObject(
        PreviousMode,
        PtEthreadType,
        ObjAttr,
        PreviousMode,
        NULL,
        sizeof(ETHREAD),
        0,
        0,
        (PVOID*)&Thread
    );

    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(Process);
        return Status;
    }

    RtlZeroMemory(Thread, sizeof(*Thread));
    Thread->Tcb.State = Terminated;

    // TODO:
    // ReactOS has Rundown Protection and then initialized here

    Thread->ExitStatus = STATUS_PENDING;
    Thread->ThreadProcess = Process;
    Thread->Cid.UniqueProcess = Process->UniqueProcessId;

    CidEntry.Object = Thread;
    CidEntry.GrantedAccess = 0;
    Thread->Cid.UniqueThread = UlCreateHandle(PtpCidTable, &CidEntry);
    if (!Thread->Cid.UniqueThread)
    {
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // FIXME:
    // Thread->ReadClusterSize is 0 in ReactOS. no need to implement them.

    KsInitializeSemaphore(&Thread->KpcReplySemaphore, 0, 1);
    InitializeListHead(&Thread->IrpList);
    InitializeListHead(&Thread->PostBlockList);
    InitializeListHead(&Thread->ActiveTimerListHead);
    KsInitializeSpinlock(&Thread->ActiveTimerListLock);

    // TODO:
    // Implement Acquire Rundown Protection

    //
    // Now all ETHREAD struct has ready and now we can adding Context for the TCB block
    // alias KTHREAD itself. Initializing TEB context for the Thread itself. I dont know
    // how it's work but somehow Thread marked as DeleteThread and we need to end it 
    // anyway. But make sense if the Process->Settings.DeleteProcess was turned on because
    // the Process is gonna deleted but at some condition a race happened
    //

    if (ThreadContext)
    {
        Status = MmCreateTeb(Process, &Thread->Cid, InitialTeb, &TebBase);
        if (!VEA_SUCCESS(Status))
        {
            // TODO:
            // UlReleaseRundownPrtotection()
            ObDereferenceObject(Process);
            ObDereferenceObject(Thread);
            return Status;
        }

        _VEA_TRY
        {
            Thread->StartAddress = (PVOID)ThreadContext->Eip;
            Thread->VEAStartAddres = (PVOID)ThreadContext->Eax;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            Status = GetExceptionCode();
        }
        _VEA_END;

        if (VEA_SUCCESS(Status))
        {
            Status = PtpInitThread(
                &Thread->Tcb,
                NULL,
                PtpUserThreadStartup,
                NULL,
                Thread->StartAddress,
                ThreadContext,
                TebBase,
                &Process->Pcb
            );
        }
    }
    else
    {
        Thread->StartAddress = StartRoutine;

        // TODO:
        // PtpSetCrossThreadFlag(Thread, CT_SYSTEM_THREAD_BIT);

        Status = PtpInitThread(
            &Thread->Tcb,
            NULL,
            PtpSystemThreadStartup,
            StartRoutine,
            StartContext,
            NULL,
            NULL,
            &Process->Pcb
        );
    }

    if (!VEA_SUCCESS(Status))
    {
        PtUninitThread(&Thread->Tcb);
        if (TebBase) MmDeleteTeb(Process, TebBase);
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        return Status;
    }

    Status = SfCreateAccessStateEx(NULL,
                                   ThreadContext ?
                                   (PEPROCESS)PtGetCurrentProcess() : Process,
                                   &LocalAccessState,
                                   &AuxData,
                                   DesiredAccess,
                                   &PtEthreadType->GenericMapping);
    if (!VEA_SUCCESS(Status))
    {
        PtUninitThread(&Thread->Tcb);
        if (TebBase) MmDeleteTeb(Process, TebBase);
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        return Status;
    }

    ObReferenceObject(Thread);
    ObReferenceObject(Thread);

    Status = ObInsertObject(
        Thread,
        AccessState,
        DesiredAccess,
        0,
        NULL,
        &hThread
    );

    SfDeleteAccessState(&LocalAccessState);

    if (!VEA_SUCCESS(Status))
    {
        PtUninitThread(&Thread->Tcb);
        if (TebBase) MmDeleteTeb(Process, TebBase);
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        ObDereferenceObject(Thread);
        return Status;
    }

    BOOLEAN OutputFault = FALSE;
    _VEA_TRY
    {
        if (ClientId) *ClientId = Thread->Cid;
        *ThreadHandle = hThread;
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        Status = GetExceptionCode();
        OutputFault = TRUE;
    }
    _VEA_END;

    if (OutputFault)
    {
        ObCloseHandle(hThread, PreviousMode);
        PtUninitThread(&Thread->Tcb);
        if (TebBase) MmDeleteTeb(Process, TebBase);
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        ObDereferenceObject(Thread);
        return Status;
    }

    KsEnterCriticalRegion();

    if (Process->Settings.ProcessDelete ||
        (Thread->Settings.ThreadDelete &&
         ThreadContext &&
         Thread->ThreadProcess == Process))
    {
        KsLeaveCriticalRegion();
        ObCloseHandle(hThread, PreviousMode);
        PtUninitThread(&Thread->Tcb);
        if (TebBase) MmDeleteTeb(Process, TebBase);
        ObDereferenceObject(Process);
        ObDereferenceObject(Thread);
        ObDereferenceObject(Thread);
        return STATUS_PROCESS_IS_TERMINATING;
    }

    InsertTailList(&Process->ThreadListHead, &Thread->ThreadListEntry);
    Process->ActiveThreads++;

    PtpStartThread(&Thread->Tcb);

    if (CreateSuspended)
    {
        Thread->Tcb.SuspendCount = 1;
        Thread->Tcb.State = Waiting;
    }
    else
    {
        Thread->Tcb.SuspendCount = 0;
        PtpReadyThread(&Thread->Tcb);
    }

    KsLeaveCriticalRegion();

    Thread->CreateTime.QuadPart = KsQuerySystemTime();
    ObDereferenceObject(Thread);

    return Status;
}

VEASTATUS
VEAPI
VeaCreateThread(
    OUT PHANDLE ThreadHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN HANDLE ProcessHandle,
    OUT PCLIENT_ID ClientId OPTIONAL,
    IN PKTRAP_FRAME ThreadContext, // Direct KTRAP_FRAME
    IN PINITIAL_TEB InitialTeb,
    IN BOOLEAN CreateSuspended
)
{
    VEASTATUS Status = STATUS_SUCCESS;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    OBJECT_ATTRIBUTES LocalObjectAttributes;
    POBJECT_ATTRIBUTES CapturedObjectAttributes = NULL;
    KTRAP_FRAME LocalTrapFrame;
    INITIAL_TEB LocalInitialTeb;

    RtlZeroMemory(&LocalTrapFrame, sizeof(KTRAP_FRAME));
    RtlZeroMemory(&LocalInitialTeb, sizeof(INITIAL_TEB));

    //
    // 1. VALIDASI POINTER & CAPTURE DATA USER MODE VIA SEH
    //
    if (PreviousMode == UserMode)
    {
        // Validasi Alamat Pointer Wajib (< 0x80000000)
        if (!ThreadHandle || (ULONG_PTR)ThreadHandle >= 0x80000000)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (!ThreadContext || (ULONG_PTR)ThreadContext >= 0x80000000)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (!InitialTeb || (ULONG_PTR)InitialTeb >= 0x80000000)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        _VEA_TRY
        {
            // Probe Write Access untuk ThreadHandle
            *(volatile HANDLE*)ThreadHandle = *(volatile HANDLE*)ThreadHandle;

            // Probe ClientId jika disuplai
            if (ClientId)
            {
                if ((ULONG_PTR)ClientId >= 0x80000000)
                {
                    return STATUS_ACCESS_VIOLATION;
                }
                *(volatile CLIENT_ID*)ClientId = *(volatile CLIENT_ID*)ClientId;
            }

            // Capture ObjectAttributes
            if (ObjectAttributes)
            {
                if ((ULONG_PTR)ObjectAttributes >= 0x80000000)
                {
                    return STATUS_ACCESS_VIOLATION;
                }
                RtlCopyMemory(&LocalObjectAttributes, ObjectAttributes, sizeof(OBJECT_ATTRIBUTES));
                CapturedObjectAttributes = &LocalObjectAttributes;
            }

            // Direct Copy KTRAP_FRAME dari User Space ke Kernel Stack
            RtlCopyMemory(&LocalTrapFrame, ThreadContext, sizeof(KTRAP_FRAME));

            // Sanitasi Selector Segment Ring 3 (Pastikan RPL = 3 agar tidak GPF)
            if (LocalTrapFrame.SegCs == 0) LocalTrapFrame.SegCs = KGDT32_R3_CODE;
            LocalTrapFrame.SegCs |= 3;

            if (LocalTrapFrame.HardwareSegSs == 0) LocalTrapFrame.HardwareSegSs = KGDT32_R3_DATA;
            LocalTrapFrame.HardwareSegSs |= 3;

            if (LocalTrapFrame.SegDs == 0) LocalTrapFrame.SegDs = KGDT32_R3_DATA;
            LocalTrapFrame.SegDs |= 3;

            if (LocalTrapFrame.SegEs == 0) LocalTrapFrame.SegEs = KGDT32_R3_DATA;
            LocalTrapFrame.SegEs |= 3;

            // Pastikan Interrupt Flag (IF=1) ON di EFlags
            LocalTrapFrame.EFlags |= 0x200;

            // Capture InitialTeb (StackBase & StackLimit User Stack)
            RtlCopyMemory(&LocalInitialTeb, InitialTeb, sizeof(INITIAL_TEB));
        }
        _VEA_EXCEPT(1)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END
    }
    else
    {
        // Panggilan dari Kernel Mode (Direct Access)
        CapturedObjectAttributes = ObjectAttributes;

        if (ThreadContext)
        {
            RtlCopyMemory(&LocalTrapFrame, ThreadContext, sizeof(KTRAP_FRAME));
            LocalTrapFrame.SegCs |= 3;
            LocalTrapFrame.HardwareSegSs |= 3;
            LocalTrapFrame.EFlags |= 0x200;
        }

        if (InitialTeb)
        {
            LocalInitialTeb = *InitialTeb;
        }
    }

    //
    // 2. EKSEKUSI ENGINE UTAMA (PtpCreateThread)
    //
    Status = PtpCreateThread(
        ThreadHandle,
        DesiredAccess,
        CapturedObjectAttributes,
        ProcessHandle,
        NULL,                                      // TargetProcess (Resolved via ProcessHandle)
        ClientId,
        ThreadContext ? &LocalTrapFrame : NULL,    // Pass Direct KTRAP_FRAME Pointer
        InitialTeb ? &LocalInitialTeb : NULL,      // INITIAL_TEB
        CreateSuspended,
        NULL,                                      // StartRoutine NULL untuk User Thread
        NULL                                       // StartContext NULL
    );

    return Status;
}

ULONG
VEAPI
PtResumeThread(
    IN PKTHREAD Thread,
    OUT PULONG PreviousSuspendCount OPTIONAL
)
{
    ULONG PreviousCount;
    ULONG_PTR Flags;

    if (!Thread) return 0;

    Flags = PtpSaveAndDisableInterrupts();

    PreviousCount = Thread->SuspendCount;

    if (Thread->SuspendCount > 0)
    {
        Thread->SuspendCount--;

        /* Jika SuspendCount menyentuh angka 0, langsung masukkan thread ke CFS RunQueue! */
        if (Thread->SuspendCount == 0)
        {
            PtpReadyThread(Thread);
        }
    }

    PtpRestoreInterrupts(Flags);

    if (PreviousSuspendCount)
    {
        *PreviousSuspendCount = PreviousCount;
    }

    return PreviousCount;
}

VEASTATUS
VEAPI
PtpTerminateThread(
    IN PETHREAD Thread,
    IN VEASTATUS ExitStatus,
    IN BOOLEAN Direct
)
{
    PKAPC Apc;
    PETHREAD CurrentThread = CONTAINING_RECORD(PtGetCurrentThread(), ETHREAD, Tcb);

    if (!Thread)
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* Cek apakah thread ini critical (BreakOnTermination) */
    PtpCatchCriticalBreak(Thread, FALSE, ExitStatus);

    /* Tandai DeadThread agar tidak menerima APC baru atau batal saat startup */
    Thread->Settings.DeadThread = TRUE;

    /* Jika mematikan diri sendiri (atau dipanggil langsung dari thread ybs) */
    if (Direct || Thread == CurrentThread)
    {
        PtpExitThread(ExitStatus);
        /* Unreachable */
        return STATUS_SUCCESS;
    }

    /* Jangan inject APC ke System Thread kernel */
    if (Thread->Tcb.PreviousMode == KernelMode)
    {
        return STATUS_ACCESS_DENIED;
    }

    /* Alokasi Special Kernel APC untuk memaksa thread target memanggil PtpExitThread */
    Apc = (PKAPC)UlAllocatePoolWithTag(NonPagedPool, sizeof(KAPC), 'cpAP');
    if (!Apc)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    KsInitializeApc(
        Apc,
        &Thread->Tcb,
        OriginalApcEnvironment,
        PtpTerminateThreadApc,
        NULL,
        NULL,
        KernelMode,
        NULL
    );

    /* Pastikan thread tidak tertahan dalam kondisi Suspended */
    while (Thread->Tcb.SuspendCount > 0)
    {
        PtResumeThread(&Thread->Tcb, NULL);
    }

    if (!KsInsertQueueApc(Apc, (PVOID)(ULONG_PTR)ExitStatus, NULL))
    {
        /* Thread sudah terlanjur Terminated */
        UlFreePool(Apc);
        return STATUS_THREAD_IS_TERMINATING;
    }

    /* Bangunkan thread jika sedang tidur di Wait / DelayExecution */
    PtWakeThreadEx(&Thread->Tcb, STATUS_ALERTED);

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaResumeThread(
    IN HANDLE ThreadHandle,
    OUT PULONG PreviousSuspendCount OPTIONAL
)
{
    VEASTATUS Status;
    PETHREAD Thread;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    ULONG LocalPreviousCount = 0;

    Status = ObReferenceObjectByHandle(
        ThreadHandle,
        THREAD_SUSPEND_RESUME,
        PtEthreadType,
        PreviousMode,
        (PVOID*)&Thread
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    LocalPreviousCount = PtResumeThread(&Thread->Tcb, NULL);

    if (PreviousSuspendCount)
    {
        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                *PreviousSuspendCount = LocalPreviousCount;
            }
            _VEA_EXCEPT(1)
            {
                Status = STATUS_ACCESS_VIOLATION;
            }
            _VEA_END
        }
        else
        {
            *PreviousSuspendCount = LocalPreviousCount;
        }
    }

    ObDereferenceObject(Thread);
    return Status;
}

VEASTATUS
VEAPI
VeaQueryInformationThread(
    IN HANDLE ThreadHandle,
    IN THREADINFOCLASS ThreadInformationClass,
    OUT PVOID ThreadInformation,
    IN ULONG ThreadInformationLength,
    OUT PULONG ReturnLength OPTIONAL
)
{
    VEASTATUS Status = STATUS_SUCCESS;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PETHREAD Thread;
    ULONG RequiredLength = 0;
    THREAD_BASIC_INFORMATION BasicInformation;

    if (!ThreadHandle || (!ThreadInformation && ThreadInformationLength))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (PreviousMode == UserMode)
    {
        ULONG_PTR HighestUserAddress = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;
        ULONG_PTR InformationAddress = (ULONG_PTR)ThreadInformation;

        if (ThreadInformationLength &&
            (InformationAddress > HighestUserAddress ||
             ThreadInformationLength - 1 > HighestUserAddress - InformationAddress))
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (ReturnLength &&
            ((ULONG_PTR)ReturnLength > HighestUserAddress ||
             sizeof(*ReturnLength) - 1 >
                 HighestUserAddress - (ULONG_PTR)ReturnLength))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    if (ThreadHandle == NtCurrentThread())
    {
        Thread = CONTAINING_RECORD(PtGetCurrentThread(), ETHREAD, Tcb);
        ObReferenceObject(Thread);
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ThreadHandle,
            THREAD_QUERY_INFORMATION,
            PtEthreadType,
            PreviousMode,
            (PVOID*)&Thread
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    switch (ThreadInformationClass)
    {
        case ThreadBasicInformation:
        {
            RequiredLength = sizeof(BasicInformation);
            if (ThreadInformationLength < RequiredLength)
            {
                Status = STATUS_INFO_LENGTH_MISMATCH;
                break;
            }

            BasicInformation.ExitStatus = Thread->ExitStatus;
            BasicInformation.TebBaseAddress = Thread->Tcb.Teb;
            BasicInformation.ClientId = Thread->Cid;
            BasicInformation.AffinityMask = 1;
            BasicInformation.Priority = Thread->Tcb.Priority;
            BasicInformation.BasePriority = Thread->ThreadProcess->Pcb.BasePriority;
            break;
        }

        default:
            Status = STATUS_INVALID_INFO_CLASS;
            break;
    }

    if (VEA_SUCCESS(Status) && RequiredLength)
    {
        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                RtlCopyMemory(ThreadInformation, &BasicInformation, RequiredLength);
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Status = STATUS_ACCESS_VIOLATION;
            }
            _VEA_END
        }
        else
        {
            RtlCopyMemory(ThreadInformation, &BasicInformation, RequiredLength);
        }
    }

    if (ReturnLength)
    {
        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                *ReturnLength = RequiredLength;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Status = STATUS_ACCESS_VIOLATION;
            }
            _VEA_END
        }
        else
        {
            *ReturnLength = RequiredLength;
        }
    }

    ObDereferenceObject(Thread);
    return Status;
}

VEASTATUS
VEAPI
VeaSetInformationThread(
    IN HANDLE          ThreadHandle,
    IN THREADINFOCLASS ThreadInformationClass,
    IN PVOID           ThreadInformation,
    IN ULONG           ThreadInformationLength
)
{
    VEASTATUS Status = STATUS_SUCCESS;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PETHREAD Thread = NULL;
    ACCESS_MASK DesiredAccess = THREAD_SET_INFORMATION;

    if (!ThreadHandle || (!ThreadInformation && ThreadInformationLength > 0))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (PreviousMode == UserMode)
    {
        ULONG_PTR HighestUserAddress = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;
        ULONG_PTR InformationAddress = (ULONG_PTR)ThreadInformation;

        if (ThreadInformationLength > 0 &&
            (InformationAddress > HighestUserAddress ||
             ThreadInformationLength - 1 > HighestUserAddress - InformationAddress))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    if (ThreadInformationClass == ThreadImpersonationToken)
    {
        DesiredAccess = THREAD_SET_THREAD_TOKEN;
    }

    if (ThreadHandle == NtCurrentThread() || ThreadHandle == (HANDLE)-2)
    {
        Thread = CONTAINING_RECORD(PtGetCurrentThread(), ETHREAD, Tcb);
        ObReferenceObject(Thread);
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ThreadHandle,
            DesiredAccess,
            PtEthreadType,
            PreviousMode,
            (PVOID *)&Thread
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    switch (ThreadInformationClass)
    {
        case ThreadPriority:
        {
            CHAR NewPriority = 0;

            if (ThreadInformationLength != sizeof(CHAR))
            {
                Status = STATUS_INFO_LENGTH_MISMATCH;
                break;
            }

            if (PreviousMode == UserMode)
            {
                _VEA_TRY
                {
                    NewPriority = *(PCHAR)ThreadInformation;
                }
                _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
                {
                    Status = STATUS_ACCESS_VIOLATION;
                }
                _VEA_END;
                if (!VEA_SUCCESS(Status)) break;
            }
            else
            {
                NewPriority = *(PCHAR)ThreadInformation;
            }

            if (NewPriority < 1 || NewPriority > 31)
            {
                Status = STATUS_INVALID_PARAMETER;
                break;
            }

            if (NewPriority > Thread->Tcb.Priority &&
                !SfSinglePrivilegeCheck(SfIncreaseBasePriorityPrivilege, PreviousMode))
            {
                Status = STATUS_PRIVILEGE_NOT_HELD;
                break;
            }

            Thread->Tcb.Priority = (CHAR)NewPriority;
            break;
        }

        case ThreadBasePriority:
        {
            LONG Increment = 0;

            if (ThreadInformationLength != sizeof(LONG))
            {
                Status = STATUS_INFO_LENGTH_MISMATCH;
                break;
            }

            if (PreviousMode == UserMode)
            {
                _VEA_TRY
                {
                    Increment = *(PLONG)ThreadInformation;
                }
                _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
                {
                    Status = STATUS_ACCESS_VIOLATION;
                }
                _VEA_END;
                if (!VEA_SUCCESS(Status)) break;
            }
            else
            {
                Increment = *(PLONG)ThreadInformation;
            }

            if (Increment > 2 &&
                !SfSinglePrivilegeCheck(SfIncreaseBasePriorityPrivilege, PreviousMode))
            {
                Status = STATUS_PRIVILEGE_NOT_HELD;
                break;
            }

            LONG NewBase = (LONG)Thread->ThreadProcess->Pcb.BasePriority + Increment;
            if (NewBase < 1)  NewBase = 1;
            if (NewBase > 31) NewBase = 31;

            Thread->Tcb.Priority     = (CHAR)NewBase;
            break;
        }

        case ThreadImpersonationToken:
        {
            HANDLE TokenHandle = NULL;

            if (ThreadInformationLength != sizeof(HANDLE))
            {
                Status = STATUS_INFO_LENGTH_MISMATCH;
                break;
            }

            if (PreviousMode == UserMode)
            {
                _VEA_TRY
                {
                    TokenHandle = *(PHANDLE)ThreadInformation;
                }
                _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
                {
                    Status = STATUS_ACCESS_VIOLATION;
                }
                _VEA_END;
                if (!VEA_SUCCESS(Status)) break;
            }
            else
            {
                TokenHandle = *(PHANDLE)ThreadInformation;
            }

            if (TokenHandle == NULL)
            {
                /* RevertToSelf: lepas impersonation token aktif */
                SfRevertToSelf(Thread);
                Status = STATUS_SUCCESS;
            }
            else
            {
                /* SetThreadToken: pasang impersonation token spesifik ke thread */
                PVEA_TOKEN NewImpToken = NULL;

                Status = ObReferenceObjectByHandle(
                    TokenHandle,
                    TOKEN_IMPERSONATE,
                    SfTokenObjectType,
                    PreviousMode,
                    (PVOID *)&NewImpToken
                );
                if (!VEA_SUCCESS(Status))
                {
                    break;
                }

                Status = SfValidateImpersonationToken(
                    NewImpToken,
                    (PETHREAD)PtGetCurrentThread()
                );
                if (!VEA_SUCCESS(Status))
                {
                    ObDereferenceObject(NewImpToken);
                    break;
                }

                if (Thread->ActiveImpersonationInfo && Thread->ImpersonationToken != NULL)
                {
                    ObDereferenceObject(Thread->ImpersonationToken);
                }

                Thread->ImpersonationToken      = NewImpToken;
                Thread->ImpersonationLevel      = NewImpToken->ImpersonationLevel;
                Thread->ActiveImpersonationInfo = TRUE;
            }
            break;
        }

        default:
            Status = STATUS_INVALID_INFO_CLASS;
            break;
    }

    ObDereferenceObject(Thread);
    return Status;
}

VEASTATUS
VEAPI
VeaTerminateThread(
    IN HANDLE ThreadHandle,
    IN VEASTATUS ExitStatus
)
{
    VEASTATUS Status;
    PETHREAD Thread;
    PETHREAD CurrentThread = CONTAINING_RECORD(PtGetCurrentThread(), ETHREAD, Tcb);
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    /* Di ReactOS/Windows, ThreadHandle == NULL dianggap invalid parameter */
    if (!ThreadHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* Handle pseudo-handle NtCurrentThread() / (HANDLE)-2 */
    if (ThreadHandle == NtCurrentThread())
    {
        Thread = CurrentThread;
        ObReferenceObject(Thread);
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ThreadHandle,
            THREAD_TERMINATE,
            PtEthreadType,
            PreviousMode,
            (PVOID*)&Thread
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    /* Proteksi: UserMode tidak boleh mematikan thread milik PtSystemProcess */
    if (PreviousMode != KernelMode && Thread->ThreadProcess == PtSystemProcess)
    {
        ObDereferenceObject(Thread);
        return STATUS_ACCESS_DENIED;
    }

    if (Thread == CurrentThread)
    {
        /* Drop reference sebelum exit karena PtpExitThread tidak pernah return */
        ObDereferenceObject(Thread);
        return PtpTerminateThread(Thread, ExitStatus, TRUE);
    }

    Status = PtpTerminateThread(Thread, ExitStatus, FALSE);
    ObDereferenceObject(Thread);
    return Status;
}

VOID
VEAPI
PtDeleteThread(
    IN PVOID Object
)
{
    DPRINT("PtDeleteThread()\n");

    PETHREAD Thread = (PETHREAD)Object;
    if (!Thread)
    {
        return;
    }

    if (Thread == (PETHREAD)PtGetCurrentThread() || Thread->Tcb.State != Terminated)
    {
        KsBugCheckEx(
            CRITICAL_PROCESS_DIED,
            0xDEAD71D,
            (ULONG_PTR)Thread,
            (ULONG_PTR)Thread->Tcb.State,
            (ULONG_PTR)__builtin_return_address(0)
        );
    }

    for (ULONG i = 0; i < MAX_CPU; i++)
    {
        PKRUNQUEUE RunQueue = &PtRunQueue[i];
        ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

        /* Cek cepat lewat flag InCfsTree */
        if (Thread->Tcb.InCfsTree)
        {
            DPRINT("[PT-BUG] ETHREAD %p (TID=%p, State=%d) di-delete saat InCfsTree=1 di CPU %lu!\n",
                   Thread,
                   Thread->Cid.UniqueThread,
                   Thread->Tcb.State,
                   i);
            PtDequeueThreadCfs(RunQueue, &Thread->Tcb);
        }
        else
        {
            /* Jaring pengaman kalau ada jalur yang bypass InCfsTree */
            PRTL_BALANCED_NODE Node = RtlGetLeftmostNodeRb(&RunQueue->CfsTree);
            while (Node != NULL)
            {
                if (Node == &Thread->Tcb.CfsNode)
                {
                    DPRINT("[PT-BUG] ETHREAD %p (TID=%p, State=%d) nyangkut di CfsTree CPU %lu tanpa InCfsTree!\n",
                           Thread,
                           Thread->Cid.UniqueThread,
                           Thread->Tcb.State,
                           i);
                    RtlDeleteElementRb(&RunQueue->CfsTree, Node);
                    if (RunQueue->RunningTasks > 0) RunQueue->RunningTasks--;
                    break;
                }
                Node = RtlGetNextNodeRb(Node);
            }
        }

        PtpRestoreInterrupts(Flags);
    }

    /* Pastikan handle CID juga sudah dibersihkan */
    if (Thread->Cid.UniqueThread)
    {
        UlDestroyHandle(PtpCidTable, Thread->Cid.UniqueThread);
        Thread->Cid.UniqueThread = NULL;
    }

    if (Thread->ThreadProcess != NULL) /* atau Thread->Process */
    {
        PEPROCESS Process = Thread->ThreadProcess;
        Thread->ThreadProcess = NULL;
        ObDereferenceObject(Process);
    }
}

/* EOF */