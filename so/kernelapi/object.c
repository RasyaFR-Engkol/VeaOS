/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : object.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Object Kernel API
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <kernelapi.h>
#include <kernelapi_priv.h>

/* Revision History ------------------------------------------------------
- DATE       : 01-12-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Creating file object.c
- --------------------------------------------------------------------- */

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
)
{
    UNREFERENCED_PARAMETER(lpSecurityAttributes);
    UNREFERENCED_PARAMETER(hTemplateFile);

    if (!lpFileName || lpFileName[0] == '\0')
    {
        DPRINT("[KERNELAPI/OBJ] CreateFileA: empty lpFileName\n");
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }

    CHAR NormalizedPath[MAX_PATH];
    VEASTATUS NormStatus = RtlNormalizePath(lpFileName, NormalizedPath);
    if (!VEA_SUCCESS(NormStatus))
    {
        DPRINT("[KERNELAPI/OBJ] CreateFileA: RtlNormalizePath('%s') failed: 0x%08lX\n",
               lpFileName, NormStatus);
        BaseSetLastVeaError(NormStatus);
        return INVALID_HANDLE_VALUE;
    }

    ULONG NtDisposition;
    switch (dwCreationDisposition)
    {
        case CREATE_NEW:        NtDisposition = FILE_CREATE;       break;
        case CREATE_ALWAYS:     NtDisposition = FILE_OVERWRITE_IF; break;
        case OPEN_EXISTING:     NtDisposition = FILE_OPEN;         break;
        case OPEN_ALWAYS:       NtDisposition = FILE_OPEN_IF;      break;
        case TRUNCATE_EXISTING: NtDisposition = FILE_OVERWRITE;    break;
        default:
            DPRINT("[KERNELAPI/OBJ] CreateFileA: invalid disposition=%lu\n",
                   dwCreationDisposition);
            BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
            return INVALID_HANDLE_VALUE;
    }

    ANSI_STRING ObjectName;
    RtlInitAnsiString(&ObjectName, NormalizedPath);

    OBJECT_ATTRIBUTES ObjAttr;
    InitializeObjectAttributes(
        &ObjAttr,
        &ObjectName,
        OBJ_CASE_INSENSITIVE,
        NULL,
        NULL
    );

    ULONG CreateOptions = FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE;
    ACCESS_MASK Access  = dwDesiredAccess | VEA_SYNCHRONIZE;

    HANDLE hFile = INVALID_HANDLE_VALUE;
    OIP_INFORMATION IoStatus = { 0 };

    VEASTATUS Status = VeaCreateFile(
        &hFile,
        Access,
        &ObjAttr,
        &IoStatus,
        NULL,
        dwFlagsAndAttributes,
        dwShareMode,
        NtDisposition,
        CreateOptions,
        NULL,
        0
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] CreateFileA('%s' -> '%s') failed: Status=0x%08lX\n",
               lpFileName, NormalizedPath, Status);
        BaseSetLastVeaError(Status);
        return INVALID_HANDLE_VALUE;
    }

    DPRINT("[KERNELAPI/OBJ] CreateFileA('%s' -> '%s') -> hFile=%p (Info=%lu)\n",
           lpFileName, NormalizedPath, hFile, (ULONG)IoStatus.Information);
    return hFile;
}

ULONG
WINAPI
GetFileSize(
    IN  HANDLE hFile,
    OUT PULONG lpFileSizeHigh OPTIONAL
)
{
    OIP_INFORMATION IoStatus = { 0 };
    FILE_STANDARD_INFORMATION FileInfo = { 0 };

    VEASTATUS Status = VeaQueryInformationFile(
        hFile,
        &IoStatus,
        &FileInfo,
        sizeof(FileInfo),
        FileStandardInformation
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] GetFileSize(hFile=%p) failed: Status=0x%08lX\n",
               hFile, Status);
        BaseSetLastVeaError(Status);
        if (lpFileSizeHigh)
        {
            *lpFileSizeHigh = 0;
        }
        return INVALID_FILE_SIZE; /* 0xFFFFFFFF */
    }

    DPRINT("[KERNELAPI/OBJ] GetFileSize(hFile=%p) -> Low=%lu High=%ld (IoInfo=%lu)\n",
           hFile,
           FileInfo.EndOfFile.LowPart,
           FileInfo.EndOfFile.HighPart,
           (ULONG)IoStatus.Information);

    if (lpFileSizeHigh)
    {
        *lpFileSizeHigh = (ULONG)FileInfo.EndOfFile.HighPart;
    }

    return FileInfo.EndOfFile.LowPart;
}

BOOL
WINAPI
ReadFile(
    IN  HANDLE       hFile,
    OUT PVOID        lpBuffer,
    IN  ULONG        nNumberOfBytesToRead,
    OUT PULONG       lpNumberOfBytesRead OPTIONAL,
    IN  LPOVERLAPPED lpOverlapped OPTIONAL
)
{
    UNREFERENCED_PARAMETER(lpOverlapped);

    if (lpNumberOfBytesRead)
    {
        *lpNumberOfBytesRead = 0;
    }

    OIP_INFORMATION IoStatus = { 0 };

    VEASTATUS Status = VeaReadFile(
        hFile,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        lpBuffer,
        nNumberOfBytesToRead,
        NULL,
        NULL
    );

    if (Status == STATUS_END_OF_FILE)
    {
        DPRINT("[KERNELAPI/OBJ] ReadFile(hFile=%p) reached EOF\n", hFile);
        return TRUE;
    }

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] ReadFile(hFile=%p, len=%lu) failed: Status=0x%08lX\n",
               hFile, nNumberOfBytesToRead, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    if (lpNumberOfBytesRead)
    {
        *lpNumberOfBytesRead = (ULONG)IoStatus.Information;
    }

    DPRINT("[KERNELAPI/OBJ] ReadFile(hFile=%p) -> Read=%lu/%lu\n",
           hFile, (ULONG)IoStatus.Information, nNumberOfBytesToRead);
    return TRUE;
}

BOOL
WINAPI
CloseHandle(
    IN HANDLE hObject
)
{
    if (hObject == NULL || hObject == INVALID_HANDLE_VALUE)
    {
        DPRINT("[KERNELAPI/OBJ] CloseHandle: invalid handle %p\n", hObject);
        return FALSE;
    }

    DPRINT("[KERNELAPI/OBJ] CloseHandle(%p)\n", hObject);
    VeaClose(hObject);
    return TRUE;
    /* TODO: Nanti kalau VeaClose udah return VEASTATUS:
     * VEASTATUS Status = VeaClose(hObject);
     * return VEA_SUCCESS(Status);
     */
}

/* EOF */