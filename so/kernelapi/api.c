/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : api.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : API for Kernelapi
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <kernelapi_priv.h>
#include <psdk/veaso.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file api.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define DEFAULT_THREAD_STACK_SIZE (64 * 1024)

static HANDLE gFallbackProcessHeap = NULL;

/* PRIVATE ****************************************************************/

static VOID
VEAPI
BaseThreadStartup(
    IN PTHREAD_START_ROUTINE lpStartAddress,
    IN PVOID                  lpParameter
)
{
    ULONG ExitCode = 0;

    if (lpStartAddress != NULL)
    {
        ExitCode = lpStartAddress(lpParameter);
    }

    VeaTerminateThread(NtCurrentThread(), ExitCode);
    // ExitThread(ExitCode);
}

/* PUBLIC *****************************************************************/

//
// API for TIME
//

ULONGLONG
VEAPI
GetTickCount64(VOID)
{
    CONST KUSER_SHARED_DATA *SharedData = UserSharedData;
    ULONG High;
    ULONG Low;

    do
    {
        High = (ULONG)SharedData->TickCount.High1Time;
        Low  = SharedData->TickCount.LowPart;
    }
    while (High != (ULONG)SharedData->TickCount.High2Time);

    /* Konversi (TickCount * TickCountMultiplier) >> 24 ke milidetik tanpa overflow */
    return ((((ULONGLONG)Low * SharedData->TickCountMultiplier) >> 24) +
            (((ULONGLONG)High * SharedData->TickCountMultiplier) << 8));
}

ULONG
VEAPI
GetTickCount(VOID)
{
    return (ULONG)GetTickCount64();
}

VOID
VEAPI
GetSystemTimeAsFileTime(
    OUT LPFILETIME lpSystemTimeAsFileTime
)
{
    LARGE_INTEGER SystemTime;

    if (lpSystemTimeAsFileTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    lpSystemTimeAsFileTime->dwLowDateTime  = SystemTime.LowPart;
    lpSystemTimeAsFileTime->dwHighDateTime = (ULONG)SystemTime.HighPart;
}

VOID
VEAPI
GetSystemTime(
    OUT LPSYSTEMTIME lpSystemTime
)
{
    LARGE_INTEGER SystemTime;
    TIME_FIELDS TimeFields;

    if (lpSystemTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    RtlTimeToTimeFields(&SystemTime, &TimeFields);

    /* Mapping eksplisit karena urutan field SYSTEMTIME != TIME_FIELDS */
    lpSystemTime->wYear         = (USHORT)TimeFields.Year;
    lpSystemTime->wMonth        = (USHORT)TimeFields.Month;
    lpSystemTime->wDayOfWeek    = (USHORT)TimeFields.Weekday;
    lpSystemTime->wDay          = (USHORT)TimeFields.Day;
    lpSystemTime->wHour         = (USHORT)TimeFields.Hour;
    lpSystemTime->wMinute       = (USHORT)TimeFields.Minute;
    lpSystemTime->wSecond       = (USHORT)TimeFields.Second;
    lpSystemTime->wMilliseconds = (USHORT)TimeFields.Milliseconds;
}

VOID
VEAPI
GetLocalTime(
    OUT LPSYSTEMTIME lpLocalTime
)
{
    LARGE_INTEGER SystemTime, LocalTime;
    TIME_FIELDS TimeFields;

    if (lpLocalTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    RtlSystemTimeToLocalTime(&SystemTime, &LocalTime);
    RtlTimeToTimeFields(&LocalTime, &TimeFields);

    lpLocalTime->wYear         = (USHORT)TimeFields.Year;
    lpLocalTime->wMonth        = (USHORT)TimeFields.Month;
    lpLocalTime->wDayOfWeek    = (USHORT)TimeFields.Weekday;
    lpLocalTime->wDay          = (USHORT)TimeFields.Day;
    lpLocalTime->wHour         = (USHORT)TimeFields.Hour;
    lpLocalTime->wMinute       = (USHORT)TimeFields.Minute;
    lpLocalTime->wSecond       = (USHORT)TimeFields.Second;
    lpLocalTime->wMilliseconds = (USHORT)TimeFields.Milliseconds;
}

//
// API for HMODULE
//

HMODULE
VEAPI
GetModuleHandleA(
    IN PSTR lpModuleName OPTIONAL
)
{
    ANSI_STRING AnsiName;
    PVOID BaseAddress = NULL;
    VEASTATUS Status;

    if (lpModuleName == NULL)
    {
        PPEB Peb = NtCurrentPeb();
        return Peb ? (HMODULE)Peb->ImageBaseAddress : NULL;
    }

    RtlInitAnsiString(&AnsiName, lpModuleName);
    Status = LdrGetDllHandle(NULL, NULL, &AnsiName, &BaseAddress);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return NULL;
    }

    return (HMODULE)BaseAddress;
}

//
// API for KERNEL API
//

BOOL
WINAPI
DeviceIoControl(
    IN HANDLE       hDevice,
    IN ULONG        dwIoControlCode,
    IN PVOID        lpInBuffer OPTIONAL,
    IN ULONG        nInBufferSize,
    OUT PVOID       lpOutBuffer OPTIONAL,
    IN ULONG        nOutBufferSize,
    OUT PULONG      lpBytesReturned OPTIONAL,
    IN OUT LPOVERLAPPED lpOverlapped OPTIONAL
)
{
    UNREFERENCED_PARAMETER(lpOverlapped);

    if (lpBytesReturned != NULL)
    {
        *lpBytesReturned = 0;
    }

    OIP_INFORMATION IoStatus = { 0 };

    VEASTATUS Status = VeaDeviceIoControlFile(
        hDevice,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        dwIoControlCode,
        lpInBuffer,
        nInBufferSize,
        lpOutBuffer,
        nOutBufferSize
    );

    if (Status == STATUS_PENDING)
    {
        Status = VeaWaitForSingleObject(hDevice, FALSE, NULL);
        if (VEA_SUCCESS(Status))
        {
            Status = IoStatus.Status;
        }
    }

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] DeviceIoControl(0x%08lX) failed: Status=0x%08lX\n",
               dwIoControlCode, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    if (lpBytesReturned != NULL)
    {
        *lpBytesReturned = (ULONG)IoStatus.Information;
    }

    return TRUE;
}

HANDLE
WINAPI
CreateEventA(
    IN PSECURITY_ATTRIBUTES lpEventAttributes OPTIONAL,
    IN BOOL                 bManualReset,
    IN BOOL                 bInitialState,
    IN PSTR                 lpName OPTIONAL
)
{
    UNREFERENCED_PARAMETER(lpEventAttributes);

    EVENT_TYPE EventType = bManualReset ? NotificationEvent : SynchronizationEvent;

    ANSI_STRING ObjectName;
    OBJECT_ATTRIBUTES ObjAttr;
    POBJECT_ATTRIBUTES pObjAttr = NULL;

    if (lpName != NULL && lpName[0] != '\0')
    {
        RtlInitAnsiString(&ObjectName, lpName);
        InitializeObjectAttributes(
            &ObjAttr,
            &ObjectName,
            OBJ_CASE_INSENSITIVE,
            NULL,
            NULL
        );
        pObjAttr = &ObjAttr;
    }

    HANDLE hEvent = NULL;
    VEASTATUS Status = VeaCreateEvent(
        &hEvent,
        EVENT_ALL_ACCESS,
        pObjAttr,
        EventType,
        (BOOLEAN)(bInitialState != FALSE)
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] CreateEventA('%s') failed: Status=0x%08lX\n",
               lpName ? lpName : "(unnamed)", Status);
        BaseSetLastVeaError(Status);
        return NULL;
    }

    if (Status == STATUS_OBJECT_NAME_EXISTS)
    {
        BaseSetLastVeaError(Status);
    }

    return hEvent;
}

BOOL
WINAPI
SetEvent(
    IN HANDLE hEvent
)
{
    VEASTATUS Status = VeaSetEvent(hEvent, NULL);

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] SetEvent(%p) failed: Status=0x%08lX\n",
               hEvent, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

BOOL
WINAPI
ResetEvent(
    IN HANDLE hEvent
)
{
    VEASTATUS Status = VeaResetEvent(hEvent, NULL);

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] ResetEvent(%p) failed: Status=0x%08lX\n",
               hEvent, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

BOOL
WINAPI
PulseEvent(
    IN HANDLE hEvent
)
{
    VEASTATUS Status = VeaPulseEvent(hEvent, NULL);

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] PulseEvent(%p) failed: Status=0x%08lX\n",
               hEvent, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

ULONG
WINAPI
WaitForSingleObject(
    IN HANDLE hHandle,
    IN ULONG  dwMilliseconds
)
{
    LARGE_INTEGER Timeout;
    PLARGE_INTEGER pTimeout = NULL;

    if (dwMilliseconds != INFINITE)
    {
        /* Satuan 100-nanosecond relatif (negatif); 0 berarti poll tanpa menunggu */
        Timeout.QuadPart = -(LONGLONG)dwMilliseconds * 10000LL;
        pTimeout = &Timeout;
    }

    VEASTATUS Status = VeaWaitForSingleObject(hHandle, FALSE, pTimeout);

    switch (Status)
    {
        case STATUS_WAIT_0: /* atau STATUS_SUCCESS (0x00000000) */
            return WAIT_OBJECT_0;

        case STATUS_ABANDONED_WAIT_0:
            return WAIT_ABANDONED;

        case STATUS_TIMEOUT:
            return WAIT_TIMEOUT;

        default:
            BaseSetLastVeaError(Status);
            return WAIT_FAILED;
    }
}

VOID
WINAPI
Sleep(
    IN ULONG dwMilliseconds
)
{
    LARGE_INTEGER Interval;

    /* Sleep(0) -> Interval = 0 (yield timeslice ke thread lain yang siap jalan) */
    Interval.QuadPart = -(LONGLONG)dwMilliseconds * 10000LL;
    VeaDelayExecution(FALSE, &Interval);
}

HANDLE
WINAPI
CreateThread(
    IN PSECURITY_ATTRIBUTES   lpThreadAttributes OPTIONAL,
    IN SIZE_T                 dwStackSize,
    IN PTHREAD_START_ROUTINE lpStartAddress,
    IN PVOID                  lpParameter OPTIONAL,
    IN ULONG                  dwCreationFlags,
    OUT PULONG                lpThreadId OPTIONAL
)
{
    UNREFERENCED_PARAMETER(lpThreadAttributes);

    if (lpStartAddress == NULL)
    {
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return NULL;
    }

    SIZE_T StackSize = (dwStackSize != 0) ? dwStackSize : DEFAULT_THREAD_STACK_SIZE;
    StackSize = (StackSize + 0xFFF) & ~((SIZE_T)0xFFF);

    /* 1. Alokasikan stack untuk thread baru di usermode */
    PVOID StackMem = VirtualAlloc(
        NULL,
        StackSize,
        MEM_COMMIT | MEM_RESERVE,
        PAGE_READWRITE
    );
    if (StackMem == NULL)
    {
        return NULL;
    }

    ULONG_PTR StackTop = (ULONG_PTR)StackMem + StackSize;

    /* 2. Siapkan INITIAL_TEB */
    INITIAL_TEB InitialTeb;
    RtlZeroMemory(&InitialTeb, sizeof(INITIAL_TEB));
    InitialTeb.AllocatedStackBase = StackMem;
    InitialTeb.StackLimit          = StackMem;
    InitialTeb.StackBase           = (PVOID)StackTop;

    /* 3. Susun stack awal x86 untuk BaseThreadStartup(lpStartAddress, lpParameter) */
    PULONG_PTR InitialEsp = (PULONG_PTR)(StackTop - (3 * sizeof(ULONG_PTR)));
    InitialEsp[0] = 0;                         /* Fake return address (tidak pernah kembali) */
    InitialEsp[1] = (ULONG_PTR)lpStartAddress; /* Argumen 1 */
    InitialEsp[2] = (ULONG_PTR)lpParameter;    /* Argumen 2 */

    /* 4. Isi KTRAP_FRAME usermode awal */
    KTRAP_FRAME TrapFrame;
    RtlZeroMemory(&TrapFrame, sizeof(KTRAP_FRAME));
    TrapFrame.SegCs         = 0x1B; /* KGDT_R3_CODE | RPL_MASK */
    TrapFrame.SegDs         = 0x23; /* KGDT_R3_DATA | RPL_MASK */
    TrapFrame.SegEs         = 0x23; /* KGDT_R3_DATA | RPL_MASK */
    TrapFrame.SegFs         = 0x3B; /* KGDT_R3_TEB  | RPL_MASK */
    TrapFrame.SegGs         = 0x00;
    TrapFrame.HardwareSegSs = 0x23; /* Sesuaikan ke TrapFrame.SegSs jika field-nya SegSs */
    TrapFrame.EFlags        = 0x202; /* IF = 1 */
    TrapFrame.Eip           = (ULONG_PTR)BaseThreadStartup;
    TrapFrame.HardwareEsp   = (ULONG_PTR)InitialEsp; /* Sesuaikan ke TrapFrame.Esp jika perlu */

    /* 5. Buat thread kernel via syscall VeaCreateThread */
    HANDLE hThread = NULL;
    CLIENT_ID ClientId = { 0 };
    BOOLEAN CreateSuspended = (dwCreationFlags & CREATE_SUSPENDED) ? TRUE : FALSE;

    VEASTATUS Status = VeaCreateThread(
        &hThread,
        THREAD_ALL_ACCESS,
        NULL,
        (HANDLE)-1, /* NtCurrentProcess() */
        &ClientId,
        &TrapFrame,
        &InitialTeb,
        CreateSuspended
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/PROC] CreateThread failed: Status=0x%08lX\n", Status);
        VirtualFree(StackMem, 0, MEM_RELEASE);
        BaseSetLastVeaError(Status);
        return NULL;
    }

    if (lpThreadId != NULL)
    {
        *lpThreadId = (ULONG)(ULONG_PTR)ClientId.UniqueThread;
    }

    return hThread;
}

//
// API for MEMORY
//

PVOID
WINAPI
VirtualAlloc(
    IN PVOID  lpAddress OPTIONAL,
    IN SIZE_T dwSize,
    IN ULONG  flAllocationType,
    IN ULONG  flProtect
)
{
    if (dwSize == 0)
    {
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return NULL;
    }

    PVOID BaseAddress = lpAddress;
    SIZE_T RegionSize = dwSize;

    VEASTATUS Status = VeaAllocateVirtualMemory(
        NtCurrentProcess(),
        &BaseAddress,
        0,
        &RegionSize,
        flAllocationType,
        flProtect
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/MM] VirtualAlloc(Addr=%p, Size=0x%Ix) failed: Status=0x%08lX\n",
               lpAddress, dwSize, Status);
        BaseSetLastVeaError(Status);
        return NULL;
    }

    return BaseAddress;
}

BOOL
WINAPI
VirtualFree(
    IN PVOID  lpAddress,
    IN SIZE_T dwSize,
    IN ULONG  dwFreeType
)
{
    /* Kontrak Win32: MEM_RELEASE wajib diikuti dwSize == 0 */
    if (lpAddress == NULL || ((dwFreeType & MEM_RELEASE) && dwSize != 0))
    {
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return FALSE;
    }

    PVOID BaseAddress = lpAddress;
    SIZE_T RegionSize = dwSize;

    VEASTATUS Status = VeaFreeVirtualMemory(
        (HANDLE)-1, /* Current process */
        &BaseAddress,
        &RegionSize,
        dwFreeType
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/MM] VirtualFree(Addr=%p, Size=0x%Ix) failed: Status=0x%08lX\n",
               lpAddress, dwSize, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

HANDLE
WINAPI
GetProcessHeap(
    VOID
)
{
    PPEB Peb = NtCurrentPeb();
    if (Peb && Peb->ProcessHeap)
    {
        return (HANDLE)Peb->ProcessHeap;
    }

    if (!gFallbackProcessHeap)
    {
        gFallbackProcessHeap = RtlCreateHeap(
            HEAP_GROWABLE,
            NULL,
            0,
            0,
            NULL,
            NULL
        );
        if (Peb && gFallbackProcessHeap)
        {
            Peb->ProcessHeap = gFallbackProcessHeap;
        }
    }

    return gFallbackProcessHeap;
}

HANDLE
WINAPI
HeapCreate(
    IN DWORD  flOptions,
    IN SIZE_T dwInitialSize,
    IN SIZE_T dwMaximumSize
)
{
    ULONG Flags = (flOptions & (HEAP_NO_SERIALIZE |
                                HEAP_GENERATE_EXCEPTIONS |
                                HEAP_CREATE_ENABLE_EXECUTE)) | HEAP_GROWABLE;

    if (dwMaximumSize != 0)
    {
        Flags &= ~HEAP_GROWABLE;
    }

    HANDLE hHeap = RtlCreateHeap(
        Flags,
        NULL,
        dwMaximumSize,
        dwInitialSize,
        NULL,
        NULL
    );

    if (!hHeap)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }

    return hHeap;
}

BOOL
WINAPI
HeapDestroy(
    IN HANDLE hHeap
)
{
    if (!hHeap || hHeap == GetProcessHeap())
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (!RtlDestroyHeap(hHeap))
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }

    return TRUE;
}

PVOID
WINAPI
HeapAlloc(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN SIZE_T dwBytes
)
{
    if (!hHeap)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return NULL;
    }

    PVOID Ptr = RtlAllocateHeap(hHeap, dwFlags, dwBytes);
    if (!Ptr)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }

    return Ptr;
}

PVOID
WINAPI
HeapReAlloc(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN PVOID lpMem,
    IN SIZE_T dwBytes
)
{
    if (!hHeap)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return NULL;
    }

    if (!lpMem)
    {
        return HeapAlloc(hHeap, dwFlags, dwBytes);
    }

    PVOID Ptr = RtlReAllocateHeap(hHeap, dwFlags, lpMem, dwBytes);
    if (!Ptr)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    }

    return Ptr;
}

BOOL
WINAPI
HeapFree(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN PVOID lpMem
)
{
    if (!hHeap)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }

    if (!lpMem)
    {
        /* Standar Win32: HeapFree dengan lpMem == NULL dianggap sukses (no-op) */
        return TRUE;
    }

    if (!RtlFreeHeap(hHeap, dwFlags, lpMem))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    return TRUE;
}

SIZE_T
WINAPI
HeapSize(
    IN HANDLE  hHeap,
    IN DWORD   dwFlags,
    IN PVOID lpMem
)
{
    if (!hHeap || !lpMem)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return (SIZE_T)-1;
    }

    SIZE_T Sz = RtlSizeHeap(hHeap, dwFlags, (PVOID)lpMem);
    if (Sz == (SIZE_T)-1)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
    }

    return Sz;
}

HGLOBAL
WINAPI
GlobalAlloc(
    IN UINT   uFlags,
    IN SIZE_T dwBytes
)
{
    ULONG HeapFlags = (uFlags & GMEM_ZEROINIT) ? HEAP_ZERO_MEMORY : 0;
    PVEA_GMEM_HEADER Hdr = (PVEA_GMEM_HEADER)HeapAlloc(
        GetProcessHeap(),
        HeapFlags,
        sizeof(VEA_GMEM_HEADER) + dwBytes
    );
    if (!Hdr)
    {
        return NULL;
    }

    Hdr->Magic    = VEA_GMEM_MAGIC;
    Hdr->Flags    = uFlags;
    Hdr->Size     = dwBytes;
    Hdr->Reserved = 0;

    return (HGLOBAL)(Hdr + 1);
}

PVOID
WINAPI
GlobalLock(
    IN HGLOBAL hMem
)
{
    if (!hMem)
    {
        return NULL;
    }
    return (PVOID)hMem;
}

BOOL
WINAPI
GlobalUnlock(
    IN HGLOBAL hMem
)
{
    UNREFERENCED_PARAMETER(hMem);
    return TRUE;
}

SIZE_T
WINAPI
GlobalSize(
    IN HGLOBAL hMem
)
{
    if (!hMem)
    {
        return 0;
    }

    PVEA_GMEM_HEADER Hdr = ((PVEA_GMEM_HEADER)hMem) - 1;
    if (Hdr->Magic != VEA_GMEM_MAGIC)
    {
        return 0;
    }

    return Hdr->Size;
}

HGLOBAL
WINAPI
GlobalFree(
    IN HGLOBAL hMem
)
{
    if (!hMem)
    {
        return NULL;
    }

    PVEA_GMEM_HEADER Hdr = ((PVEA_GMEM_HEADER)hMem) - 1;
    if (Hdr->Magic == VEA_GMEM_MAGIC)
    {
        Hdr->Magic = 0;
        HeapFree(GetProcessHeap(), 0, Hdr);
    }

    return NULL;
}

/* EOF */