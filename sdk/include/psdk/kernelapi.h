#pragma once

#include <ndk/veauserdef.h>
#include <psdk/winuser.h>
#include "processthreadsapi.h"
#include "usererror.h"
#include <ndk/ptfunc.h>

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

/* EOF */