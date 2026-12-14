#pragma once

#include "procbind.h"
#include "obtype.h"
#include <teb.h>

typedef struct _ETHREAD {
    KTHREAD Tcb;                   // HARUS PALING ATAS!
    CLIENT_ID Cid;        // TID PID (Thread ID)
    LIST_ENTRY ThreadListEntry;    // Nyambungin thread ini ke ThreadListHead milik KPROCESS
    PVOID StartAddress;            // Alamat fungsi awal saat thread ini dibikin
    VEASTATUS ExitStatus;           // Kalau thread mati, dia ninggalin kode error di sini
    struct _EPROCESS *ThreadProcess;
    KSEMAPHORE KpcReplySemaphore;
    LIST_ENTRY KpcReplyChain;
    LIST_ENTRY IrpList;
    LIST_ENTRY PostBlockList;
    LIST_ENTRY ActiveTimerListHead;
    KSPIN_LOCK ActiveTimerListLock;
    PVOID VEAStartAddres;

    struct
    {
        BOOLEAN ThreadDelete;
        BOOLEAN BreakOnTermination;
        BOOLEAN DeadThread;
    } Settings;

    LARGE_INTEGER CreateTime;
    PVEA_TOKEN                ImpersonationToken;
    SECURITY_IMPERSONATION_LEVEL ImpersonationLevel;
    BOOLEAN                   ActiveImpersonationInfo;
} ETHREAD, *PETHREAD;

typedef struct _EJOB
{
    KEVENT Event;
    LIST_ENTRY JobLinks;
    LIST_ENTRY ProcessListHead;
    KSPIN_LOCK JobLock;
    ULONG TotalProcesses;
    ULONG ActiveProcesses;
    ULONG TotalTerminatedProcesses;
    ULONG LimitFlags;
    ULONG ActiveProcessLimit;
    ULONG JobFlags;
} EJOB, *PEJOB;

/* JOBOBJECT_BASIC_LIMIT_INFORMATION.LimitFlags constants */
#define JOB_OBJECT_LIMIT_WORKINGSET                 0x0001
#define JOB_OBJECT_LIMIT_PROCESS_TIME               0x0002
#define JOB_OBJECT_LIMIT_JOB_TIME                   0x0004
#define JOB_OBJECT_LIMIT_ACTIVE_PROCESS             0x0008
#define JOB_OBJECT_LIMIT_AFFINITY                   0x0010
#define JOB_OBJECT_LIMIT_PRIORITY_CLASS             0x0020
#define JOB_OBJECT_LIMIT_PRESERVE_JOB_TIME          0x0040
#define JOB_OBJECT_LIMIT_SCHEDULING_CLASS           0x0080
#define JOB_OBJECT_LIMIT_PROCESS_MEMORY             0x0100
#define JOB_OBJECT_LIMIT_JOB_MEMORY                 0x0200
#define JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION 0x0400
#define JOB_OBJECT_LIMIT_BREAKAWAY_OK               0x0800
#define JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK        0x1000
#define JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE          0x2000

/* JOBOBJECT_BASIC_UI_RESTRICTIONS.UIRestrictionsClass constants */
#define JOB_OBJECT_UILIMIT_NONE             0x0000
#define JOB_OBJECT_UILIMIT_HANDLES          0x0001
#define JOB_OBJECT_UILIMIT_READCLIPBOARD    0x0002
#define JOB_OBJECT_UILIMIT_WRITECLIPBOARD   0x0004
#define JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS 0x0008
#define JOB_OBJECT_UILIMIT_DISPLAYSETTINGS  0x0010
#define JOB_OBJECT_UILIMIT_GLOBALATOMS      0x0020
#define JOB_OBJECT_UILIMIT_DESKTOP          0x0040
#define JOB_OBJECT_UILIMIT_EXITWINDOWS      0x0080
#define JOB_OBJECT_UILIMIT_ALL              0x00FF
#define JOB_OBJECT_UILIMIT_VALID_FLAGS      0x00FF

/* JOBOBJECT_SECURITY_LIMIT_INFORMATION.SecurityLimitFlags constants */
#define JOB_OBJECT_SECURITY_NO_ADMIN          0x0001
#define JOB_OBJECT_SECURITY_RESTRICTED_TOKEN  0x0002
#define JOB_OBJECT_SECURITY_ONLY_TOKEN        0x0004
#define JOB_OBJECT_SECURITY_FILTER_TOKENS     0x0008

/* JOBOBJECT_END_OF_JOB_TIME_INFORMATION.EndOfJobTimeAction constants */
#define JOB_OBJECT_TERMINATE_AT_END_OF_JOB  0
#define JOB_OBJECT_POST_AT_END_OF_JOB       1

#define JOB_OBJECT_MSG_END_OF_JOB_TIME        1
#define JOB_OBJECT_MSG_END_OF_PROCESS_TIME    2
#define JOB_OBJECT_MSG_ACTIVE_PROCESS_LIMIT   3
#define JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO    4
#define JOB_OBJECT_MSG_NEW_PROCESS            6
#define JOB_OBJECT_MSG_EXIT_PROCESS           7
#define JOB_OBJECT_MSG_ABNORMAL_EXIT_PROCESS  8
#define JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT   9
#define JOB_OBJECT_MSG_JOB_MEMORY_LIMIT       10

#define JOB_OBJECT_ASSIGN_PROCESS           1
#define JOB_OBJECT_SET_ATTRIBUTES           2
#define JOB_OBJECT_QUERY                    4
#define JOB_OBJECT_TERMINATE                8
#define JOB_OBJECT_SET_SECURITY_ATTRIBUTES  16
#define JOB_OBJECT_IMPERSONATE              32
#define JOB_OBJECT_ALL_ACCESS               (VEA_STANDARD_RIGHTS_REQUIRED|VEA_SYNCHRONIZE|31)

typedef struct _EPROCESS {
    KPROCESS Pcb;                  // HARUS PALING ATAS! (Biar pointer EPROCESS bisa di-cast jadi KPROCESS)
    CLIENT_ID Cid;        // PID (Process ID)
    LIST_ENTRY ActiveProcessLinks; // Rantai yang nyambungin semua proses di VeaOS
    CHAR ImageFileName[16];        // Nama file, misal: "veakrnl.exe" atau "explorer.exe"
    PHANDLE_TABLE ObjectTable;             // Nanti dipakai buat nyimpen Handle (File, PnP Device, dll)
    struct _EPROCESS* ParentProcess; 
    WORKING_SET Vm;
    struct _PEB *Peb;
    ULONG JobStatus;

    struct
    {
        BOOLEAN ProcessDelete;
        BOOLEAN BreakOnTermination;
    } Settings;

    HANDLE UniqueProcessId;
    ULONG ActiveThreads;
    VEASTATUS ExitStatus;
    LIST_ENTRY ThreadListHead;
    HANDLE InheritedFromUniqueProcessId;
    PVOID SectionObject;
    PVOID SectionBaseAddress;
    LARGE_INTEGER CreateTime;
    RTL_AVL_TREE VadRoot;
    KSPIN_LOCK VadFreeHintLock;
    BOOLEAN AddressSpaceInitialized;
    BOOLEAN VmDeleted;
    ULONG CommitCharge;
    ULONG CommitChargePeak;
    KSPIN_LOCK VadLock;
    PVEA_TOKEN Token;
    PEJOB Job;
    LIST_ENTRY JobLinks;
} EPROCESS, *PEPROCESS;

typedef struct _KRUNQUEUE {
    RTL_RB_TREE CfsTree;
    PKTHREAD CurrentThread;
    ULONG TotalWeight;
    ULONG RunningTasks;
    ULONGLONG MinVRuntime;
    ULONG CpuId;
    KSPIN_LOCK SpinLock;
} KRUNQUEUE, *PKRUNQUEUE;

// defaulted size
#define PtThreadStackSize KERNEL_STACK_SIZE

extern POBJECT_TYPE PtEthreadType;
extern POBJECT_TYPE PtEprocessType;
extern LIST_ENTRY PtProcessList;
extern PEPROCESS PtSystemProcess;
extern KTHREAD PtSystemIdleThread[32];
extern KRUNQUEUE PtRunQueue[MAX_CPU];
extern LIST_ENTRY PtDeadThreadListHead;
extern LIST_ENTRY PtLoadedModuleList;

typedef VOID
(VEAPI KSTART_ROUTINE)(
  _In_ PVOID StartContext);
typedef KSTART_ROUTINE *PKSTART_ROUTINE;

typedef
VOID
(VEAPI *PKSYSTEM_ROUTINE)(
    PKSTART_ROUTINE StartRoutine,
    PVOID StartContext
);

typedef struct _KSTART_FRAME
{
    PKSYSTEM_ROUTINE SystemRoutine;
    PKSTART_ROUTINE StartRoutine;
    PVOID StartContext;
    BOOLEAN UserThread;
} KSTART_FRAME, *PKSTART_FRAME;

/* Frame Utuh untuk Kernel Thread */
typedef struct _KKINIT_FRAME
{
    KSWITCH_FRAME CtxSwitchFrame; /* Offset 0 -> Lokasi Thread->KernelStack */
    KSTART_FRAME StartFrame;      /* Offset sizeof(KSWITCH_FRAME) */
} KKINIT_FRAME, *PKKINIT_FRAME;

/* Frame Utuh untuk User Thread (Ring 3) */
typedef struct _KUINIT_FRAME
{
    KSWITCH_FRAME CtxSwitchFrame; /* Offset 0 -> Lokasi Thread->KernelStack */
    KSTART_FRAME StartFrame;      /* Offset sizeof(KSWITCH_FRAME) */
    KTRAP_FRAME TrapFrame;        /* Offset sizeof(KSWITCH_FRAME) + sizeof(KSTART_FRAME) */
} KUINIT_FRAME, *PKUINIT_FRAME;

typedef struct _INITIAL_TEB
{
    PVOID PreviousStackBase;
    PVOID PreviousStackLimit;
    PVOID StackBase;
    PVOID StackLimit;
    PVOID AllocatedStackBase;
} INITIAL_TEB, *PINITIAL_TEB;

//
// Process Access Types
//
#define PROCESS_TERMINATE                       0x0001
#define PROCESS_CREATE_THREAD                   0x0002
#define PROCESS_SET_SESSIONID                   0x0004
#define PROCESS_VM_OPERATION                    0x0008
#define PROCESS_VM_READ                         0x0010
#define PROCESS_VM_WRITE                        0x0020
#define PROCESS_CREATE_PROCESS                  0x0080
#define PROCESS_SET_QUOTA                       0x0100
#define PROCESS_SET_INFORMATION                 0x0200
#define PROCESS_QUERY_INFORMATION               0x0400
#define PROCESS_SUSPEND_RESUME                  0x0800
#define PROCESS_QUERY_LIMITED_INFORMATION       0x1000

#define PROCESS_ALL_ACCESS  (VEA_STANDARD_RIGHTS_REQUIRED | VEA_SYNCHRONIZE | 0xFFF)
#define THREAD_ALL_ACCESS   (VEA_STANDARD_RIGHTS_REQUIRED | VEA_SYNCHRONIZE | 0xFFFF)

extern PVOID PtpSystemSoBase;
extern PVOID PtpSystemSoSection;
extern PHANDLE_TABLE PtpCidTable;

typedef struct _INITIAL_PEB
{
    BOOLEAN InheritedAddressSpace;
    BOOLEAN ReadImageFileExecOptions;
    BOOLEAN BeingDebugged;
    union
    {
        BOOLEAN BitField;
        struct
        {
            BOOLEAN ImageUsesLargePages:1;
            BOOLEAN IsProtectedProcess:1;
            BOOLEAN IsLegacyProcess:1;
            BOOLEAN SpareBits:5;
        };
    };
    HANDLE Mutant;
} INITIAL_PEB, *PINITIAL_PEB;

#define PROCESS_CREATE_FLAGS_BREAKAWAY              0x00000001
#define PROCESS_CREATE_FLAGS_NO_DEBUG_INHERIT       0x00000002
#define PROCESS_CREATE_FLAGS_INHERIT_HANDLES        0x00000004
#define PROCESS_CREATE_FLAGS_OVERRIDE_ADDRESS_SPACE 0x00000008
#define PROCESS_CREATE_FLAGS_LARGE_PAGES            0x00000010
#define PROCESS_CREATE_FLAGS_ALL_LARGE_PAGE_FLAGS   PROCESS_CREATE_FLAGS_LARGE_PAGES
#define PROCESS_CREATE_FLAGS_LEGAL_MASK             (PROCESS_CREATE_FLAGS_BREAKAWAY | \
                                                     PROCESS_CREATE_FLAGS_NO_DEBUG_INHERIT | \
                                                     PROCESS_CREATE_FLAGS_INHERIT_HANDLES | \
                                                     PROCESS_CREATE_FLAGS_OVERRIDE_ADDRESS_SPACE | \
                                                     PROCESS_CREATE_FLAGS_ALL_LARGE_PAGE_FLAGS)

#define PROCESS_PRIORITY_IDLE_MIN               0
#define PROCESS_PRIORITY_IDLE_LOW               1
#define PROCESS_PRIORITY_IDLE_MID               2
#define PROCESS_PRIORITY_IDLE                   3
#define PROCESS_PRIORITY_BELOW_NORMAL_MIN       4
#define PROCESS_PRIORITY_BELOW_NORMAL_LOW       5
#define PROCESS_PRIORITY_BELOW_NORMAL           6
#define PROCESS_PRIORITY_BELOW_NORMAL_MAX       7
#define PROCESS_PRIORITY_NORMAL                 8
#define PROCESS_PRIORITY_NORMAL_FOREGROUND      9
#define PROCESS_PRIORITY_NORMAL_BOOST           10
#define PROCESS_PRIORITY_NORMAL_MAX             11
#define PROCESS_PRIORITY_ABOVE_NORMAL_MIN       12
#define PROCESS_PRIORITY_ABOVE_NORMAL           13
#define PROCESS_PRIORITY_ABOVE_NORMAL_MAX       14
#define PROCESS_PRIORITY_HIGH_MIN               15
#define PROCESS_PRIORITY_HIGH                   16
#define PROCESS_PRIORITY_HIGH_BOOST             17
#define PROCESS_PRIORITY_HIGH_MAX               18
#define PROCESS_PRIORITY_CRITICAL_MIN           19
#define PROCESS_PRIORITY_CRITICAL               20
#define PROCESS_PRIORITY_CRITICAL_BOOST         21
#define PROCESS_PRIORITY_CRITICAL_MAX           22
#define PROCESS_PRIORITY_REALTIME_LOW           23
#define PROCESS_PRIORITY_REALTIME               24
#define PROCESS_PRIORITY_REALTIME_FOREGROUND    25
#define PROCESS_PRIORITY_REALTIME_BOOST         26
#define PROCESS_PRIORITY_REALTIME_HIGH          27
#define PROCESS_PRIORITY_HYPERCRITICAL_MIN      28
#define PROCESS_PRIORITY_HYPERCRITICAL          29
#define PROCESS_PRIORITY_HYPERCRITICAL_MAX      30
#define PROCESS_PRIORITY_MAXIMUM                31

extern const ULONG PtpPriorityToWeight[32];

#define NtCurrentProcess()                      ((HANDLE)(LONG_PTR)-1)
#define ZwCurrentProcess()                      NtCurrentProcess()
#define NtCurrentThread()                       ((HANDLE)(LONG_PTR)-2)
#define ZwCurrentThread()                       NtCurrentThread()

typedef enum _PROCESSINFOCLASS
{
    ProcessBasicInformation = 0,
    ProcessQuotaLimits = 1,
    ProcessIoCounters = 2,
    ProcessVmCounters = 3,
    ProcessTimes = 4,
    ProcessBasePriority = 5,
    ProcessRaisePriority = 6,
    ProcessDebugPort = 7,
    ProcessExceptionPort = 8,
    ProcessAccessToken = 9,
    ProcessLdtInformation = 10,
    ProcessLdtSize = 11,
    ProcessDefaultHardErrorMode = 12,
    ProcessIoPortHandlers = 13,
    ProcessPooledUsageAndLimits = 14,
    ProcessWorkingSetWatch = 15,
    ProcessUserModeIOPL = 16,
    ProcessEnableAlignmentFaultFixup = 17,
    ProcessPriorityClass = 18,
    ProcessWx86Information = 19,
    ProcessHandleCount = 20,
    ProcessAffinityMask = 21,
    ProcessPriorityBoost = 22,
    ProcessDeviceMap = 23,
    ProcessSessionId = 24,
    ProcessWow64Information = 26,
    ProcessImageFileName = 27,
    ProcessLKEYInformation = 28,
    ProcessBreakOnTermination = 29,
    MaxProcessInfoClass
} PROCESSINFOCLASS;

typedef struct _PROCESS_BASIC_INFORMATION
{
    VEASTATUS ExitStatus;
    PPEB PebBaseAddress;
    ULONG_PTR AffinityMask;
    UCHAR BasePriority;
    ULONG_PTR UniqueProcessId;
    ULONG_PTR InheritedFromUniqueProcessId;
} PROCESS_BASIC_INFORMATION, *PPROCESS_BASIC_INFORMATION;

typedef enum _THREADINFOCLASS
{
    ThreadBasicInformation = 0,
    ThreadTimes = 1,
    ThreadPriority = 2,
    ThreadBasePriority = 3,
    ThreadAffinityMask = 4,
    ThreadImpersonationToken = 5,
    ThreadDescriptorTableEntry = 6,
    ThreadEnableAlignmentFaultFixup = 7,
    ThreadEventPair_Reusable = 8,
    ThreadQuerySetWin32StartAddress = 9,
    ThreadZeroTlsCell = 10,
    ThreadPerformanceCount = 11,
    ThreadAmILastThread = 12,
    ThreadIdealProcessor = 13,
    ThreadPriorityBoost = 14,
    ThreadSetTlsArrayAddress = 15,
    ThreadIsIoPending = 16,
    ThreadHideFromDebugger = 17,
    ThreadBreakOnTermination = 18,
    MaxThreadInfoClass
} THREADINFOCLASS;

typedef struct _THREAD_BASIC_INFORMATION
{
    VEASTATUS ExitStatus;
    PTEB TebBaseAddress;
    CLIENT_ID ClientId;
    ULONG_PTR AffinityMask;
    LONG Priority;
    LONG BasePriority;
} THREAD_BASIC_INFORMATION, *PTHREAD_BASIC_INFORMATION;

#define PROCESS_DUP_HANDLE               (0x0040)

#define THREAD_TERMINATE                 (0x0001)
#define THREAD_SUSPEND_RESUME            (0x0002)
#define THREAD_ALERT                     (0x0004)
#define THREAD_GET_CONTEXT               (0x0008)
#define THREAD_SET_CONTEXT               (0x0010)
#define THREAD_SET_INFORMATION           (0x0020)
#define THREAD_QUERY_INFORMATION         (0x0040)
#define THREAD_SET_THREAD_TOKEN          (0x0080)
#define THREAD_IMPERSONATE               (0x0100)
#define THREAD_DIRECT_IMPERSONATION      (0x0200)
#define THREAD_SET_LIMITED_INFORMATION   (0x0400)
#define THREAD_QUERY_LIMITED_INFORMATION (0x0800)

extern PVOID PtpSystemSoEntryPoint;
extern PVOID PtpSystemSoEntryPoint ;
extern PVOID KsUserApcDispatcher ;
extern PVOID KsUserExceptionDispatcher ;
extern PVOID KsUserCallbackDispatcher ;
extern PVOID KsRaiseUserExceptionDispatcher ;

typedef enum _VEAPI_THREAD_CALLOUT_TYPE
{
    VeapiThreadCalloutInitialize = 0,
    VeapiThreadCalloutExit       = 1
} VEAPI_THREAD_CALLOUT_TYPE;

typedef VEASTATUS (VEAPI *PVEAPI_PROCESS_CALLOUT)(
    IN PEPROCESS Process,
    IN BOOLEAN Create
);

typedef VEASTATUS (VEAPI *PVEAPI_THREAD_CALLOUT)(
    IN PETHREAD Thread,
    IN VEAPI_THREAD_CALLOUT_TYPE Type
);

typedef struct _VEAPI_CALLOUTS_FPNS
{
    PVEAPI_PROCESS_CALLOUT  ProcessCallout;
    PVEAPI_THREAD_CALLOUT   ThreadCallout;
    ULONG                   WindowStationObjectSize;
    ULONG                   DesktopObjectSize;
    POB_DELETE_ROUTINE      WindowStationDeleteProcedure;
    POB_PARSE_ROUTINE       WindowStationParseProcedure;
    POB_OKAYTOCLOSE_METHOD  WindowStationOkToCloseProcedure;
    POB_DELETE_ROUTINE      DesktopDeleteProcedure;
    POB_OPEN_METHOD         DesktopOpenProcedure;
    POB_CLOSE_METHOD        DesktopCloseProcedure;
    POB_OKAYTOCLOSE_METHOD  DesktopOkToCloseProcedure;
} VEAPI_CALLOUTS_FPNS, *PVEAPI_CALLOUTS_FPNS;

extern VEAPI_CALLOUTS_FPNS PtpVeapiCallouts;

typedef enum _PTVEAPIJOBCALLOUTTYPE
{
   PtVEAPIJobCalloutSetInformation = 0,
   PtVEAPIJobCalloutAddProcess = 1,
   PtVEAPIJobCalloutTerminate = 2,
} PTVEAPIJOBCALLOUTTYPE;

#define PROCESS_PRIORITY_CLASS_UNKNOWN      0
#define PROCESS_PRIORITY_CLASS_IDLE         1
#define PROCESS_PRIORITY_CLASS_NORMAL       2
#define PROCESS_PRIORITY_CLASS_HIGH         3
#define PROCESS_PRIORITY_CLASS_REALTIME     4
#define PROCESS_PRIORITY_CLASS_BELOW_NORMAL 5
#define PROCESS_PRIORITY_CLASS_ABOVE_NORMAL 6

typedef struct _PROCESS_ACCESS_TOKEN {
    HANDLE Token;
    HANDLE Thread;
} PROCESS_ACCESS_TOKEN, *PPROCESS_ACCESS_TOKEN;

typedef struct _PROCESS_PRIORITY_CLASS {
    BOOLEAN Foreground;
    UCHAR   PriorityClass;
} PROCESS_PRIORITY_CLASS, *PPROCESS_PRIORITY_CLASS;

extern POBJECT_TYPE SfTokenObjectType;

/* EOF */