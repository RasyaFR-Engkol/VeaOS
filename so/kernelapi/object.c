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
#include <concmd.h>
#include <csr/csrmsg.h>

/* Revision History ------------------------------------------------------
- DATE       : 01-12-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Creating file object.c
- --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static RTL_CRITICAL_SECTION gConsoleLock;
static BOOL gConsoleLockInitialized = FALSE;
static HANDLE gInputWaitHandle = NULL;

/* PUBLIC *****************************************************************/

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

    ULONG CreateOptions = FILE_SYNCHRONOUS_IO_NONALERT;
    if (!(dwFlagsAndAttributes & FILE_FLAG_BACKUP_SEMANTICS))
    {
        CreateOptions |= FILE_NON_DIRECTORY_FILE;
    }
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

    return hFile;
}

BOOL
WINAPI
CreateDirectoryA(
    IN PSTR lpPathName,
    IN PSECURITY_ATTRIBUTES lpSecurityAttributes OPTIONAL
)
{
    ULONG ObjectAttributesFlags = OBJ_CASE_INSENSITIVE;
    PVOID SecurityDescriptor = NULL;

    if (!lpPathName || lpPathName[0] == '\0')
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (lpSecurityAttributes)
    {
        if (lpSecurityAttributes->nLength != sizeof(SECURITY_ATTRIBUTES))
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        if (lpSecurityAttributes->bInheritHandle)
        {
            ObjectAttributesFlags |= OBJ_INHERIT;
        }
        SecurityDescriptor = lpSecurityAttributes->lpSecurityDescriptor;
    }

    CHAR NormalizedPath[MAX_PATH];
    VEASTATUS Status = RtlNormalizePath(lpPathName, NormalizedPath);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    ANSI_STRING ObjectName;
    RtlInitAnsiString(&ObjectName, NormalizedPath);

    OBJECT_ATTRIBUTES ObjectAttributes;
    InitializeObjectAttributes(
        &ObjectAttributes,
        &ObjectName,
        ObjectAttributesFlags,
        NULL,
        SecurityDescriptor
    );

    HANDLE DirectoryHandle = INVALID_HANDLE_VALUE;
    OIP_INFORMATION IoStatus = { 0 };
    Status = VeaCreateFile(
        &DirectoryHandle,
        FILE_LIST_DIRECTORY | VEA_SYNCHRONIZE,
        &ObjectAttributes,
        &IoStatus,
        NULL,
        FILE_ATTRIBUTE_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        FILE_CREATE,
        FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT,
        NULL,
        0
    );

    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    VeaClose(DirectoryHandle);
    return TRUE;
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

    if (lpFileSizeHigh)
    {
        *lpFileSizeHigh = (ULONG)FileInfo.EndOfFile.HighPart;
    }

    return FileInfo.EndOfFile.LowPart;
}

DWORD
WINAPI
GetFileAttributesA(
    IN PSTR lpFileName
)
{
    HANDLE hFile;
    OIP_INFORMATION IoStatus = { 0 };
    FILE_BASIC_INFORMATION FileInfo = { 0 };
    VEASTATUS Status;

    hFile = CreateFileA(
        lpFileName,
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return INVALID_FILE_ATTRIBUTES;
    }

    Status = VeaQueryInformationFile(
        hFile,
        &IoStatus,
        &FileInfo,
        sizeof(FileInfo),
        FileBasicInformation
    );
    VeaClose(hFile);

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] GetFileAttributesA('%s') failed: Status=0x%08lX\n",
               lpFileName, Status);
        BaseSetLastVeaError(Status);
        return INVALID_FILE_ATTRIBUTES;
    }

    return FileInfo.FileAttributes;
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

    VeaClose(hObject);
    return TRUE;
    /* TODO: Nanti kalau VeaClose udah return VEASTATUS:
     * VEASTATUS Status = VeaClose(hObject);
     * return VEA_SUCCESS(Status);
     */
}

ULONG
WINAPI
SetFilePointer(
    IN     HANDLE hFile,
    IN     LONG   lDistanceToMove,
    IN OUT PLONG  lpDistanceToMoveHigh OPTIONAL,
    IN     ULONG  dwMoveMethod
)
{
    OIP_INFORMATION IoStatus = { 0 };
    FILE_POSITION_INFORMATION PosInfo = { 0 };
    LARGE_INTEGER Distance;
    LARGE_INTEGER NewPos;
    VEASTATUS Status;

    if (lpDistanceToMoveHigh != NULL)
    {
        Distance.LowPart  = (ULONG)lDistanceToMove;
        Distance.HighPart = *lpDistanceToMoveHigh;
    }
    else
    {
        Distance.QuadPart = (LONGLONG)lDistanceToMove;
    }

    switch (dwMoveMethod)
    {
        case FILE_BEGIN:
        {
            NewPos.QuadPart = Distance.QuadPart;
            break;
        }

        case FILE_CURRENT:
        {
            Status = VeaQueryInformationFile(
                hFile,
                &IoStatus,
                &PosInfo,
                sizeof(PosInfo),
                FilePositionInformation
            );
            if (!VEA_SUCCESS(Status))
            {
                DPRINT("[KERNELAPI/OBJ] SetFilePointer(hFile=%p): query pos failed: Status=0x%08lX\n",
                       hFile, Status);
                BaseSetLastVeaError(Status);
                return INVALID_SET_FILE_POINTER;
            }

            NewPos.QuadPart = PosInfo.CurrentByteOffset.QuadPart + Distance.QuadPart;
            break;
        }

        case FILE_END:
        {
            FILE_STANDARD_INFORMATION StdInfo = { 0 };

            Status = VeaQueryInformationFile(
                hFile,
                &IoStatus,
                &StdInfo,
                sizeof(StdInfo),
                FileStandardInformation
            );
            if (!VEA_SUCCESS(Status))
            {
                DPRINT("[KERNELAPI/OBJ] SetFilePointer(hFile=%p): query EOF failed: Status=0x%08lX\n",
                       hFile, Status);
                BaseSetLastVeaError(Status);
                return INVALID_SET_FILE_POINTER;
            }

            NewPos.QuadPart = StdInfo.EndOfFile.QuadPart + Distance.QuadPart;
            break;
        }

        default:
        {
            DPRINT("[KERNELAPI/OBJ] SetFilePointer: invalid dwMoveMethod=%lu\n", dwMoveMethod);
            BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
            return INVALID_SET_FILE_POINTER;
        }
    }

    if (NewPos.QuadPart < 0)
    {
        DPRINT("[KERNELAPI/OBJ] SetFilePointer(hFile=%p): negative target offset\n", hFile);
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return INVALID_SET_FILE_POINTER;
    }

    PosInfo.CurrentByteOffset = NewPos;

    Status = VeaSetInformationFile(
        hFile,
        &IoStatus,
        &PosInfo,
        sizeof(PosInfo),
        FilePositionInformation
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] SetFilePointer(hFile=%p) failed: Status=0x%08lX\n",
               hFile, Status);
        BaseSetLastVeaError(Status);
        return INVALID_SET_FILE_POINTER;
    }

    if (lpDistanceToMoveHigh != NULL)
    {
        *lpDistanceToMoveHigh = NewPos.HighPart;
    }

    /* Sesuai kontrak Win32: kalau LowPart kebetulan 0xFFFFFFFF tapi sukses, set LastError ke NO_ERROR */
    if (NewPos.LowPart == INVALID_SET_FILE_POINTER)
    {
        BaseSetLastVeaError(STATUS_SUCCESS);
    }

    return NewPos.LowPart;
}

static
VEASTATUS
BaseDeleteFilePath(
    IN PSTR Path
)
{
    ANSI_STRING ObjectName;
    OBJECT_ATTRIBUTES ObjectAttributes;

    RtlInitAnsiString(&ObjectName, Path);
    InitializeObjectAttributes(
        &ObjectAttributes,
        &ObjectName,
        OBJ_CASE_INSENSITIVE,
        NULL,
        NULL
    );

    return VeaDeleteFile(&ObjectAttributes);
}

BOOL
WINAPI
CopyFileA(
    IN PSTR lpExistingFileName,
    IN PSTR lpNewFileName,
    IN BOOL bFailIfExists
)
{
    return CopyFileExA(
        lpExistingFileName,
        lpNewFileName,
        NULL,
        NULL,
        NULL,
        bFailIfExists ? COPY_FILE_FAIL_IF_EXISTS : 0
    );
}

BOOL
WINAPI
CopyFileExA(
    IN PSTR lpExistingFileName,
    IN PSTR lpNewFileName,
    IN LPPROGRESS_ROUTINE lpProgressRoutine OPTIONAL,
    IN PVOID lpData OPTIONAL,
    IN BOOL *pbCancel OPTIONAL,
    IN DWORD dwCopyFlags
)
{
    enum
    {
        CopyBufferSize = 4096
    };

    PUCHAR Buffer = NULL;
    CHAR SourcePath[MAX_PATH];
    CHAR DestinationPath[MAX_PATH];
    ANSI_STRING SourceName;
    ANSI_STRING DestinationName;
    HANDLE SourceHandle = INVALID_HANDLE_VALUE;
    HANDLE DestinationHandle = INVALID_HANDLE_VALUE;
    OIP_INFORMATION IoStatus;
    FILE_STANDARD_INFORMATION FileInformation;
    LARGE_INTEGER FileSize;
    ULONGLONG BytesTransferred = 0;
    VEASTATUS Status;
    VEASTATUS FailureStatus = STATUS_SUCCESS;
    DWORD FailureError = ERROR_SUCCESS;
    BOOLEAN DeleteDestination = FALSE;
    BOOLEAN StopCopy = FALSE;

    if (!lpExistingFileName || !lpNewFileName ||
        lpExistingFileName[0] == '\0' || lpNewFileName[0] == '\0')
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if (dwCopyFlags & ~(COPY_FILE_FAIL_IF_EXISTS))
    {
        SetLastError(ERROR_NOT_SUPPORTED);
        return FALSE;
    }

    Status = RtlNormalizePath(lpExistingFileName, SourcePath);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    Status = RtlNormalizePath(lpNewFileName, DestinationPath);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    RtlInitAnsiString(&SourceName, SourcePath);
    RtlInitAnsiString(&DestinationName, DestinationPath);
    if (RtlEqualString(&SourceName, &DestinationName, TRUE))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Buffer = (PUCHAR)HeapAlloc(GetProcessHeap(), 0, CopyBufferSize);
    if (!Buffer)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }

    SourceHandle = CreateFileA(
        SourcePath,
        FILE_READ_DATA | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (SourceHandle == INVALID_HANDLE_VALUE)
    {
        FailureError = GetLastError();
        if (FailureError == ERROR_SUCCESS)
        {
            FailureError = ERROR_GEN_FAILURE;
        }
        goto Exit;
    }

    Status = VeaQueryInformationFile(
        SourceHandle,
        &IoStatus,
        &FileInformation,
        sizeof(FileInformation),
        FileStandardInformation
    );
    if (!VEA_SUCCESS(Status))
    {
        FailureStatus = Status;
        goto Exit;
    }
    if (FileInformation.Directory || FileInformation.EndOfFile.QuadPart < 0)
    {
        FailureStatus = STATUS_FILE_IS_A_DIRECTORY;
        goto Exit;
    }

    DestinationHandle = CreateFileA(
        DestinationPath,
        FILE_WRITE_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        (dwCopyFlags & COPY_FILE_FAIL_IF_EXISTS) ? CREATE_NEW : CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (DestinationHandle == INVALID_HANDLE_VALUE)
    {
        FailureError = GetLastError();
        if (FailureError == ERROR_SUCCESS)
        {
            FailureError = ERROR_GEN_FAILURE;
        }
        if ((dwCopyFlags & COPY_FILE_FAIL_IF_EXISTS) &&
            FailureError == ERROR_ALREADY_EXISTS)
        {
            FailureError = ERROR_FILE_EXISTS;
        }
        goto Exit;
    }
    DeleteDestination = TRUE;
    FileSize = FileInformation.EndOfFile;

    if (pbCancel && *pbCancel)
    {
        FailureError = ERROR_OPERATION_ABORTED;
        goto Exit;
    }

    if (lpProgressRoutine)
    {
        LARGE_INTEGER Zero = { 0 };
        DWORD Progress = lpProgressRoutine(
            FileSize,
            Zero,
            FileSize,
            Zero,
            1,
            CALLBACK_STREAM_SWITCH,
            SourceHandle,
            DestinationHandle,
            lpData
        );

        if (Progress == PROGRESS_CANCEL || (pbCancel && *pbCancel))
        {
            FailureError = ERROR_OPERATION_ABORTED;
            goto Exit;
        }
        if (Progress == PROGRESS_STOP)
        {
            StopCopy = TRUE;
        }
        else if (Progress == PROGRESS_QUIET)
        {
            lpProgressRoutine = NULL;
        }
        else if (Progress != PROGRESS_CONTINUE)
        {
            FailureError = ERROR_INVALID_PARAMETER;
            goto Exit;
        }
    }

    while (!StopCopy && BytesTransferred < (ULONGLONG)FileSize.QuadPart)
    {
        ULONGLONG Remaining = (ULONGLONG)FileSize.QuadPart - BytesTransferred;
        ULONG BytesToRead = Remaining < CopyBufferSize
                                ? (ULONG)Remaining
                                : CopyBufferSize;
        LARGE_INTEGER ByteOffset;
        ULONG BytesRead;
        ULONG BytesWritten = 0;

        if (pbCancel && *pbCancel)
        {
            FailureError = ERROR_OPERATION_ABORTED;
            goto Exit;
        }

        ByteOffset.QuadPart = BytesTransferred;
        Status = VeaReadFile(
            SourceHandle,
            NULL,
            NULL,
            NULL,
            &IoStatus,
            Buffer,
            BytesToRead,
            &ByteOffset,
            NULL
        );
        if (!VEA_SUCCESS(Status))
        {
            FailureStatus = Status;
            goto Exit;
        }

        if (IoStatus.Information == 0 || IoStatus.Information > BytesToRead)
        {
            FailureStatus = STATUS_UNSUCCESSFUL;
            goto Exit;
        }
        BytesRead = (ULONG)IoStatus.Information;

        while (BytesWritten < BytesRead)
        {
            ULONG RemainingToWrite = BytesRead - BytesWritten;
            ByteOffset.QuadPart = BytesTransferred + BytesWritten;
            Status = VeaWriteFile(
                DestinationHandle,
                NULL,
                NULL,
                NULL,
                &IoStatus,
                Buffer + BytesWritten,
                RemainingToWrite,
                &ByteOffset,
                NULL
            );
            if (!VEA_SUCCESS(Status))
            {
                FailureStatus = Status;
                goto Exit;
            }
            if (IoStatus.Information == 0 ||
                IoStatus.Information > RemainingToWrite)
            {
                FailureStatus = STATUS_UNSUCCESSFUL;
                goto Exit;
            }

            BytesWritten += (ULONG)IoStatus.Information;
        }

        BytesTransferred += BytesRead;
        if (lpProgressRoutine)
        {
            LARGE_INTEGER ProgressBytes;
            ProgressBytes.QuadPart = (LONGLONG)BytesTransferred;
            DWORD Progress = lpProgressRoutine(
                FileSize,
                ProgressBytes,
                FileSize,
                ProgressBytes,
                0,
                CALLBACK_CHUNK_FINISHED,
                SourceHandle,
                DestinationHandle,
                lpData
            );

            if (Progress == PROGRESS_CANCEL || (pbCancel && *pbCancel))
            {
                FailureError = ERROR_OPERATION_ABORTED;
                goto Exit;
            }
            if (Progress == PROGRESS_STOP)
            {
                StopCopy = TRUE;
                break;
            }
            if (Progress == PROGRESS_QUIET)
            {
                lpProgressRoutine = NULL;
            }
            else if (Progress != PROGRESS_CONTINUE)
            {
                FailureError = ERROR_INVALID_PARAMETER;
                goto Exit;
            }
        }
    }

    if (!StopCopy && FileSize.QuadPart == 0 && lpProgressRoutine)
    {
        LARGE_INTEGER Zero = { 0 };
        DWORD Progress = lpProgressRoutine(
            FileSize,
            Zero,
            FileSize,
            Zero,
            0,
            CALLBACK_CHUNK_FINISHED,
            SourceHandle,
            DestinationHandle,
            lpData
        );

        if (Progress == PROGRESS_CANCEL || (pbCancel && *pbCancel))
        {
            FailureError = ERROR_OPERATION_ABORTED;
            goto Exit;
        }
        if (Progress != PROGRESS_CONTINUE &&
            Progress != PROGRESS_STOP &&
            Progress != PROGRESS_QUIET)
        {
            FailureError = ERROR_INVALID_PARAMETER;
            goto Exit;
        }
        StopCopy = (Progress == PROGRESS_STOP);
    }

    if (pbCancel && *pbCancel)
    {
        FailureError = ERROR_OPERATION_ABORTED;
        goto Exit;
    }

    DeleteDestination = FALSE;

Exit:
    if (SourceHandle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(SourceHandle);
    }
    if (DestinationHandle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(DestinationHandle);
    }
    if (Buffer)
    {
        HeapFree(GetProcessHeap(), 0, Buffer);
    }
    if (FailureStatus != STATUS_SUCCESS || FailureError != ERROR_SUCCESS)
    {
        if (DeleteDestination)
        {
            BaseDeleteFilePath(DestinationPath);
        }
        if (FailureError != ERROR_SUCCESS)
        {
            SetLastError(FailureError);
        }
        else
        {
            BaseSetLastVeaError(FailureStatus);
        }
        return FALSE;
    }

    return TRUE;
}

BOOL
WINAPI
WriteFile(
    IN  HANDLE       hFile,
    IN  CONST VOID  *lpBuffer,
    IN  ULONG        nNumberOfBytesToWrite,
    OUT PULONG       lpNumberOfBytesWritten OPTIONAL,
    IN  LPOVERLAPPED lpOverlapped OPTIONAL
)
{
    UNREFERENCED_PARAMETER(lpOverlapped);

    if (lpNumberOfBytesWritten)
    {
        *lpNumberOfBytesWritten = 0;
    }

    OIP_INFORMATION IoStatus = { 0 };

    VEASTATUS Status = VeaWriteFile(
        hFile,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        (PVOID)lpBuffer,
        nNumberOfBytesToWrite,
        NULL,
        NULL
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/OBJ] WriteFile(hFile=%p, len=%lu) failed: Status=0x%08lX\n",
               hFile, nNumberOfBytesToWrite, Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    if (lpNumberOfBytesWritten)
    {
        *lpNumberOfBytesWritten = (ULONG)IoStatus.Information;
    }

    return TRUE;
}

//
// For Console
//

static VOID
BasepEnsureConsoleLock(VOID)
{
    if (!gConsoleLockInitialized)
    {
        RtlInitializeCriticalSection(&gConsoleLock);
        gConsoleLockInitialized = TRUE;
    }
}

static VOID
BasepSetUpConsoleInfo(
    OUT PSTR                TitleOut,
    IN  ULONG               TitleMax,
    OUT PCONSOLE_START_INFO ConsoleStartInfo
)
{
    PPEB Peb = NtCurrentPeb();
    PRTL_USER_PROCESS_PARAMETERS Params = NULL;

    RtlZeroMemory(ConsoleStartInfo, sizeof(CONSOLE_START_INFO));

    if (Peb && Peb->ProcessParameters)
    {
        Params = RtlNormalizeProcessParams(Peb->ProcessParameters);
    }

    if (Params && Params->WindowTitle.Buffer && Params->WindowTitle.Length > 0)
    {
        ULONG CopyLen = Params->WindowTitle.Length;
        if (CopyLen >= TitleMax) CopyLen = TitleMax - 1;
        RtlCopyMemory(TitleOut, Params->WindowTitle.Buffer, CopyLen);
        TitleOut[CopyLen] = '\0';
    }
    else
    {
        RtlCopyRawStringN(TitleOut, "VeaOS Command Prompt", TitleMax - 1);
    }

    if (Params)
    {
        ConsoleStartInfo->dwStartupFlags = Params->WindowFlags;
        if (Params->WindowFlags & STARTF_USEFILLATTRIBUTE)
        {
            ConsoleStartInfo->wFillAttribute = (WORD)Params->FillAttribute;
        }
        if (Params->WindowFlags & STARTF_USESHOWWINDOW)
        {
            ConsoleStartInfo->wShowWindow = (WORD)Params->ShowWindowFlags;
        }
        if (Params->WindowFlags & STARTF_USECOUNTCHARS)
        {
            ConsoleStartInfo->dwScreenBufferSize.X = (SHORT)Params->CountCharsX;
            ConsoleStartInfo->dwScreenBufferSize.Y = (SHORT)Params->CountCharsY;
        }
        if (Params->WindowFlags & STARTF_USESIZE)
        {
            ConsoleStartInfo->dwWindowSize.X = (SHORT)Params->CountX;
            ConsoleStartInfo->dwWindowSize.Y = (SHORT)Params->CountY;
        }
        if (Params->WindowFlags & STARTF_USEPOSITION)
        {
            ConsoleStartInfo->dwWindowOrigin.X = (SHORT)Params->StartingX;
            ConsoleStartInfo->dwWindowOrigin.Y = (SHORT)Params->StartingY;
        }
    }
}

static VOID
BasepSetUpAppName(
    OUT PSTR  CurDirOut,
    IN  ULONG CurDirMax,
    OUT PSTR  AppNameOut,
    IN  ULONG AppNameMax
)
{
    PPEB Peb = NtCurrentPeb();
    PRTL_USER_PROCESS_PARAMETERS Params = NULL;

    CurDirOut[0]  = '\0';
    AppNameOut[0] = '\0';

    if (Peb && Peb->ProcessParameters)
    {
        Params = RtlNormalizeProcessParams(Peb->ProcessParameters);
    }

    if (Params && Params->CurrentDirectory.DosPath.Buffer && Params->CurrentDirectory.DosPath.Length > 0)
    {
        ULONG Len = Params->CurrentDirectory.DosPath.Length;
        if (Len >= CurDirMax) Len = CurDirMax - 1;
        RtlCopyMemory(CurDirOut, Params->CurrentDirectory.DosPath.Buffer, Len);
        CurDirOut[Len] = '\0';
    }

    if (Params && Params->ImagePathName.Buffer && Params->ImagePathName.Length > 0)
    {
        ULONG Len = Params->ImagePathName.Length;
        if (Len >= AppNameMax) Len = AppNameMax - 1;
        RtlCopyMemory(AppNameOut, Params->ImagePathName.Buffer, Len);
        AppNameOut[Len] = '\0';
    }
}

static VOID
BasepSetUpHandles(
    IN PCONSOLE_START_INFO ConsoleStartInfo
)
{
    PPEB Peb = NtCurrentPeb();
    if (!Peb || !Peb->ProcessParameters)
    {
        return;
    }

    PRTL_USER_PROCESS_PARAMETERS Params = RtlNormalizeProcessParams(Peb->ProcessParameters);

    Params->ConsoleHandle = ConsoleStartInfo->ConsoleHandle;

    if (!(Params->WindowFlags & STARTF_USESTDHANDLES))
    {
        Params->StandardInput  = ConsoleStartInfo->InputHandle;
        Params->StandardOutput = ConsoleStartInfo->OutputHandle;
        Params->StandardError  = ConsoleStartInfo->ErrorHandle;
    }
}

static BOOL
BasepIntAllocConsole(
    IN     PCSTR               Title,
    IN     PCSTR               CurDir,
    IN     PCSTR               AppName,
    IN     PVOID               CtrlRoutine,
    IN     PVOID               PropRoutine,
    IN OUT PCONSOLE_START_INFO ConsoleStartInfo
)
{
    CSR_KPC_MESSAGE ApiMessage;
    PWINSRV_ALLOC_CONSOLE_MSG AllocReq = (PWINSRV_ALLOC_CONSOLE_MSG)ApiMessage.Data;

    RtlZeroMemory(&ApiMessage, sizeof(ApiMessage));
    RtlCopyMemory(&AllocReq->ConsoleStartInfo, ConsoleStartInfo, sizeof(CONSOLE_START_INFO));
    AllocReq->CtrlRoutine = CtrlRoutine;
    AllocReq->PropRoutine = PropRoutine;

    RtlCopyRawStringN(AllocReq->ConsoleTitle, Title,   sizeof(AllocReq->ConsoleTitle) - 1);
    RtlCopyRawStringN(AllocReq->CurDir,       CurDir,  sizeof(AllocReq->CurDir) - 1);
    RtlCopyRawStringN(AllocReq->AppName,      AppName, sizeof(AllocReq->AppName) - 1);

    VEASTATUS Status = CsrClientCallServer(
        &ApiMessage.Header,
        CSR_MAKE_API_NUMBER(CSR_SERVER_WIN, 0), /* WinSrvAllocConsole */
        sizeof(WINSRV_ALLOC_CONSOLE_MSG)
    );

    if (!VEA_SUCCESS(Status))
    {
        SetLastError(RtlVeaStatusToUserError(Status));
        return FALSE;
    }

    /* Jika WinSrv mengisi InitEvents (event sinkronisasi GUI thread siap), tunggu di sini */
    if (AllocReq->ConsoleStartInfo.InitEvents[INIT_SUCCESS] != NULL &&
        AllocReq->ConsoleStartInfo.InitEvents[INIT_FAILURE] != NULL)
    {
        Status = VzWaitForMultipleObjects(
            MAX_INIT_EVENTS,
            AllocReq->ConsoleStartInfo.InitEvents,
            WaitAny,
            FALSE,
            NULL
        );

        VzClose(AllocReq->ConsoleStartInfo.InitEvents[INIT_SUCCESS]);
        VzClose(AllocReq->ConsoleStartInfo.InitEvents[INIT_FAILURE]);

        if (Status != STATUS_WAIT_0) /* Bukan INIT_SUCCESS */
        {
            PPEB Peb = NtCurrentPeb();
            if (Peb && Peb->ProcessParameters)
            {
                RtlNormalizeProcessParams(Peb->ProcessParameters)->ConsoleHandle = NULL;
            }
            return FALSE;
        }
    }

    RtlCopyMemory(ConsoleStartInfo, &AllocReq->ConsoleStartInfo, sizeof(CONSOLE_START_INFO));
    return TRUE;
}

//
// Console Object
//

BOOL
WINAPI
AllocConsole(VOID)
{
    BOOL Success = FALSE;
    CONSOLE_START_INFO ConsoleStartInfo;
    CHAR ConsoleTitle[96];
    CHAR CurDir[96];
    CHAR AppName[64];

    BasepEnsureConsoleLock();
    RtlEnterCriticalSection(&gConsoleLock);

    PPEB Peb = NtCurrentPeb();
    if (Peb && Peb->ProcessParameters)
    {
        PRTL_USER_PROCESS_PARAMETERS Params = RtlNormalizeProcessParams(Peb->ProcessParameters);
        if (Params->ConsoleHandle != NULL)
        {
            SetLastError(ERROR_ACCESS_DENIED);
            goto Quit;
        }
    }

    BasepSetUpConsoleInfo(ConsoleTitle, sizeof(ConsoleTitle), &ConsoleStartInfo);
    BasepSetUpAppName(CurDir, sizeof(CurDir), AppName, sizeof(AppName));

    Success = BasepIntAllocConsole(
        ConsoleTitle,
        CurDir,
        AppName,
        NULL, /* Nanti bisa diisi BasepConsoleControlDispatcher */
        NULL,
        &ConsoleStartInfo
    );

    if (Success)
    {
        BasepSetUpHandles(&ConsoleStartInfo);
        gInputWaitHandle = ConsoleStartInfo.InputWaitHandle;
    }

Quit:
    RtlLeaveCriticalSection(&gConsoleLock);
    return Success;
}

BOOL
WINAPI
WriteConsoleA(
    IN  HANDLE  hConsoleOutput,
    IN  PVOID   lpBuffer,
    IN  DWORD   nNumberOfCharsToWrite,
    OUT PDWORD  lpNumberOfCharsWritten,
    IN  PVOID   lpReserved
)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (!IsConsoleHandle(hConsoleOutput))
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }

    HANDLE hConsole = NULL;
    PPEB Peb = NtCurrentPeb();
    if (Peb && Peb->ProcessParameters)
    {
        hConsole = RtlNormalizeProcessParams(Peb->ProcessParameters)->ConsoleHandle;
    }

    PCSTR Src = (PCSTR)lpBuffer;
    DWORD TotalWritten = 0;

    while (TotalWritten < nNumberOfCharsToWrite)
    {
        CSR_KPC_MESSAGE Msg;
        RtlZeroMemory(&Msg, sizeof(Msg));

        PWINSRV_WRITE_CONSOLE_MSG Req = (PWINSRV_WRITE_CONSOLE_MSG)Msg.Data;
        ULONG Chunk = nNumberOfCharsToWrite - TotalWritten;
        if (Chunk > WINSRV_MAX_IO_CHARS) Chunk = WINSRV_MAX_IO_CHARS;

        Req->ConsoleHandle = hConsole;
        Req->OutputHandle  = hConsoleOutput;
        Req->Length        = Chunk;
        RtlCopyMemory(Req->Buffer, Src + TotalWritten, Chunk);

        VEASTATUS Status = CsrClientCallServer(
            &Msg.Header,
            CSR_MAKE_API_NUMBER(CSR_SERVER_WIN, 1), /* WinSrvWriteConsole */
            sizeof(WINSRV_WRITE_CONSOLE_MSG)
        );
        if (!VEA_SUCCESS(Status))
        {
            SetLastError(RtlVeaStatusToUserError(Status));
            break;
        }
        TotalWritten += Chunk;
    }

    if (lpNumberOfCharsWritten) *lpNumberOfCharsWritten = TotalWritten;
    return (TotalWritten == nNumberOfCharsToWrite);
}

BOOL
WINAPI
ReadConsoleA(
    IN  HANDLE hConsoleInput,
    OUT PVOID  lpBuffer,
    IN  DWORD  nNumberOfCharsToRead,
    OUT PDWORD lpNumberOfCharsRead,
    IN  PVOID  pInputControl
)
{
    UNREFERENCED_PARAMETER(pInputControl);

    if (!IsConsoleHandle(hConsoleInput))
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }

    HANDLE hConsole = NULL;
    PPEB Peb = NtCurrentPeb();
    if (Peb && Peb->ProcessParameters)
    {
        hConsole = RtlNormalizeProcessParams(Peb->ProcessParameters)->ConsoleHandle;
    }

    for (;;)
    {
        CSR_KPC_MESSAGE Msg;
        RtlZeroMemory(&Msg, sizeof(Msg));

        PWINSRV_READ_CONSOLE_MSG Req = (PWINSRV_READ_CONSOLE_MSG)Msg.Data;
        Req->ConsoleHandle = hConsole;
        Req->InputHandle   = hConsoleInput;
        Req->MaxLength     = (nNumberOfCharsToRead > WINSRV_MAX_IO_CHARS)
                             ? WINSRV_MAX_IO_CHARS : nNumberOfCharsToRead;

        VEASTATUS Status = CsrClientCallServer(
            &Msg.Header,
            CSR_MAKE_API_NUMBER(CSR_SERVER_WIN, 2), /* WinSrvReadConsole */
            sizeof(WINSRV_READ_CONSOLE_MSG)
        );

        if (Status == STATUS_PENDING)
        {
            Sleep(15);
            continue;
        }

        if (!VEA_SUCCESS(Status))
        {
            SetLastError(RtlVeaStatusToUserError(Status));
            return FALSE;
        }

        RtlCopyMemory(lpBuffer, Req->Buffer, Req->BytesRead);
        if (lpNumberOfCharsRead) *lpNumberOfCharsRead = Req->BytesRead;
        return TRUE;
    }
}

HANDLE
WINAPI
GetStdHandle(DWORD nStdHandle)
{
    PRTL_USER_PROCESS_PARAMETERS Ppb = NtCurrentPeb()->ProcessParameters;
    HANDLE Handle = INVALID_HANDLE_VALUE;

    switch (nStdHandle)
    {
        case STD_INPUT_HANDLE:
            Handle = Ppb->StandardInput;
            break;

        case STD_OUTPUT_HANDLE:
            Handle = Ppb->StandardOutput;
            break;

        case STD_ERROR_HANDLE:
            Handle = Ppb->StandardError;
            break;
    }

    if (Handle == INVALID_HANDLE_VALUE) SetLastError(ERROR_INVALID_HANDLE);

    return Handle;
}

/* EOF */