#include <veakrnl.h>

#define PT_CFS_BASE_WEIGHT 1024UL
BOOLEAN
VEAPI
PtSetThreadPriority(
    IN PKTHREAD Thread,
    IN CHAR Priority
)
{
    ULONG WeightShift;

    if (!Thread)
        return FALSE;

    if (Priority < 0)
        Priority = 0;

    WeightShift = (ULONG)Priority / 8;
    if (WeightShift > 5)
        WeightShift = 5;

    Thread->Priority = Priority;
    Thread->Weight = (ULONGLONG)PT_CFS_BASE_WEIGHT << WeightShift;
    return TRUE;
}

LONG
VEAPI
PtCfsCompareRoutine(
    PRTL_BALANCED_NODE NodeA, 
    PRTL_BALANCED_NODE NodeB
)
{
    PKTHREAD ThreadA = CONTAINING_RECORD(NodeA, KTHREAD, CfsNode);
    PKTHREAD ThreadB = CONTAINING_RECORD(NodeB, KTHREAD, CfsNode);

    if (ThreadA->VRuntime < ThreadB->VRuntime) {
        return -1; // NodeA lebih kecil, taruh di kiri
    } else if (ThreadA->VRuntime > ThreadB->VRuntime) {
        return 1;  // NodeA lebih besar, taruh di kanan
    }

    if ((ULONG_PTR)ThreadA < (ULONG_PTR)ThreadB) return -1;
    if ((ULONG_PTR)ThreadA > (ULONG_PTR)ThreadB) return 1;
    return 0;
}

VOID
VEAPI
PtEnqueueThreadCfs(
    PKRUNQUEUE RunQueue,
    PKTHREAD Thread
)
{
    if (!RunQueue || !Thread) return;

    ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

    /* Cegah double-enqueue atau memasukkan thread yang masih Running / Terminated */
    if (Thread->InCfsTree || Thread->State == Terminated)
    {
        DPRINT("[CFS-WARN] Invalid enqueue Thread=%p State=%d InCfsTree=%u\n",
               Thread, Thread->State, Thread->InCfsTree);
        PtpRestoreInterrupts(Flags);
        return;
    }

    Thread->CfsNode.Left = NULL;
    Thread->CfsNode.Right = NULL;
    Thread->CfsNode.Parent = NULL;

    Thread->State = Ready;
    Thread->InCfsTree = TRUE;

    RtlInsertElementRb(&RunQueue->CfsTree, &Thread->CfsNode);

    RunQueue->RunningTasks++;
    RunQueue->TotalWeight += Thread->Weight;

    PtpRestoreInterrupts(Flags);
}

VOID
VEAPI
PtDequeueThreadCfs(
    PKRUNQUEUE RunQueue,
    PKTHREAD Thread
)
{
    if (!RunQueue || !Thread) return;

    ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

    if (!Thread->InCfsTree)
    {
        PtpRestoreInterrupts(Flags);
        return;
    }

    RtlDeleteElementRb(&RunQueue->CfsTree, &Thread->CfsNode);
    Thread->InCfsTree = FALSE;
    Thread->CfsNode.Left = NULL;
    Thread->CfsNode.Right = NULL;
    Thread->CfsNode.Parent = NULL;

    if (RunQueue->RunningTasks > 0)
    {
        RunQueue->RunningTasks--;
    }

    if (RunQueue->TotalWeight >= Thread->Weight)
    {
        RunQueue->TotalWeight -= Thread->Weight;
    }
    else
    {
        RunQueue->TotalWeight = 0;
    }

    PtpRestoreInterrupts(Flags);
}

PKTHREAD
VEAPI
PtPickNextThreadCfs(PKRUNQUEUE RunQueue)
{
    PKTHREAD NextThread = NULL;

    if (!RunQueue) return NULL;

    ULONG_PTR Flags = PtpSaveAndDisableInterrupts();

    PRTL_BALANCED_NODE LeftmostNode = RtlGetLeftmostNodeRb(&RunQueue->CfsTree);

    if (!LeftmostNode)
    {
        RunQueue->CurrentThread = NULL;
        PtpRestoreInterrupts(Flags);
        return NULL;
    }

    NextThread = CONTAINING_RECORD(LeftmostNode, KTHREAD, CfsNode);

    RtlDeleteElementRb(&RunQueue->CfsTree, &NextThread->CfsNode);
    NextThread->InCfsTree = FALSE;
    NextThread->CfsNode.Left = NULL;
    NextThread->CfsNode.Right = NULL;
    NextThread->CfsNode.Parent = NULL;

    if (RunQueue->RunningTasks > 0)
    {
        RunQueue->RunningTasks--;
    }

    if (RunQueue->TotalWeight >= NextThread->Weight)
    {
        RunQueue->TotalWeight -= NextThread->Weight;
    }
    else
    {
        RunQueue->TotalWeight = 0;
    }

    NextThread->State = Running;
    RunQueue->CurrentThread = NextThread;

    PtpRestoreInterrupts(Flags);

    return NextThread;
}