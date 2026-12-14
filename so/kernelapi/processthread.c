/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : processthread.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Process Thread for Kernelapi
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include <kernelapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file processthread.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
VOID
UserpInitJobObjectAttributes(
    OUT POBJECT_ATTRIBUTES ObjectAttributes,
    IN LPSECURITY_ATTRIBUTES lpJobAttributes OPTIONAL,
    IN PANSI_STRING ObjectName OPTIONAL
)
{
    ULONG Attributes = 0;
    PVOID SecurityDescriptor = NULL;

    if (lpJobAttributes)
    {
        if (lpJobAttributes->bInheritHandle)
        {
            Attributes |= OBJ_INHERIT;
        }
        SecurityDescriptor = lpJobAttributes->lpSecurityDescriptor;
    }

    if (ObjectName)
    {
        Attributes |= OBJ_OPENIF;
    }

    InitializeObjectAttributes(
        ObjectAttributes,
        ObjectName,
        Attributes,
        NULL,
        SecurityDescriptor
    );
}

static
BOOLEAN
BaseFileExists(
    IN PCHAR NormalizedPath
)
{
    ANSI_STRING PathStr;
    OBJECT_ATTRIBUTES ObjAttr;
    OIP_INFORMATION IoStatus;
    HANDLE hFile = NULL;
    VEASTATUS Status;

    RtlInitAnsiString(&PathStr, NormalizedPath);
    InitializeObjectAttributes(&ObjAttr, &PathStr, OBJ_CASE_INSENSITIVE, NULL, NULL);

    Status = VzOpenFile(
        &hFile,
        FILE_READ_ATTRIBUTES | VEA_SYNCHRONIZE,
        &ObjAttr,
        &IoStatus,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        FILE_NON_DIRECTORY_FILE
    );

    if (VEA_SUCCESS(Status))
    {
        VzClose(hFile);
        return TRUE;
    }

    return FALSE;
}

static
BOOLEAN
BaseTryResolveInDir(
    IN PCHAR DirPath,
    IN PCHAR FileName,
    OUT PCHAR OutNormalizedPath
)
{
    CHAR Candidate[MAX_PATH];
    ULONG Pos = 0;
    BOOLEAN HasExt = FALSE;

    if (!DirPath || !DirPath[0] || !FileName || !FileName[0])
        return FALSE;

    /* Gabung DirPath + '/' + FileName */
    while (DirPath[Pos] && Pos < MAX_PATH - 2)
    {
        Candidate[Pos] = DirPath[Pos];
        Pos++;
    }
    if (Pos > 0 && Candidate[Pos - 1] != '/' && Candidate[Pos - 1] != '\\')
    {
        Candidate[Pos++] = '/';
    }

    ULONG NameStart = Pos;
    for (ULONG i = 0; FileName[i] && Pos < MAX_PATH - 1; i++)
    {
        if (FileName[i] == '.') HasExt = TRUE;
        Candidate[Pos++] = FileName[i];
    }
    Candidate[Pos] = '\0';

    /* 1. Cek nama apa adanya (misal "explorer.exe" atau "explorer.elf") */
    if (VEA_SUCCESS(RtlNormalizePath(Candidate, OutNormalizedPath)) &&
        BaseFileExists(OutNormalizedPath))
    {
        return TRUE;
    }

    /* 2. Kalau belum punya ekstensi, coba .elf lalu .exe */
    if (!HasExt && Pos + 4 < MAX_PATH)
    {
        RtlCopyMemory(&Candidate[Pos], ".elf", 5);
        if (VEA_SUCCESS(RtlNormalizePath(Candidate, OutNormalizedPath)) &&
            BaseFileExists(OutNormalizedPath))
        {
            return TRUE;
        }

        RtlCopyMemory(&Candidate[Pos], ".exe", 5);
        if (VEA_SUCCESS(RtlNormalizePath(Candidate, OutNormalizedPath)) &&
            BaseFileExists(OutNormalizedPath))
        {
            return TRUE;
        }
    }

    UNREFERENCED_PARAMETER(NameStart);
    return FALSE;
}

static
PCHAR
BaseGetEnvValue(
    IN PCHAR EnvBlock,
    IN PCHAR VarName
)
{
    PCHAR Cursor = EnvBlock;
    ULONG NameLen = 0;

    if (!EnvBlock || !VarName) return NULL;
    while (VarName[NameLen]) NameLen++;

    while (*Cursor != '\0')
    {
        ULONG EntryLen = 0;
        while (Cursor[EntryLen] != '\0') EntryLen++;

        if (EntryLen > NameLen && Cursor[NameLen] == '=')
        {
            BOOLEAN Match = TRUE;
            for (ULONG i = 0; i < NameLen; i++)
            {
                CHAR c1 = Cursor[i];
                CHAR c2 = VarName[i];
                if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
                if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
                if (c1 != c2) { Match = FALSE; break; }
            }
            if (Match) return Cursor + NameLen + 1;
        }
        Cursor += (EntryLen + 1);
    }

    return NULL;
}

static
BOOLEAN
BaseSearchExecutablePath(
    IN PCHAR RawCommandLine,
    IN PCHAR CurDirOverride OPTIONAL,
    IN PCHAR EnvBlock OPTIONAL,
    OUT PCHAR OutNormalizedPath
)
{
    CHAR FirstToken[MAX_PATH];
    PCHAR Src = RawCommandLine;
    ULONG TokLen = 0;
    BOOLEAN HasPathSep = FALSE;

    if (!Src) return FALSE;

    while (*Src == ' ' || *Src == '\t') Src++;

    if (*Src == '"')
    {
        Src++;
        while (*Src && *Src != '"' && TokLen < MAX_PATH - 1)
        {
            if (*Src == '/' || *Src == '\\' || *Src == ':') HasPathSep = TRUE;
            FirstToken[TokLen++] = *Src++;
        }
    }
    else
    {
        while (*Src && *Src != ' ' && *Src != '\t' && TokLen < MAX_PATH - 1)
        {
            if (*Src == '/' || *Src == '\\' || *Src == ':') HasPathSep = TRUE;
            FirstToken[TokLen++] = *Src++;
        }
    }
    FirstToken[TokLen] = '\0';

    if (TokLen == 0) return FALSE;

    /* Kalau sudah ada path eksplisit (misal "/SystemRoot/explorer.exe"), langsung normalize */
    if (HasPathSep)
    {
        return VEA_SUCCESS(RtlNormalizePath(FirstToken, OutNormalizedPath));
    }

    PPEB Peb = NtCurrentPeb();

    /* 1. Cek folder direktori aplikasi pemanggil (dari PEB ImagePathName) */
    if (Peb && Peb->ProcessParameters && Peb->ProcessParameters->ImagePathName.Buffer)
    {
        CHAR AppDir[MAX_PATH];
        PCHAR ImgBuf = Peb->ProcessParameters->ImagePathName.Buffer;
        ULONG LastSlash = 0;
        ULONG i = 0;

        while (ImgBuf[i] && i < MAX_PATH - 1)
        {
            AppDir[i] = ImgBuf[i];
            if (ImgBuf[i] == '/' || ImgBuf[i] == '\\') LastSlash = i;
            i++;
        }
        if (LastSlash > 0)
        {
            AppDir[LastSlash] = '\0';
            if (BaseTryResolveInDir(AppDir, FirstToken, OutNormalizedPath))
                return TRUE;
        }
    }

    if (CurDirOverride && CurDirOverride[0])
    {
        if (BaseTryResolveInDir(CurDirOverride, FirstToken, OutNormalizedPath))
            return TRUE;
    }
    else if (Peb && Peb->ProcessParameters && Peb->ProcessParameters->CurrentDirectory.DosPath.Buffer)
    {
        if (BaseTryResolveInDir(Peb->ProcessParameters->CurrentDirectory.DosPath.Buffer, FirstToken, OutNormalizedPath))
            return TRUE;
    }

    PCHAR PathVar = BaseGetEnvValue(EnvBlock, "PATH");
    if (PathVar)
    {
        CHAR DirEntry[MAX_PATH];
        PCHAR P = PathVar;

        while (*P)
        {
            ULONG d = 0;
            while (*P && *P != ';' && d < MAX_PATH - 1)
            {
                DirEntry[d++] = *P++;
            }
            DirEntry[d] = '\0';

            if (d > 0 && BaseTryResolveInDir(DirEntry, FirstToken, OutNormalizedPath))
            {
                return TRUE;
            }

            if (*P == ';') P++;
        }
    }

    return FALSE;
}

/* PUBLIC *****************************************************************/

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
)
{
    PROCESS_INFORMATION LocalPi;
    PROCESS_ACCESS_TOKEN AccessToken;
    VEASTATUS Status;
    BOOL CallerWantedSuspended = ((dwCreationFlags & CREATE_SUSPENDED) != 0);

    if (!lpProcessInformation)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    RtlZeroMemory(&LocalPi, sizeof(LocalPi));

    /* 1. Buat proses dalam keadaan SUSPENDED agar belum jalan pakai token parent */
    if (!CreateProcessA(
            lpApplicationName,
            lpCommandLine,
            lpProcessAttributes,
            lpThreadAttributes,
            bInheritHandles,
            dwCreationFlags | CREATE_SUSPENDED,
            lpEnvironment,
            lpCurrentDirectory,
            lpStartupInfo,
            &LocalPi))
    {
        return FALSE;
    }

    /* 2. Ganti Primary Token proses baru jika hToken diberikan */
    if (hToken != NULL)
    {
        AccessToken.Token  = hToken;
        AccessToken.Thread = LocalPi.hThread;

        Status = VzSetInformationProcess(
            LocalPi.hProcess,
            ProcessAccessToken,
            &AccessToken,
            sizeof(AccessToken)
        );
        if (!VEA_SUCCESS(Status))
        {
            VzTerminateProcess(LocalPi.hProcess, Status);
            VzClose(LocalPi.hThread);
            VzClose(LocalPi.hProcess);
            BaseSetLastVeaError(Status);
            return FALSE;
        }
    }

    /* 3. Jalankan thread utama jika caller tidak meminta CREATE_SUSPENDED */
    if (!CallerWantedSuspended)
    {
        VzResumeThread(LocalPi.hThread, NULL);
    }

    *lpProcessInformation = LocalPi;
    return TRUE;
}

BOOL
VEAPI
CreateProcessA(
    IN PSTR lpApplicationName,
    IN PSTR lpCommandLine,
    IN LPSECURITY_ATTRIBUTES lpProcessAttributes,
    IN LPSECURITY_ATTRIBUTES lpThreadAttributes,
    IN BOOL bInheritHandles,
    IN DWORD dwCreationFlags,
    IN PVOID lpEnvironment,
    IN PSTR lpCurrentDirectory,
    IN LPSTARTUPINFOA lpStartupInfo,
    OUT LPPROCESS_INFORMATION lpProcessInformation
)
{
    ANSI_STRING ImagePath, CmdLine, CurDir;
    PRTL_USER_PROCESS_PARAMETERS ProcessParams = NULL;
    RTL_USER_PROCESS_INFORMATION ProcessInfo;
    CSR_KPC_MESSAGE CsrMsg;
    PBASE_CREATE_PROCESS_MSG CreateMsg;
    VEASTATUS Status;
    CHAR NormalizedAppName[MAX_PATH];
    PVOID EffectiveEnv = lpEnvironment;

    UNREFERENCED_PARAMETER(lpProcessAttributes);
    UNREFERENCED_PARAMETER(lpThreadAttributes);
    UNREFERENCED_PARAMETER(lpStartupInfo);

    if (!lpProcessInformation || (!lpApplicationName && !lpCommandLine))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    if ((dwCreationFlags & (DETACHED_PROCESS | CREATE_NEW_CONSOLE)) ==
        (DETACHED_PROCESS | CREATE_NEW_CONSOLE))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    RtlZeroMemory(lpProcessInformation, sizeof(PROCESS_INFORMATION));
    RtlZeroMemory(&ProcessInfo, sizeof(ProcessInfo));

    RtlInitAnsiString(&CmdLine, lpCommandLine ? lpCommandLine : lpApplicationName);
    RtlInitAnsiString(&CurDir, lpCurrentDirectory);

    if (!EffectiveEnv && NtCurrentPeb() && NtCurrentPeb()->ProcessParameters)
    {
        EffectiveEnv = NtCurrentPeb()->ProcessParameters->Environment;
    }

    if (lpApplicationName != NULL)
    {
        if (!VEA_SUCCESS(RtlNormalizePath((PCHAR)lpApplicationName, NormalizedAppName)))
        {
            SetLastError(ERROR_PATH_NOT_FOUND);
            return FALSE;
        }
    }
    else
    {
        if (!BaseSearchExecutablePath((PCHAR)lpCommandLine, (PCHAR)lpCurrentDirectory, (PCHAR)EffectiveEnv, NormalizedAppName))
        {
            SetLastError(ERROR_FILE_NOT_FOUND);
            return FALSE;
        }
    }

    RtlInitAnsiString(&ImagePath, NormalizedAppName);

    Status = RtlCreateProcessParameters(
        &ProcessParams,
        &ImagePath,
        NULL,
        lpCurrentDirectory ? &CurDir : NULL,
        &CmdLine,
        EffectiveEnv,
        NULL,
        NULL,
        NULL,
        NULL
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[KERNELAPI] RtlCreateProcessParameters gagal: 0x%08X\n\r", Status);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    Status = RtlCreateUserProcess(
        &ImagePath,
        OBJ_CASE_INSENSITIVE,
        ProcessParams,
        NULL,
        NULL,
        NULL,
        (BOOLEAN)bInheritHandles,
        NULL,
        NULL,
        &ProcessInfo
    );
    RtlDestroyProcessParameters(ProcessParams);

    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    RtlZeroMemory(&CsrMsg, sizeof(CsrMsg));
    CreateMsg = (PBASE_CREATE_PROCESS_MSG)CsrMsg.Data;
    CreateMsg->ProcessHandle = ProcessInfo.ProcessHandle;
    CreateMsg->ThreadHandle  = ProcessInfo.ThreadHandle;
    CreateMsg->ClientId      = ProcessInfo.ClientId;
    CreateMsg->CreationFlags = dwCreationFlags;

    Status = CsrClientCallServer(
        &CsrMsg.Header,
        CSR_MAKE_API_NUMBER(CSR_SERVER_BASE, BasepCreateProcess),
        sizeof(BASE_CREATE_PROCESS_MSG)
    );
    if (!VEA_SUCCESS(Status))
    {
        VzTerminateProcess(ProcessInfo.ProcessHandle, Status);
        VzClose(ProcessInfo.ThreadHandle);
        VzClose(ProcessInfo.ProcessHandle);
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    if (!(dwCreationFlags & CREATE_SUSPENDED))
    {
        VzResumeThread(ProcessInfo.ThreadHandle, NULL);
    }

    lpProcessInformation->hProcess    = ProcessInfo.ProcessHandle;
    lpProcessInformation->hThread     = ProcessInfo.ThreadHandle;
    lpProcessInformation->dwProcessId = (DWORD)(ULONG_PTR)ProcessInfo.ClientId.UniqueProcess;
    lpProcessInformation->dwThreadId  = (DWORD)(ULONG_PTR)ProcessInfo.ClientId.UniqueThread;
    return TRUE;
}

VOID
VEAPI
ExitProcess(
    IN UINT uExitCode
)
{
    CSR_KPC_MESSAGE CsrMsg;
    PBASE_EXIT_PROCESS_MSG ExitMsg;

    // LdrShutdownProcess();

    RtlZeroMemory(&CsrMsg, sizeof(CsrMsg));
    ExitMsg = (PBASE_EXIT_PROCESS_MSG)CsrMsg.Data;
    ExitMsg->ExitCode = uExitCode;

    CsrClientCallServer(
        &CsrMsg.Header,
        CSR_MAKE_API_NUMBER(CSR_SERVER_BASE, BasepExitProcess),
        sizeof(BASE_EXIT_PROCESS_MSG)
    );

    VzTerminateProcess(NtCurrentProcess(), (VEASTATUS)uExitCode);

    while (1)
    {
        __asm__ __volatile__("pause");
    }
}

VOID
WINAPI
ExitThread(
    IN ULONG dwExitCode
)
{
    VeaTerminateThread((HANDLE)-2, (VEASTATUS)dwExitCode);

    /* Fallback jika syscall kembali secara tidak terduga */
    while (TRUE)
    {
    }
}

BOOL
WINAPI
TerminateProcess(
    IN HANDLE hProcess,
    IN UINT uExitCode
)
{
    CSR_KPC_MESSAGE CsrMsg;
    PBASE_TERMINATE_PROCESS_MSG TerminateMsg;
    PROCESS_BASIC_INFORMATION ProcessInfo;
    VEASTATUS Status;

    if (!hProcess)
    {
        BaseSetLastVeaError(STATUS_INVALID_HANDLE);
        return FALSE;
    }

    Status = VzQueryInformationProcess(
        hProcess,
        ProcessBasicInformation,
        &ProcessInfo,
        sizeof(ProcessInfo),
        NULL
    );
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    RtlZeroMemory(&CsrMsg, sizeof(CsrMsg));
    TerminateMsg = (PBASE_TERMINATE_PROCESS_MSG)CsrMsg.Data;
    TerminateMsg->ProcessId = (HANDLE)ProcessInfo.UniqueProcessId;
    TerminateMsg->ExitCode = uExitCode;

    Status = CsrClientCallServer(
        &CsrMsg.Header,
        CSR_MAKE_API_NUMBER(CSR_SERVER_BASE, BasepTerminateProcess),
        sizeof(BASE_TERMINATE_PROCESS_MSG)
    );
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    Status = VzTerminateProcess(hProcess, (VEASTATUS)uExitCode);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

BOOL
WINAPI
TerminateThread(
    IN HANDLE hThread,
    IN DWORD dwExitCode
)
{
    CSR_KPC_MESSAGE CsrMsg;
    PBASE_TERMINATE_THREAD_MSG TerminateMsg;
    THREAD_BASIC_INFORMATION ThreadInfo;
    VEASTATUS Status;

    if (!hThread)
    {
        BaseSetLastVeaError(STATUS_INVALID_HANDLE);
        return FALSE;
    }

    Status = VzQueryInformationThread(
        hThread,
        ThreadBasicInformation,
        &ThreadInfo,
        sizeof(ThreadInfo),
        NULL
    );
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    RtlZeroMemory(&CsrMsg, sizeof(CsrMsg));
    TerminateMsg = (PBASE_TERMINATE_THREAD_MSG)CsrMsg.Data;
    TerminateMsg->ClientId = ThreadInfo.ClientId;
    TerminateMsg->ExitCode = dwExitCode;

    Status = CsrClientCallServer(
        &CsrMsg.Header,
        CSR_MAKE_API_NUMBER(CSR_SERVER_BASE, BasepTerminateThread),
        sizeof(BASE_TERMINATE_THREAD_MSG)
    );
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    Status = VzTerminateThread(hThread, (VEASTATUS)dwExitCode);
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

HANDLE
VEAPI
CreateJobObjectA(
    IN LPSECURITY_ATTRIBUTES lpJobAttributes OPTIONAL,
    IN PSTR lpName OPTIONAL
)
{
    VEASTATUS Status;
    HANDLE hJob = NULL;
    ANSI_STRING JobName;
    PANSI_STRING pJobName = NULL;
    OBJECT_ATTRIBUTES ObjectAttributes;

    if (lpName && lpName[0] != '\0')
    {
        RtlInitAnsiString(&JobName, lpName);
        pJobName = &JobName;
    }

    UserpInitJobObjectAttributes(&ObjectAttributes, lpJobAttributes, pJobName);

    Status = VeaCreateJobObject(
        &hJob,
        JOB_OBJECT_ALL_ACCESS,
        &ObjectAttributes
    );

    if (!VEA_SUCCESS(Status))
    {
        RtlSetLastVeapiError(Status);
        return NULL;
    }

    if (Status == STATUS_OBJECT_NAME_EXISTS)
    {
        SetLastError(ERROR_ALREADY_EXISTS);
    }
    else
    {
        SetLastError(ERROR_SUCCESS);
    }

    return hJob;
}

HANDLE
VEAPI
OpenJobObjectA(
    IN DWORD dwDesiredAccess,
    IN BOOL bInheritHandle,
    IN PSTR lpName
)
{
#if 0
    VEASTATUS Status;
    HANDLE hJob = NULL;
    ANSI_STRING JobName;
    OBJECT_ATTRIBUTES ObjectAttributes;
    ULONG Attributes = 0;

    if (!lpName || lpName[0] == '\0')
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    if (bInheritHandle)
    {
        Attributes |= OBJ_INHERIT;
    }

    RtlInitAnsiString(&JobName, lpName);
    InitializeObjectAttributes(
        &ObjectAttributes,
        &JobName,
        Attributes,
        NULL,
        NULL
    );

    Status = VeaOpenJobObject(
        &hJob,
        (ACCESS_MASK)dwDesiredAccess,
        &ObjectAttributes
    );

    if (!VEA_SUCCESS(Status))
    {
        RtlSetLastVeapiError(Status);
        return NULL;
    }

    return hJob;
#elif 1
    DPRINT("OpenJobObjectA is unimplemented\n");
    return NULL;
#endif
}

BOOL
VEAPI
AssignProcessToJobObject(
    IN HANDLE hJob,
    IN HANDLE hProcess
)
{
    VEASTATUS Status;

    Status = VeaAssignProcessToJobObject(hJob, hProcess);
    if (!VEA_SUCCESS(Status))
    {
        RtlSetLastVeapiError(Status);
        return FALSE;
    }

    return TRUE;
}

BOOL
VEAPI
TerminateJobObject(
    IN HANDLE hJob,
    IN UINT uExitCode
)
{
    VEASTATUS Status;

    Status = VeaTerminateJobObject(hJob, (VEASTATUS)uExitCode);
    if (!VEA_SUCCESS(Status))
    {
        RtlSetLastVeapiError(Status);
        return FALSE;
    }

    return TRUE;
}


/* EOF */