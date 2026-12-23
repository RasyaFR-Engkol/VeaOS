#pragma once

#include <ndk/veauserdef.h>
#include <psdk/winuser.h>
#include "processthreadsapi.h"
#include "usererror.h"
#include <ndk/ptfunc.h>

#ifndef WINAPI
    #define WINAPI VEAPI
#endif

ULONG
VEAPI
BaseSetLastVeaError(
    IN VEASTATUS Status
);

DWORD
VEAPI
GetLastError(VOID);

VOID
VEAPI
SetLastError(
    IN DWORD dwErrCode
);

HANDLE
VEAPI
OpenJobObjectA(
    IN DWORD dwDesiredAccess,
    IN BOOL bInheritHandle,
    IN PSTR lpName
);

HANDLE
VEAPI
CreateJobObjectA(
    IN LPSECURITY_ATTRIBUTES lpJobAttributes OPTIONAL,
    IN PSTR lpName OPTIONAL
);

BOOL
VEAPI
AssignProcessToJobObject(
    IN HANDLE hJob,
    IN HANDLE hProcess
);

BOOL
VEAPI
TerminateJobObject(
    IN HANDLE hJob,
    IN UINT uExitCode
);

ULONGLONG
VEAPI
GetTickCount64(VOID);

ULONG
VEAPI
GetTickCount(VOID);

VOID
VEAPI
GetLocalTime(
    OUT LPSYSTEMTIME lpLocalTime
);

VOID
VEAPI
GetSystemTime(
    OUT LPSYSTEMTIME lpSystemTime
);

VOID
VEAPI
GetSystemTimeAsFileTime(
    OUT LPFILETIME lpSystemTimeAsFileTime
);

HMODULE
VEAPI
GetModuleHandleA(
    IN PSTR lpModuleName OPTIONAL
);

BOOL
WINAPI
CloseHandle(
    IN HANDLE hObject
);

BOOL
WINAPI
ReadFile(
    IN  HANDLE       hFile,
    OUT PVOID        lpBuffer,
    IN  ULONG        nNumberOfBytesToRead,
    OUT PULONG       lpNumberOfBytesRead OPTIONAL,
    IN  LPOVERLAPPED lpOverlapped OPTIONAL
);

ULONG
WINAPI
GetFileSize(
    IN  HANDLE hFile,
    OUT PULONG lpFileSizeHigh OPTIONAL
);

DWORD
WINAPI
GetFileAttributesA(
    IN PSTR lpFileName
);

HANDLE
WINAPI
CreateFileA(
    IN PSTR                  lpFileName,
    IN ULONG                 dwDesiredAccess,
    IN ULONG                 dwShareMode,
    IN PSECURITY_ATTRIBUTES  lpSecurityAttributes,
    IN ULONG                 dwCreationDisposition,
    IN ULONG                 dwFlagsAndAttributes,
    IN HANDLE                hTemplateFile
);

BOOL
WINAPI
CreateDirectoryA(
    IN PSTR lpPathName,
    IN PSECURITY_ATTRIBUTES lpSecurityAttributes OPTIONAL
);

#define CreateDirectory CreateDirectoryA

#define COPY_FILE_FAIL_IF_EXISTS 0x00000001
#define COPY_FILE_RESTARTABLE    0x00000002

#define PROGRESS_CONTINUE 0
#define PROGRESS_CANCEL   1
#define PROGRESS_STOP     2
#define PROGRESS_QUIET    3

#define CALLBACK_CHUNK_FINISHED 0
#define CALLBACK_STREAM_SWITCH  1

typedef DWORD (CALLBACK *LPPROGRESS_ROUTINE)(
    LARGE_INTEGER TotalFileSize,
    LARGE_INTEGER TotalBytesTransferred,
    LARGE_INTEGER StreamSize,
    LARGE_INTEGER StreamBytesTransferred,
    DWORD dwStreamNumber,
    DWORD dwCallbackReason,
    HANDLE hSourceFile,
    HANDLE hDestinationFile,
    PVOID lpData
);

BOOL
WINAPI
CopyFileA(
    IN PSTR lpExistingFileName,
    IN PSTR lpNewFileName,
    IN BOOL bFailIfExists
);

BOOL
WINAPI
CopyFileExA(
    IN PSTR lpExistingFileName,
    IN PSTR lpNewFileName,
    IN LPPROGRESS_ROUTINE lpProgressRoutine OPTIONAL,
    IN PVOID lpData OPTIONAL,
    IN BOOL *pbCancel OPTIONAL,
    IN DWORD dwCopyFlags
);

#define CopyFile   CopyFileA
#define CopyFileEx CopyFileExA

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
);

HANDLE
WINAPI
CreateEventA(
    IN PSECURITY_ATTRIBUTES lpEventAttributes OPTIONAL,
    IN BOOL                 bManualReset,
    IN BOOL                 bInitialState,
    IN PSTR                 lpName OPTIONAL
);

ULONG
WINAPI
WaitForSingleObject(
    IN HANDLE hHandle,
    IN ULONG  dwMilliseconds
);

VOID
WINAPI
Sleep(
    IN ULONG dwMilliseconds
);

HANDLE
WINAPI
CreateThread(
    IN PSECURITY_ATTRIBUTES   lpThreadAttributes OPTIONAL,
    IN SIZE_T                 dwStackSize,
    IN PTHREAD_START_ROUTINE lpStartAddress,
    IN PVOID                  lpParameter OPTIONAL,
    IN ULONG                  dwCreationFlags,
    OUT PULONG                lpThreadId OPTIONAL
);

VOID
WINAPI
ExitThread(
    IN ULONG dwExitCode
);

BOOL
WINAPI
VirtualFree(
    IN PVOID  lpAddress,
    IN SIZE_T dwSize,
    IN ULONG  dwFreeType
);

PVOID
WINAPI
VirtualAlloc(
    IN PVOID  lpAddress OPTIONAL,
    IN SIZE_T dwSize,
    IN ULONG  flAllocationType,
    IN ULONG  flProtect
);

HANDLE
WINAPI
GetProcessHeap(
    VOID
);

HANDLE
WINAPI
HeapCreate(
    IN DWORD  flOptions,
    IN SIZE_T dwInitialSize,
    IN SIZE_T dwMaximumSize
);

BOOL
WINAPI
HeapDestroy(
    IN HANDLE hHeap
);

PVOID
WINAPI
HeapAlloc(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN SIZE_T dwBytes
);

PVOID
WINAPI
HeapReAlloc(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN PVOID lpMem,
    IN SIZE_T dwBytes
);

BOOL
WINAPI
HeapFree(
    IN HANDLE hHeap,
    IN DWORD  dwFlags,
    IN PVOID lpMem
);

SIZE_T
WINAPI
HeapSize(
    IN HANDLE  hHeap,
    IN DWORD   dwFlags,
    IN PVOID lpMem
);

BOOL
WINAPI
PulseEvent(
    IN HANDLE hEvent
);

BOOL
WINAPI
SetEvent(
    IN HANDLE hEvent
);

BOOL
WINAPI
ResetEvent(
    IN HANDLE hEvent
);

BOOL
WINAPI
ResetEvent(
    IN HANDLE hEvent
);

ULONG
WINAPI
SetFilePointer(
    IN     HANDLE hFile,
    IN     LONG   lDistanceToMove,
    IN OUT PLONG  lpDistanceToMoveHigh OPTIONAL,
    IN     ULONG  dwMoveMethod
);

HANDLE
WINAPI
FindFirstFileA(
    IN  PCSTR             lpFileName,
    OUT PWIN32_FIND_DATAA lpFindFileData
);

BOOL
WINAPI
FindNextFileA(
    IN  HANDLE            hFindFile,
    OUT PWIN32_FIND_DATAA lpFindFileData
);

BOOL
WINAPI
FindClose(
    IN OUT HANDLE hFindFile
);

SIZE_T
WINAPI
GlobalSize(
    IN HGLOBAL hMem
);

BOOL
WINAPI
GlobalUnlock(
    IN HGLOBAL hMem
);

PVOID
WINAPI
GlobalLock(
    IN HGLOBAL hMem
);

HGLOBAL
WINAPI
GlobalAlloc(
    IN UINT   uFlags,
    IN SIZE_T dwBytes
);

HGLOBAL
WINAPI
GlobalFree(
    IN HGLOBAL hMem
);

BOOL
VEAPI
CreateProcessAsUserA(
    IN     HANDLE                hToken,
    IN     PSTR                  lpApplicationName,
    IN     PSTR                  lpCommandLine,
    IN     LPSECURITY_ATTRIBUTES lpProcessAttributes,
    IN     LPSECURITY_ATTRIBUTES lpThreadAttributes,
    IN     BOOL                  bInheritHandles,
    IN     DWORD                 dwCreationFlags,
    IN     PVOID                 lpEnvironment,
    IN     PSTR                  lpCurrentDirectory,
    IN     LPSTARTUPINFOA        lpStartupInfo,
    OUT    LPPROCESS_INFORMATION lpProcessInformation
);

DWORD
VEAPI
GetEnvironmentVariableA(
    IN  PCSTR lpName,
    OUT PCHAR lpBuffer,
    IN  DWORD nSize
);

DWORD
VEAPI
ExpandEnvironmentStringsA(
    IN  PCSTR lpSrc,
    OUT PCHAR lpDst,
    IN  DWORD nSize
);

PCHAR
VEAPI
GetEnvironmentStringsA(VOID);

BOOL
VEAPI
FreeEnvironmentStringsA(
    IN PCHAR penv
);

BOOL
WINAPI
WriteFile(
    IN  HANDLE       hFile,
    IN  CONST VOID  *lpBuffer,
    IN  ULONG        nNumberOfBytesToWrite,
    OUT PULONG       lpNumberOfBytesWritten OPTIONAL,
    IN  LPOVERLAPPED lpOverlapped OPTIONAL
);

#define TLS_OUT_OF_INDEXES  ((DWORD)0xFFFFFFFF)
#define TLS_MINIMUM_AVAILABLE 64

DWORD
WINAPI
TlsAlloc(VOID);

PVOID
WINAPI
TlsGetValue(
    IN DWORD dwTlsIndex
);

BOOL
WINAPI
TlsSetValue(
    IN DWORD dwTlsIndex,
    IN PVOID lpTlsValue
);

BOOL
WINAPI
TlsFree(
    IN DWORD dwTlsIndex
);

BOOL
WINAPI
ReadConsoleA(
    IN  HANDLE hConsoleInput,
    OUT PVOID  lpBuffer,
    IN  DWORD  nNumberOfCharsToRead,
    OUT PDWORD lpNumberOfCharsRead,
    IN  PVOID  pInputControl
);

BOOL
WINAPI
WriteConsoleA(
    IN  HANDLE  hConsoleOutput,
    IN  PVOID  lpBuffer,
    IN  DWORD   nNumberOfCharsToWrite,
    OUT PDWORD  lpNumberOfCharsWritten,
    IN  PVOID   lpReserved
);

BOOL
WINAPI
AllocConsole(VOID);

HANDLE
WINAPI
GetStdHandle(DWORD nStdHandle);

#define CONSOLE_HANDLE_SIGNATURE    0x3
#define IsConsoleHandle(h)          ((((ULONG_PTR)(h)) & 0x3) == CONSOLE_HANDLE_SIGNATURE)

/* EOF */