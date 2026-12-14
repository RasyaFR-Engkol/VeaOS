/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : findfile.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Find File Internal Engine
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <kernelapi.h>
#include <kernelapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 10-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file findfile.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static VOID
BasepPopulateFindDataA(
    IN  PFILE_BOTH_DIR_INFORMATION pDirInfo,
    OUT PWIN32_FIND_DATAA          lpFindFileData
)
{
    RtlZeroMemory(lpFindFileData, sizeof(WIN32_FIND_DATAA));

    lpFindFileData->dwFileAttributes = pDirInfo->FileAttributes;

    lpFindFileData->ftCreationTime.dwLowDateTime   = pDirInfo->CreationTime.LowPart;
    lpFindFileData->ftCreationTime.dwHighDateTime  = (ULONG)pDirInfo->CreationTime.HighPart;
    lpFindFileData->ftLastAccessTime.dwLowDateTime = pDirInfo->LastAccessTime.LowPart;
    lpFindFileData->ftLastAccessTime.dwHighDateTime= (ULONG)pDirInfo->LastAccessTime.HighPart;
    lpFindFileData->ftLastWriteTime.dwLowDateTime  = pDirInfo->LastWriteTime.LowPart;
    lpFindFileData->ftLastWriteTime.dwHighDateTime = (ULONG)pDirInfo->LastWriteTime.HighPart;

    lpFindFileData->nFileSizeLow  = pDirInfo->EndOfFile.LowPart;
    lpFindFileData->nFileSizeHigh = (ULONG)pDirInfo->EndOfFile.HighPart;

    /* VeaOS ANSI-only: FileNameLength dalam byte */
    ULONG NameLen = pDirInfo->FileNameLength;
    if (NameLen >= MAX_PATH)
    {
        NameLen = MAX_PATH - 1;
    }
    RtlCopyMemory(lpFindFileData->cFileName, pDirInfo->FileName, NameLen);
    lpFindFileData->cFileName[NameLen] = '\0';

    ULONG ShortLen = pDirInfo->ShortNameLength;
    if (ShortLen >= sizeof(lpFindFileData->cAlternateFileName))
    {
        ShortLen = sizeof(lpFindFileData->cAlternateFileName) - 1;
    }
    if (ShortLen > 0)
    {
        RtlCopyMemory(lpFindFileData->cAlternateFileName, pDirInfo->ShortName, ShortLen);
        lpFindFileData->cAlternateFileName[ShortLen] = '\0';
    }
}

static BOOL
BasepSplitDirAndPatternA(
    IN  PCSTR lpFullPath,
    OUT PCHAR pDirOut,
    OUT PCHAR pPatternOut
)
{
    SIZE_T Len = 0;
    LONG   LastSlash = -1;

    while (lpFullPath[Len] != '\0')
    {
        if (lpFullPath[Len] == '/')
        {
            LastSlash = (LONG)Len;
        }
        Len++;
    }

    if (LastSlash < 0 || LastSlash + 1 >= (LONG)Len)
    {
        return FALSE;
    }

    /* Salin bagian direktori termasuk '/' di akhir (misal "D1P1:/VeaOS/") */
    SIZE_T DirLen = (SIZE_T)(LastSlash + 1);
    if (DirLen >= MAX_PATH)
    {
        return FALSE;
    }
    RtlCopyMemory(pDirOut, lpFullPath, DirLen);
    pDirOut[DirLen] = '\0';

    /* Salin bagian pattern (misal "*.vs" atau "*") */
    SIZE_T PatLen = Len - DirLen;
    if (PatLen == 0 || PatLen >= MAX_PATH)
    {
        return FALSE;
    }
    RtlCopyMemory(pPatternOut, lpFullPath + DirLen, PatLen);
    pPatternOut[PatLen] = '\0';

    return TRUE;
}

/* PUBLIC *****************************************************************/

HANDLE
WINAPI
FindFirstFileA(
    IN  PCSTR             lpFileName,
    OUT PWIN32_FIND_DATAA lpFindFileData
)
{
    if (!lpFileName || lpFileName[0] == '\0' || !lpFindFileData)
    {
        BaseSetLastVeaError(STATUS_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }

    CHAR NormalizedPath[MAX_PATH];
    VEASTATUS Status = RtlNormalizePath((PSTR)lpFileName, NormalizedPath);
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/FIND] FindFirstFileA: RtlNormalizePath('%s') failed: 0x%08lX\n",
               lpFileName, Status);
        BaseSetLastVeaError(Status);
        return INVALID_HANDLE_VALUE;
    }

    CHAR DirPath[MAX_PATH];
    CHAR Pattern[MAX_PATH];
    if (!BasepSplitDirAndPatternA(NormalizedPath, DirPath, Pattern))
    {
        DPRINT("[KERNELAPI/FIND] FindFirstFileA: invalid path/pattern '%s'\n", NormalizedPath);
        BaseSetLastVeaError(STATUS_OBJECT_NAME_INVALID);
        return INVALID_HANDLE_VALUE;
    }

    ANSI_STRING DirObjName;
    RtlInitAnsiString(&DirObjName, DirPath);

    OBJECT_ATTRIBUTES ObjAttr;
    InitializeObjectAttributes(
        &ObjAttr,
        &DirObjName,
        OBJ_CASE_INSENSITIVE,
        NULL,
        NULL
    );

    HANDLE hDir = INVALID_HANDLE_VALUE;
    OIP_INFORMATION IoStatus = { 0 };

    Status = VeaCreateFile(
        &hDir,
        FILE_LIST_DIRECTORY | VEA_SYNCHRONIZE,
        &ObjAttr,
        &IoStatus,
        NULL,
        0,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        FILE_OPEN,
        FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT,
        NULL,
        0
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/FIND] FindFirstFileA: open dir '%s' failed: 0x%08lX\n",
               DirPath, Status);
        BaseSetLastVeaError(Status);
        return INVALID_HANDLE_VALUE;
    }

    PBASEP_FIND_FILE_HANDLE pFind = (PBASEP_FIND_FILE_HANDLE)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(BASEP_FIND_FILE_HANDLE)
    );

    if (!pFind)
    {
        VeaClose(hDir);
        BaseSetLastVeaError(STATUS_NO_MEMORY);
        return INVALID_HANDLE_VALUE;
    }

    pFind->DirHandle   = hDir;
    pFind->HasMoreData = TRUE;

    SIZE_T PatLen = 0;
    while (Pattern[PatLen] != '\0' && PatLen < MAX_PATH - 1)
    {
        pFind->PatternBuf[PatLen] = Pattern[PatLen];
        PatLen++;
    }
    pFind->PatternBuf[PatLen] = '\0';
    RtlInitAnsiString(&pFind->Pattern, pFind->PatternBuf);

    /* Query batch pertama dengan RestartScan = TRUE */
    Status = VeaQueryDirectoryFile(
        pFind->DirHandle,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        pFind->Buffer,
        FIND_BUFFER_SIZE,
        FileBothDirectoryInformation,
        FALSE,              /* ReturnSingleEntry = FALSE (batch banyak entri sekaligus) */
        &pFind->Pattern,
        TRUE                /* RestartScan = TRUE */
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[KERNELAPI/FIND] FindFirstFileA: VeaQueryDirectoryFile failed: 0x%08lX\n", Status);
        VeaClose(pFind->DirHandle);
        RtlFreeHeap(RtlGetProcessHeap(), 0, pFind);
        BaseSetLastVeaError(Status);
        return INVALID_HANDLE_VALUE;
    }

    pFind->BufferLength = (ULONG)IoStatus.Information;
    pFind->BufferOffset = 0;

    PFILE_BOTH_DIR_INFORMATION pEntry = (PFILE_BOTH_DIR_INFORMATION)pFind->Buffer;
    BasepPopulateFindDataA(pEntry, lpFindFileData);

    if (pEntry->NextEntryOffset != 0)
    {
        pFind->BufferOffset += pEntry->NextEntryOffset;
    }
    else
    {
        /* Buffer batch pertama sudah habis, FindNextFileA berikutnya akan query ulang */
        pFind->BufferOffset = pFind->BufferLength;
    }

    return (HANDLE)pFind;
}

BOOL
WINAPI
FindNextFileA(
    IN  HANDLE            hFindFile,
    OUT PWIN32_FIND_DATAA lpFindFileData
)
{
    if (hFindFile == NULL || hFindFile == INVALID_HANDLE_VALUE || !lpFindFileData)
    {
        BaseSetLastVeaError(STATUS_INVALID_HANDLE);
        return FALSE;
    }

    PBASEP_FIND_FILE_HANDLE pFind = (PBASEP_FIND_FILE_HANDLE)hFindFile;

    /* Jika buffer batch saat ini sudah habis, tarik batch berikutnya dari kernel */
    if (pFind->BufferOffset >= pFind->BufferLength)
    {
        if (!pFind->HasMoreData)
        {
            BaseSetLastVeaError(STATUS_NO_MORE_FILES);
            return FALSE;
        }

        OIP_INFORMATION IoStatus = { 0 };
        VEASTATUS Status = VeaQueryDirectoryFile(
            pFind->DirHandle,
            NULL,
            NULL,
            NULL,
            &IoStatus,
            pFind->Buffer,
            FIND_BUFFER_SIZE,
            FileBothDirectoryInformation,
            FALSE,
            &pFind->Pattern,
            FALSE           /* RestartScan = FALSE (lanjut dari posisi terakhir) */
        );

        if (!VEA_SUCCESS(Status))
        {
            pFind->HasMoreData = FALSE;
            BaseSetLastVeaError(Status);
            return FALSE;
        }

        pFind->BufferLength = (ULONG)IoStatus.Information;
        pFind->BufferOffset = 0;

        if (pFind->BufferLength == 0)
        {
            pFind->HasMoreData = FALSE;
            BaseSetLastVeaError(STATUS_NO_MORE_FILES);
            return FALSE;
        }
    }

    PFILE_BOTH_DIR_INFORMATION pEntry =
        (PFILE_BOTH_DIR_INFORMATION)(pFind->Buffer + pFind->BufferOffset);

    BasepPopulateFindDataA(pEntry, lpFindFileData);

    if (pEntry->NextEntryOffset != 0)
    {
        pFind->BufferOffset += pEntry->NextEntryOffset;
    }
    else
    {
        pFind->BufferOffset = pFind->BufferLength;
    }

    return TRUE;
}

BOOL
WINAPI
FindClose(
    IN OUT HANDLE hFindFile
)
{
    if (hFindFile == NULL || hFindFile == INVALID_HANDLE_VALUE)
    {
        BaseSetLastVeaError(STATUS_INVALID_HANDLE);
        return FALSE;
    }

    PBASEP_FIND_FILE_HANDLE pFind = (PBASEP_FIND_FILE_HANDLE)hFindFile;

    if (pFind->DirHandle != NULL && pFind->DirHandle != INVALID_HANDLE_VALUE)
    {
        VeaClose(pFind->DirHandle);
    }

    RtlFreeHeap(RtlGetProcessHeap(), 0, pFind);
    return TRUE;
}

/* EOF */