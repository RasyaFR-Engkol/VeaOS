#pragma once

#include "mmtype.h"
#include "procbind.h"
#include "sftypes.h"
#include "veastatus.h"
#include <../lib/gcc/gcc_intrin.h>
#include <psdk/kuser.h>

// #define SPINLOCK_DBG 1

/* Simplified Dispatcher Header */
typedef struct _DISPATCHER_HEADER
{
    UCHAR Type;
    UCHAR Abandoned;
    BOOLEAN Signalling;
    BOOLEAN Inserted;
    UCHAR Size;
    UCHAR Hand;
    BOOLEAN DpcActive;
    volatile KSPIN_LOCK Lock;
    LONG SignalState;
    LIST_ENTRY WaitListHead;
} DISPATCHER_HEADER, *PDISPATCHER_HEADER;

NORET
VOID
VEAPI
KsBugCheckEx(
    ULONG BugCheckCode,
    ULONG_PTR BugCheckParameter1,
    ULONG_PTR BugCheckParameter2,
    ULONG_PTR BugCheckParameter3,
    ULONG_PTR BugCheckParameter4
);

NORET
VOID
VEAPI
KsBugCheck(
    ULONG BugCheckCode
);

typedef struct _KEVENT
{
    DISPATCHER_HEADER Header;
} KEVENT, *PKEVENT;

typedef struct _EVENT_COUNTER {
    ULONG RefCount;
    KEVENT Event;
} EVENT_COUNTER, *PEVENT_COUNTER;

typedef struct _KAPC_STATE
{
    LIST_ENTRY ApcListHead[2];
    struct _KPROCESS *Process;
    BOOLEAN KernelApcInProgress;
    BOOLEAN KernelApcPending;
    BOOLEAN UserApcPending;
} KAPC_STATE, *PKAPC_STATE;

typedef enum _KTHREAD_STATE {
    Initialized,
    Ready,
    Running,
    Standby,
    Terminated,
    Waiting
} KTHREAD_STATE;

typedef enum _KWAIT_TYPE {
    WaitAny,
    WaitAll
} KWAIT_TYPE;

typedef struct _KWAIT_BLOCK
{
    LIST_ENTRY WaitListEntry;
    struct _KTHREAD *Thread;
    PVOID Object;
    PVOID WaitResult;
    USHORT WaitKey;
    UCHAR WaitType;
} KWAIT_BLOCK, *PKWAIT_BLOCK;
#define THREAD_WAIT_OBJECTS 3

typedef enum _KWAIT_REASON {
  Executive,
  FreePage,
  PageIn,
  PoolAllocation,
  DelayExecution,
  Suspended,
  UserRequest,
  WrExecutive,
  WrFreePage,
  WrPageIn,
  WrPoolAllocation,
  WrDelayExecution,
  WrSuspended,
  WrUserRequest,
  WrEventPair,
  WrQueue,
  WrLpcReceive,
  WrLpcReply,
  WrVirtualMemory,
  WrPageOut,
  WrRendezvous,
  WrKeyedEvent,
  WrTerminated,
  WrProcessInSwap,
  WrCpuRateControl,
  WrCalloutStack,
  WrKernel,
  WrResource,
  WrPushLock,
  WrMutex,
  WrQuantumEnd,
  WrDispatchInt,
  WrPreempted,
  WrYieldExecution,
  WrFastMutex,
  WrGuardedMutex,
  WrRundown,
  WrAlertByThreadId,
  WrDeferredPreempt,
  WrPhysicalFault,
  WrIoRing,
  WrMdlCache,
  WrRcu,
  MaximumWaitReason
} KWAIT_REASON;

typedef struct _KQUEUE KQUEUE, *PKQUEUE;

typedef struct _KPROCESS {
    DISPATCHER_HEADER Dispatcher;
    ULONG_PTR DirectoryTableBase;  
    LIST_ENTRY ThreadListHead;   
    UCHAR State;          
    UCHAR BasePriority;        
    KSPIN_LOCK ProcessLock; 
    PVEA_TOKEN Token;
    ULONG StackCount;
} KPROCESS, *PKPROCESS;

_Static_assert(__builtin_offsetof(KPROCESS, Dispatcher) == 0,
               "KPROCESS dispatcher must be at offset zero");

//
// KDPC Routine
//
struct _KDPC;

typedef VOID
(VEAPI KDEFERRED_ROUTINE)(
  _In_ struct _KDPC *Dpc,
  _In_opt_ PVOID DeferredContext,
  _In_opt_ PVOID SystemArgument1,
  _In_opt_ PVOID SystemArgument2);
typedef KDEFERRED_ROUTINE *PKDEFERRED_ROUTINE;

//
// KDPC
//

typedef struct _KDPC {
  UCHAR Type;
  UCHAR Importance;
  volatile USHORT Number;
  LIST_ENTRY DpcListEntry;
  PKDEFERRED_ROUTINE DeferredRoutine;
  PVOID DeferredContext;
  PVOID SystemArgument1;
  PVOID SystemArgument2;
  volatile PVOID DpcData;
} KDPC, *PKDPC;

//
// Timer
//
typedef struct _KTIMER
{
    DISPATCHER_HEADER Header;
    LIST_ENTRY TimerListEntry;   // Entry di dalam sorted timer list global
    LARGE_INTEGER DueTime;       // Absolute due time, satuan 100-ns sejak boot
    LONG Period;                 // Interval periodik dalam ms, 0 = one-shot
    PKDPC Dpc;                   // DPC yang di-queue kalau timer expired (OPTIONAL)
    BOOLEAN Active;              // TRUE kalau timer lagi armed/ada di list
} KTIMER, *PKTIMER;

struct _KAPC;

typedef VOID
(VEAPI *PKNORMAL_ROUTINE)(
  IN PVOID NormalContext OPTIONAL,
  IN PVOID SystemArgument1 OPTIONAL,
  IN PVOID SystemArgument2 OPTIONAL);

typedef VOID
(VEAPI *PKRUNDOWN_ROUTINE)(
  IN struct _KAPC *Apc);

typedef VOID (VEAPI *PKKERNEL_ROUTINE)(
    IN struct _KAPC *Apc,
    IN OUT PKNORMAL_ROUTINE *NormalRoutine OPTIONAL,
    IN OUT PVOID *NormalContext OPTIONAL,
    IN OUT PVOID *SystemArgument1 OPTIONAL,
    IN OUT PVOID *SystemArgument2 OPTIONAL
);

typedef struct _KAPC
{
    UCHAR Type;
    UCHAR Size;
    struct _KTHREAD *Thread;
    LIST_ENTRY ApcListEntry;
    PKKERNEL_ROUTINE KernelRoutine;
    PKRUNDOWN_ROUTINE RundownRoutine;
    PKNORMAL_ROUTINE NormalRoutine;
    PVOID NormalContext;
    PVOID SystemArgument1;
    PVOID SystemArgument2;
    CHAR ApcStateIndex;
    KPROCESSOR_MODE ApcMode;
    BOOLEAN Inserted;
} KAPC, *PKAPC;

typedef struct _FXSAVE_FORMAT {
    USHORT ControlWord;      /* +0x00: FCW (default 0x037F) */
    USHORT StatusWord;       /* +0x02: FSW */
    UCHAR  TagWord;          /* +0x04: FTW abridged (0x00 = semua empty) */
    UCHAR  Reserved1;        /* +0x05 */
    USHORT ErrorOpcode;      /* +0x06 */
    ULONG  ErrorOffset;      /* +0x08 */
    ULONG  ErrorSelector;    /* +0x0C */
    ULONG  DataOffset;       /* +0x10 */
    ULONG  DataSelector;     /* +0x14 */
    ULONG  MxCsr;            /* +0x18: MXCSR (default 0x00001F80) */
    ULONG  MxCsrMask;        /* +0x1C */
    UCHAR  FloatRegisters[128]; /* +0x20: ST0..ST7 / MM0..MM7 */
    UCHAR  XmmRegisters[128];   /* +0xA0: XMM0..XMM7 (32-bit mode) */
    UCHAR  Reserved2[224];      /* +0x120..0x1FF */
} FXSAVE_FORMAT, *PFXSAVE_FORMAT;

struct _TEB;

typedef struct _KTHREAD {
    DISPATCHER_HEADER Dispatcher;
    PVOID KernelStack;
    PVOID InitialStack;             // Batas atas stack
    PVOID StackLimit;               // Batas bawah stack (buat deteksi Stack Overflow)
    ULONGLONG VRuntime;
    ULONGLONG Weight;
    KTHREAD_STATE State;            // Ready? Running? Waiting?
    struct _RTL_BALANCED_NODE CfsNode;
    KWAIT_BLOCK WaitBlock[THREAD_WAIT_OBJECTS];
    PKWAIT_BLOCK WaitBlockList;
    PKQUEUE Queue;
    LIST_ENTRY WaitListEntry;       // Assume this needed
    LIST_ENTRY MutantListHead;
    KTIMER Timer;
    VEASTATUS WaitStatus;
    UCHAR WaitType;
    BOOLEAN WaitNext;
    KIRQL WaitIrql;
    KIRQL Irql;
    PKTRAP_FRAME TrapFrame;         // Nyimpen state register (EAX, EBX, EIP, dll) saat interrupt terjadi
    KAPC_STATE ApcState;
    PVOID Peb;
    CHAR Priority;                  // Prioritas thread ini
    ULONG ContextSwitches;          // Udah berapa kali thread ini dieksekusi? (Buat statistik)
    SHORT KernelApcDisable;         
    SHORT SpecialApcDisable;        
    KAPC_STATE SavedApcState;
    PKAPC_STATE ApcStatePointer[2];
    UCHAR ApcStateIndex;
    KSPIN_LOCK ApcQueueLock;
    BOOLEAN ApcQueueable;
    BOOLEAN Alertable;
    KAPC SuspendApc;
    KPROCESSOR_MODE WaitMode;
    PVOID ServiceTable;
    KPROCESSOR_MODE PreviousMode;
    UCHAR WaitReason;
    struct _TEB *Teb;
    ULONG SuspendCount;
    KDPC TimerDpc;
    ULONG_PTR CallbackStack;
    PFXSAVE_FORMAT FxSaveArea;
    UCHAR FxSaveBuffer[528];
    PVOID Win32Thread;
    BOOLEAN LargeStack;
    BOOLEAN InCfsTree;
} KTHREAD, *PKTHREAD;

_Static_assert(__builtin_offsetof(KTHREAD, Dispatcher) == 0,
               "KTHREAD dispatcher must be at offset zero");
_Static_assert(__builtin_offsetof(KTHREAD, KernelStack) == sizeof(DISPATCHER_HEADER),
               "KTHREAD KernelStack offset changed");
_Static_assert(__builtin_offsetof(KTHREAD, FxSaveArea) == 0x1AC,
               "Update the PtSwapContext FXSAVE offset");

typedef enum _KDPC_IMPORTANCE {
  LowImportance,
  MediumImportance,
  HighImportance,
  MediumHighImportance
} KDPC_IMPORTANCE;

static inline UCHAR KeGetCurrentProcessorNumber(VOID)
{
    UCHAR ProcNum;
    __asm__ volatile("movb %%fs:0x08, %0" : "=q"(ProcNum));
    return ProcNum;
}


VOID VEAPI HctSetIrql(KIRQL Irql);
static inline VOID KeSetCurrentIrql(UCHAR NewIrql)
{
    HctSetIrql(NewIrql);
}

static inline UCHAR KeGetCurrentIrql(VOID)
{
    UCHAR Irql;
    __asm__ volatile("movb %%fs:0x24, %0" : "=q"(Irql));
    return Irql;
}

VOID
VEAPI
KsRegisterSystemInterruptHandler(
    PVOID Handler,
    ULONG Vector
);

// #define KIRQL_DEBUG
#if defined (KIRQL_DEBUG)

KIRQL
VEAPI
KeRaiseIrqlInternal(
    KIRQL NewIrql,
    PCHAR Function,
    INT Line,
    PCHAR File
);

VOID
VEAPI
KeLowerIrqlInternal(
    KIRQL NewIrql,
    PCHAR Function,
    INT Line,
    PCHAR File
);

#define KeRaiseIrql(Irql) \
    KeRaiseIrqlInternal(Irql, __FUNCTION__, __LINE__, __FILE__)

#define KeLowerIrql(Irql) \
    KeLowerIrqlInternal(Irql, __FUNCTION__, __LINE__, __FILE__)

#else

KIRQL
VEAPI
KeRaiseIrql(KIRQL NewIrql);

VOID
VEAPI
KeLowerIrql(KIRQL NewIrql);

#endif

typedef struct _KREGISTER_FRAME KREGISTER_FRAME, *PKREGISTER_FRAME;
VOID
VEAFAST
KsUpdateSystemTime(
    IN PKTRAP_FRAME RegisterFrame,
    IN ULONG Increment,
    IN KIRQL Irql
);

VOID
VEAPI
KsiInitializeTimerList(VOID);

BOOLEAN
VEAPI
KsCancelTimer(
    IN OUT PKTIMER Timer
);

BOOLEAN
VEAPI
KsSetTimer(
    IN OUT PKTIMER Timer,
    IN LARGE_INTEGER DueTime,
    IN LONG Period OPTIONAL,
    IN PKDPC Dpc OPTIONAL
);

VOID
VEAPI
KsInitializeTimer(
    OUT PKTIMER Timer
);

ULONGLONG
VEAPI
KsQuerySystemTime(VOID);

ULONGLONG
VEAPI
KsQuerySystemTimeNs(VOID);

VOID
VEAPI
KsStallExecutionProcessor(
    IN ULONG Microseconds
);

ULONGLONG
VEAPI
KsiAdvanceSystemTime(
    IN ULONG Increment
);

VOID
VEAFAST
KsiDispatchInterrupt(VOID);

typedef struct _BLOCK_BOOT_2 BLOCK_BOOT_2, *PBLOCK_BOOT_2;

extern PBLOCK_BOOT_2 KsLoaderBlock;

/* BV */
VOID
VEAPI
BvInitializeDriver(IN PBLOCK_BOOT_2 BlockBoot2);

VEASTATUS
VEAPI
BvGetVideoInfo(
    OUT PVOID *FrameBufferBase,
    OUT PULONG Width,
    OUT PULONG Height,
    OUT PULONG Pitch,
    OUT PULONG BitsPerPixel,
    OUT PSIZE_T FrameBufferSize OPTIONAL
);

//
// From ReactOS. Object Type, Event Type
//

typedef enum _EVENT_TYPE {
  NotificationEvent,
  SynchronizationEvent
} EVENT_TYPE;

typedef enum _KOBJECTS
{
    EventNotificationObject = 0,
    EventSynchronizationObject = 1,
    MutantObject = 2,
    ProcessObject = 3,
    QueueObject = 4,
    SemaphoreObject = 5,
    ThreadObject = 6,
    GateObject = 7,
    TimerNotificationObject = 8,
    TimerSynchronizationObject = 9,
    Spare2Object = 10,
    Spare3Object = 11,
    Spare4Object = 12,
    Spare5Object = 13,
    Spare6Object = 14,
    Spare7Object = 15,
    Spare8Object = 16,
    Spare9Object = 17,
    ApcObject = 18,
    DpcObject = 19,
    DeviceQueueObject = 20,
    EventPairObject = 21,
    InterruptObject = 22,
    ProfileObject = 23,
    ThreadedDpcObject = 24,
    MaximumKernelObject = 25
} KOBJECTS;

VOID
VEAPI
KsInitializeDpc(
    IN PKDPC Dpc,
    IN PKDEFERRED_ROUTINE DeferredRoutine,
    IN PVOID DeferredContext
);

extern KDPC KiTimerExpireDpc;

VOID
VEAPI
KsInitializeSpinlock(IN PKSPIN_LOCK Lock);

#if defined(SPINLOCK_DBG)

VOID
VEAPI
KsAcquireSpinLockInternal(IN PKSPIN_LOCK Lock, OUT PKIRQL OldIrql, const PCHAR Function, const PCHAR File, INT Line);
#define KsAcquireSpinLock(Lock, Irql) \
    KsAcquireSpinLockInternal(Lock, Irql, __FUNCTION__, __FILE__, __LINE__)

VOID
VEAPI
KsReleaseSpinLockInternal(IN PKSPIN_LOCK Lock, IN KIRQL OldIrql, const PCHAR Function, const PCHAR File, INT Line);
#define KsReleaseSpinLock(Lock, Irql) \
    KsReleaseSpinLockInternal(Lock, Irql, __FUNCTION__, __FILE__, __LINE__)

VOID
VEAPI
KsAcquireSpinLockAtDpcLevelInternal(IN OUT PKSPIN_LOCK Lock, const PCHAR Function, const PCHAR File, INT Line);
#define KsAcquireSpinLockAtDpcLevel(Lock) \
    KsAcquireSpinLockAtDpcLevelInternal(Lock, __FUNCTION__, __FILE__, __LINE__)

VOID
VEAPI
KsReleaseSpinLockFromDpcLevelInternal(IN OUT PKSPIN_LOCK Lock, const PCHAR Function, const PCHAR File, INT Line);
#define KsReleaseSpinLockFromDpcLevel(Lock) \
    KsReleaseSpinLockFromDpcLevelInternal(Lock, __FUNCTION__, __FILE__, __LINE__)

#else

VOID
VEAPI
KsAcquireSpinLock(
    IN PKSPIN_LOCK Lock, 
    OUT PKIRQL OldIrql
) ACQUIRE(Lock);

VOID
VEAPI
KsReleaseSpinLock(
    IN PKSPIN_LOCK Lock,
    IN KIRQL OldIrql
) RELEASE(Lock);

VOID
VEAPI
KsAcquireSpinLockAtDpcLevel(
    IN OUT PKSPIN_LOCK Lock
) ACQUIRE(Lock);

VOID 
VEAPI
KsReleaseSpinLockFromDpcLevel(
    IN OUT PKSPIN_LOCK Lock
) RELEASE(Lock);

#endif /* SPINLOCK_DBG */

BOOLEAN
VEAPI
KsTryToAcquireSpinLockAtDpcLevel(IN OUT PKSPIN_LOCK Lock);

BOOLEAN
VEAPI
KsTryToAcquireSpinLock(IN OUT PKSPIN_LOCK Lock, OUT PKIRQL OldIrql);

typedef struct _KPRCB *PKPRCB;

VOID
VEAPI
KsiRetireDpcList(IN PKPRCB Prcb);

BOOLEAN
VEAPI
KsInsertQueueDpc(
    IN PKDPC Dpc,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
);

VOID
VEAPI
KsiTimerExpirationDpcRoutine(
    IN PKDPC Dpc,
    IN PVOID DeferredContext,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
);

extern KDPC KiTimerExpireDpc;

struct _KQUEUE
{
    DISPATCHER_HEADER Header;
    LIST_ENTRY EntryListHead;
    volatile ULONG CurrentCount;
    ULONG MaximumCount;
    LIST_ENTRY ThreadListHead;
};

VEASTATUS
VEAPI
KsWaitForSingleObject(
    IN PVOID Object
);

VEASTATUS
VEAPI
KsWaitForSingleObject2(
    IN PVOID Object,
    IN KWAIT_REASON WaitReason,
    IN KPROCESSOR_MODE WaitMode,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
);

VEASTATUS
VEAPI
KsWaitForMultipleObjects(
    IN ULONG ObjectCount,
    IN PVOID *Objects,
    IN KWAIT_TYPE WaitType,
    IN KPROCESSOR_MODE WaitMode,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
);

VOID
VEAPI
KsWaitTest(
    IN PDISPATCHER_HEADER SignaledObject
);

VOID
VEAPI
KsSignalDispatcherObject(
    IN PDISPATCHER_HEADER Object
);

VOID
VEAPI
KsInitializeQueue(
    IN PKQUEUE Queue,
    IN ULONG Count OPTIONAL
);

PLIST_ENTRY
VEAPI
KsInsertQueue(
    IN PKQUEUE Queue,
    IN PLIST_ENTRY ListEntry
);

PLIST_ENTRY
VEAPI
KsRemoveQueue(
    IN PKQUEUE Queue,
    IN KPROCESSOR_MODE WaitMode,
    IN PLARGE_INTEGER Timeout OPTIONAL
);

KIRQL
VEAPI
KsAcquireDispatcherLock(VOID);

VOID
VEAPI
KsReleaseDispatcherLock(KIRQL OldIrql);

LONG
VEAPI
KsSetEvent(
    IN PKEVENT Event,
    IN BOOLEAN Wait
);

LONG
VEAPI
KsResetEvent(
    IN PKEVENT Event
);

VOID
VEAPI
KsInitializeEvent(
    IN OUT PKEVENT Event,
    IN EVENT_TYPE Type,
    IN BOOLEAN State
);

VOID
VEAPI
KsClearEvent(PKEVENT Event);

//
// Kernel Mutant & Mutex
//

typedef struct _KMUTANT
{
    DISPATCHER_HEADER Header;
    LIST_ENTRY MutantListEntry;
    PKTHREAD OwnerThread;
    BOOLEAN Abandoned;
    UCHAR ApcDisable;
} KMUTANT, *PKMUTANT, KMUTEX, *PKMUTEX;

VOID
VEAPI
KsInitializeMutant(
    IN PKMUTANT Mutant,
    IN BOOLEAN InitialOwner
);

VOID
VEAPI
KsInitializeMutex(
    IN PKMUTEX Mutex,
    IN ULONG Level
);

LONG
VEAPI
KeReadStateMutant(
    IN PKMUTANT Mutant
);

LONG
VEAPI
KsReleaseMutant(
    IN PKMUTANT Mutant,
    IN BOOLEAN Wait
);

LONG
VEAPI
KsReleaseMutex(
    IN PKMUTEX Mutex,
    IN BOOLEAN Wait
);

//
// Kernel Semaphore
//

typedef struct _KSEMAPHORE {
    DISPATCHER_HEADER Header;
    LONG Limit;
} KSEMAPHORE, *PKSEMAPHORE;

VOID
VEAPI
KsInitializeSemaphore(
    IN PKSEMAPHORE Semaphore,
    IN LONG Count,
    IN LONG Limit
);

LONG
VEAPI
KsReadStateSemaphore(
    IN PKSEMAPHORE Semaphore
);

LONG
VEAPI
KsReleaseSemaphore(
    IN PKSEMAPHORE Semaphore,
    IN LONG Adjustment,
    IN BOOLEAN Wait
);

#define FAST_FAIL_STACK_COOKIE_CHECK_FAILED 0x02

VOID
VEAPI
KsMemoryBarrierWithoutFence(VOID);

typedef struct _LOOKASIDE_LIST_EX *PLOOKASIDE_LIST_EX;

typedef PVOID
(VEAPI *PALLOCATE_FUNCTION_EX)(
    _In_ POOL_TYPE PoolType,
    _In_ SIZE_T NumberOfBytes,
    _In_ ULONG Tag,
    _Inout_ PLOOKASIDE_LIST_EX Lookaside);

typedef PVOID
(VEAPI *PALLOCATE_FUNCTION)(
    _In_ POOL_TYPE PoolType,
    _In_ SIZE_T NumberOfBytes,
    _In_ ULONG Tag);

typedef VOID
(VEAPI *PFREE_FUNCTION_EX)(
    _In_ PVOID Buffer,
    _Inout_ PLOOKASIDE_LIST_EX Lookaside);

typedef VOID
(VEAPI *PFREE_FUNCTION)(
    _In_ PVOID Buffer);

#define GENERAL_LOOKASIDE_LAYOUT                \
    _ANONYMOUS_UNION union {                    \
        SLIST_HEADER ListHead;                  \
        SINGLE_LIST_ENTRY SingleListHead;       \
    } DUMMYUNIONNAME;                           \
    USHORT Depth;                               \
    USHORT MaximumDepth;                        \
    ULONG TotalAllocates;                       \
    _ANONYMOUS_UNION union {                    \
        ULONG AllocateMisses;                   \
        ULONG AllocateHits;                     \
    } DUMMYUNIONNAME2;                          \
    ULONG TotalFrees;                           \
    _ANONYMOUS_UNION union {                    \
        ULONG FreeMisses;                       \
        ULONG FreeHits;                         \
    } DUMMYUNIONNAME3;                          \
    POOL_TYPE Type;                             \
    ULONG Tag;                                  \
    ULONG Size;                                 \
    _ANONYMOUS_UNION union {                    \
        PALLOCATE_FUNCTION_EX AllocateEx;       \
        PALLOCATE_FUNCTION Allocate;            \
    } DUMMYUNIONNAME4;                          \
    _ANONYMOUS_UNION union {                    \
        PFREE_FUNCTION_EX FreeEx;               \
        PFREE_FUNCTION Free;                    \
    } DUMMYUNIONNAME5;                          \
    LIST_ENTRY ListEntry;                       \
    ULONG LastTotalAllocates;                   \
    _ANONYMOUS_UNION union {                    \
        ULONG LastAllocateMisses;               \
        ULONG LastAllocateHits;                 \
    } DUMMYUNIONNAME6;                          \
    ULONG Future[2];


typedef struct _GENERAL_LOOKASIDE {
    GENERAL_LOOKASIDE_LAYOUT
} GENERAL_LOOKASIDE, *PGENERAL_LOOKASIDE;

typedef struct _GENERAL_LOOKASIDE_POOL {
    GENERAL_LOOKASIDE_LAYOUT
} GENERAL_LOOKASIDE_POOL, *PGENERAL_LOOKASIDE_POOL;

typedef struct _PP_LOOKASIDE_LIST
{
    struct _GENERAL_LOOKASIDE *P;
    struct _GENERAL_LOOKASIDE *L;
} PP_LOOKASIDE_LIST, *PPP_LOOKASIDE_LIST;

typedef struct _LOOKASIDE_LIST_EX {
    GENERAL_LOOKASIDE_POOL L;
} LOOKASIDE_LIST_EX;

typedef struct _NPAGED_LOOKASIDE_LIST {
    GENERAL_LOOKASIDE L;
#if !defined(_AMD64_) && !defined(_IA64_)
    KSPIN_LOCK Lock__ObsoleteButDoNotDelete;
#endif
} NPAGED_LOOKASIDE_LIST, *PNPAGED_LOOKASIDE_LIST;

typedef struct _PAGED_LOOKASIDE_LIST {
    GENERAL_LOOKASIDE L;
#if !defined(_AMD64_) && !defined(_IA64_)
    // TODO: FAST_MUTEX Lock__ObsoleteButDoNotDelete;
#endif
} PAGED_LOOKASIDE_LIST, *PPAGED_LOOKASIDE_LIST;

#define EFLAGS_IF_BIT (1UL << 9)

FORCEINLINE
BOOLEAN
VEAPI
KsDisableInterrupts(VOID)
{
    ULONG_PTR Flags;

#if defined(__x86_64__)
    /* x86_64: Gunakan pushfq untuk simpan RFLAGS 64-bit */
    __asm__ __volatile__ (
        "pushfq\n\t"
        "pop %0\n\t"
        "cli"
        : "=r" (Flags)
        :
        : "memory"
    );
#else
    /* x86 32-bit: Gunakan pushfl untuk simpan EFLAGS 32-bit */
    __asm__ __volatile__ (
        "pushfl\n\t"
        "pop %0\n\t"
        "cli"
        : "=r" (Flags)
        :
        : "memory"
    );
#endif

    /* Cek apakah Bit 9 (IF) bernilai 1 */
    return ((Flags & EFLAGS_IF_BIT) != 0);
}

FORCEINLINE
VOID
VEAPI
KsRestoreInterrupts(IN BOOLEAN Enable)
{
    if (Enable)
    {
        __asm__ __volatile__ ("sti" ::: "memory");
    }
}

typedef enum _KAPC_ENVIRONMENT
{
    OriginalApcEnvironment,
    AttachedApcEnvironment,
    CurrentApcEnvironment,
    InsertApcEnvironment
} KAPC_ENVIRONMENT;

BOOLEAN
VEAPI
KsDpcRoutineRunning(VOID);

static inline LONG VEAPI InterlockedIncrement(PLONG Addend) {
    return __atomic_add_fetch(Addend, 1, __ATOMIC_SEQ_CST);
}

static inline LONG VEAPI InterlockedDecrement(PLONG Addend) {
    return __atomic_sub_fetch(Addend, 1, __ATOMIC_SEQ_CST);
}

VOID
VEAPI
KsDeliverApc(
    IN KPROCESSOR_MODE DeliveryMode,
    IN PKEXCEPTION_FRAME ExceptionFrame OPTIONAL,
    IN PKTRAP_FRAME TrapFrame OPTIONAL
);

VEASTATUS
VEAPI
KsDelayExecutionThread(
    IN KPROCESSOR_MODE WaitMode,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Interval
);

BOOLEAN
VEAPI
KsiDispatchSehException(
    IN PKTRAP_FRAME TrapFrame,
    IN VEASTATUS ExceptionCode
);

typedef struct _KSERVICE_TABLE_DESCRIPTOR
{
    PULONG_PTR Base;
    PULONG Count;
    ULONG Limit;
    PUCHAR Number;
} KSERVICE_TABLE_DESCRIPTOR, *PKSERVICE_TABLE_DESCRIPTOR;

// 1 for Thread, 1 for GUI thread?
#define SSDT_MAX_ENTRIES                2

extern KSERVICE_TABLE_DESCRIPTOR KsServiceTableDescriptor[SSDT_MAX_ENTRIES];
extern KSERVICE_TABLE_DESCRIPTOR KsServiceTableDescriptorShadow[SSDT_MAX_ENTRIES];

VOID
VEAPI
RmInitSyscall(VOID);

extern ULONG KsiServiceLimit;

#define KeGetPreviousMode() (((PKTHREAD)PtGetCurrentThread())->PreviousMode)

typedef struct _KGATE
{
    DISPATCHER_HEADER Header;
} KGATE, *PKGATE;

typedef struct _KGUARDED_MUTEX
{
    volatile LONG Count;
    PKTHREAD Owner;
    ULONG Contention;
    KGATE Gate;
    union {
        struct {
            SHORT KernelApcDisable;
            SHORT SpecialApcDisable;
        };
        ULONG CombinedApcDisable;
    };
} KGUARDED_MUTEX, *PKGUARDED_MUTEX;

typedef struct _FAST_MUTEX {
  volatile LONG Count;
  PKTHREAD Owner;
  ULONG Contention;
  KEVENT Event;
  ULONG OldIrql;
} FAST_MUTEX, *PFAST_MUTEX;

#define GM_LOCK_BIT          0x1
#define GM_LOCK_BIT_V        0x0
#define GM_LOCK_WAITER_WOKEN 0x2
#define GM_LOCK_WAITER_INC   0x4

VOID
VEAFAST
KsInitializeGate(IN PKGATE Gate);

VOID
VEAFAST
KsSignalGate(IN PKGATE Gate);

VEASTATUS
VEAFAST
KsWaitForGate(
    IN PKGATE Gate,
    IN KWAIT_REASON WaitReason,
    IN KPROCESSOR_MODE WaitMode
);

VOID
VEAFAST
KsiAcquireGuardedMutex(
    IN OUT PKGUARDED_MUTEX GuardedMutex
);

VOID
VEAPI
KsCheckForKernelApcDelivery(VOID);

BOOLEAN
VEAFAST
KsTryToAcquireGuardedMutex(IN OUT PKGUARDED_MUTEX GuardedMutex);

VOID
VEAFAST
KsReleaseGuardedMutexUnsafe(IN OUT PKGUARDED_MUTEX GuardedMutex);

VOID
VEAFAST
KsAcquireGuardedMutexUnsafe(IN OUT PKGUARDED_MUTEX GuardedMutex);

VOID
VEAFAST
KsReleaseGuardedMutex(IN OUT PKGUARDED_MUTEX GuardedMutex);

VOID
VEAFAST
KsAcquireGuardedMutex(IN PKGUARDED_MUTEX GuardedMutex);

VOID
VEAFAST
KsInitializeGuardedMutex(OUT PKGUARDED_MUTEX GuardedMutex);

#pragma pack(push, 1)

typedef struct _DATA_TABLE_ENTRY
{
    LIST_ENTRY Link;              // Doubly-linked list pointer (Flink/Blink)
    ANSI_STRING FilePath;      // Path file, misal: L"\System32\Drivers\ahci.ko"
    ANSI_STRING RegistryPath;  // Path registry, misal: L"\Services\ahci"
    PVOID ImageBase;             // Alamat virtual .ko di RAM
    ULONG ImageSize;             // Ukuran file/memory .ko
    PVOID EntryPoint;            // Pointer ke EntryMain / DriverEntry
    ULONG Flags;                 // Status (LDRP_DRIVER_LOADED, dll)
} DATA_TABLE_ENTRY, *PDATA_TABLE_ENTRY;

#pragma pack(pop)

VOID
VEAPI
KsiInitializeUserApc(
    IN PKTRAP_FRAME TrapFrame,
    IN PKNORMAL_ROUTINE NormalRoutine,
    IN PVOID NormalContext,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
);

VEASTATUS
VEAPI
VeaContinue(
    IN PKTRAP_FRAME ContextFrame,
    IN BOOLEAN TestAlert
);

VEASTATUS
VEAPI
VeaTerminateProcess(
    IN HANDLE ProcessHandle,
    IN VEASTATUS ExitStatus
);

VOID
VEAPI
KsInitializeApc(
    IN PKAPC Apc,
    IN PKTHREAD Thread,
    IN KAPC_ENVIRONMENT TargetEnvironment,
    IN PKKERNEL_ROUTINE KernelRoutine,
    IN PKRUNDOWN_ROUTINE RundownRoutine,
    IN PKNORMAL_ROUTINE NormalRoutine,
    IN KPROCESSOR_MODE Mode,
    IN PVOID Context
);

BOOLEAN
VEAPI
KsInsertQueueApc(
    IN PKAPC Apc,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
);

extern VEASTATUS VEAPI KsiCallUserMode(
    OUT PVOID *Result,
    OUT PULONG ResultLength
);

extern NORET VOID VEAPI KsiCallbackReturn(
    IN PKCALLOUT_FRAME Frame,
    IN VEASTATUS Status
);

extern NORET VOID VEAPI RiServiceExit(
    IN PKTRAP_FRAME TrapFrame
);

VEASTATUS
VEAPI
VeaCallbackReturn(
    IN PVOID Result OPTIONAL,
    IN ULONG ResultLength,
    IN VEASTATUS CallbackStatus
);

VEASTATUS
VEAPI
KsUserModeCallback(
    IN ULONG RoutineIndex,
    IN PVOID Argument,
    IN ULONG ArgumentLength,
    OUT PVOID *Result,
    OUT PULONG ResultLength
);

VOID
VEAPI
KiEnableSseAndFxsave(VOID);

VEASTATUS
VEAPI
VeaWaitForSingleObject(
    IN HANDLE Handle,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
);

VEASTATUS
VEAPI
VeaWaitForMultipleObjects(
    IN ULONG ObjectCount,
    IN PHANDLE Handles,
    IN KWAIT_TYPE WaitType,
    IN BOOLEAN Alertable,
    IN PLARGE_INTEGER Timeout OPTIONAL
);

extern PKUSER_SHARED_DATA KiUserSharedData;

FORCEINLINE
VOID
KsiWriteSharedSystemTime(
    OUT volatile KSYSTEM_TIME *Target,
    IN ULONGLONG Value
)
{
    LARGE_INTEGER Time;
    Time.QuadPart = Value;

    Target->High1Time = Time.HighPart;
    __ReadWriteBarrier();
    Target->LowPart   = Time.LowPart;
    __ReadWriteBarrier();
    Target->High2Time = Time.HighPart;
}

extern ULARGE_INTEGER KsiTick;

VOID
VEAPI
KsWriteSystemTime(
    OUT PKSYSTEM_TIME SystemTime,
    IN ULONGLONG NewTime
);

VOID
VEAPI
KsSetSystemTime(
    IN PLARGE_INTEGER NewTime,
    OUT PLARGE_INTEGER OldTime OPTIONAL
);

ULONGLONG
VEAPI
KsQueryInterruptTime(VOID);

LONG
VEAPI
KsPulseEvent(
    IN PKEVENT Event,
    IN BOOLEAN Wait
);

/* EOF */