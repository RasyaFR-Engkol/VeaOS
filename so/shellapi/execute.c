/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : execute.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Shell Execute
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <shellapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file execute.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
PSTR
ShpGetFileExtensionA(
    IN PCSTR Path
)
{
    if (!Path) return NULL;

    PCSTR LastDot   = NULL;
    PCSTR LastSlash = NULL;

    for (PCSTR p = Path; *p != '\0'; p++)
    {
        if (*p == '/' || *p == '\\')
        {
            LastSlash = p;
            LastDot   = NULL;
        }
        else if (*p == '.')
        {
            LastDot = p;
        }
    }

    if (LastDot && (!LastSlash || LastDot > LastSlash))
    {
        return LastDot;
    }
    return NULL;
}

static
BOOL
ShpIsExecutableExtA(
    IN PSTR Ext
)
{
    if (!Ext) return FALSE;

    if ((Ext[1] == 'e' || Ext[1] == 'E') &&
        (Ext[2] == 'l' || Ext[2] == 'L') &&
        (Ext[3] == 'f' || Ext[3] == 'F') &&
        Ext[4] == '\0')
    {
        return TRUE;
    }

    if ((Ext[1] == 'e' || Ext[1] == 'E') &&
        (Ext[2] == 'x' || Ext[2] == 'X') &&
        (Ext[3] == 'e' || Ext[3] == 'E') &&
        Ext[4] == '\0')
    {
        return TRUE;
    }

    return FALSE;
}

static
BOOL
ShpLookupFileAssociationA(
    IN PSTR Ext,
    IN PSTR Verb,
    OUT PSTR OutCmdTemplate,
    IN DWORD OutSize
)
{
    if (!Ext || !OutCmdTemplate || OutSize == 0)
    {
        return FALSE;
    }

    PCSTR Action = (Verb && Verb[0] != '\0') ? Verb : "open";
    CHAR  ProgId[128];
    CHAR  SubKey[256];
    HKEY  hKey = NULL;
    DWORD Type = 0;
    DWORD Size = sizeof(ProgId);

    RtlZeroMemory(ProgId, sizeof(ProgId));

    /* Baca ProgID dari HKCR\<ext> (misal: ".txt" -> "txtfile") */
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, (PSTR)Ext, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey)
    {
        return FALSE;
    }

    LONG Status = RegQueryValueExA(hKey, NULL, NULL, &Type, (PBYTE)ProgId, &Size);
    RegCloseKey(hKey);

    if (Status != ERROR_SUCCESS || ProgId[0] == '\0')
    {
        return FALSE;
    }

    /* Baca command dari HKCR\<ProgID>\shell\<verb>\command */
    RtlStringCbPrintfA(SubKey, sizeof(SubKey), "%s\\shell\\%s\\command", ProgId, Action);

    hKey = NULL;
    Size = OutSize;
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, SubKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey)
    {
        return FALSE;
    }

    Status = RegQueryValueExA(hKey, NULL, NULL, &Type, (PBYTE)OutCmdTemplate, &Size);
    RegCloseKey(hKey);

    return (Status == ERROR_SUCCESS && OutCmdTemplate[0] != '\0');
}

static VOID
ShpFormatAssocCommandA(
    IN  PCSTR Template,
    IN  PCSTR TargetFile,
    IN  PCSTR ExtraArgs,
    OUT PSTR  OutCmdLine,
    IN  DWORD OutSize
)
{
    BOOL Replaced = FALSE;
    DWORD Pos = 0;

    for (PCSTR p = Template; *p != '\0' && Pos + 1 < OutSize; p++)
    {
        if (p[0] == '%' && (p[1] == '1' || p[1] == 'L' || p[1] == 'l'))
        {
            ULONG FileLen = RtlRawStringLength((PCHAR)TargetFile);
            if (Pos + FileLen < OutSize)
            {
                RtlCopyMemory(OutCmdLine + Pos, TargetFile, FileLen);
                Pos += FileLen;
            }
            Replaced = TRUE;
            p++;
        }
        else
        {
            OutCmdLine[Pos++] = *p;
        }
    }
    OutCmdLine[Pos] = '\0';

    if (!Replaced)
    {
        CHAR Temp[512];
        RtlCopyRawStringN(Temp, OutCmdLine, sizeof(Temp) - 1);
        RtlStringCbPrintfA(OutCmdLine, OutSize, "%s \"%s\"", Temp, TargetFile);
    }

    if (ExtraArgs && ExtraArgs[0] != '\0')
    {
        CHAR Temp[512];
        RtlCopyRawStringN(Temp, OutCmdLine, sizeof(Temp) - 1);
        RtlStringCbPrintfA(OutCmdLine, OutSize, "%s %s", Temp, ExtraArgs);
    }
}

static UINT
ShpMapWin32ErrorToSeErr(
    IN DWORD Win32Err
)
{
    switch (Win32Err)
    {
        case ERROR_FILE_NOT_FOUND:  return SE_ERR_FNF;
        case ERROR_PATH_NOT_FOUND:  return SE_ERR_PNF;
        case ERROR_ACCESS_DENIED:   return SE_ERR_ACCESSDENIED;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:     return SE_ERR_OOM;
        default:                    return SE_ERR_FNF;
    }
}

/* PUBLIC *****************************************************************/

BOOL
VEAPI
ShellExecuteExA(
    IN OUT PSHELLEXECUTEINFOA pExecInfo
)
{
    if (!pExecInfo || pExecInfo->cbSize < sizeof(SHELLEXECUTEINFOA) ||
        !pExecInfo->lpFile || pExecInfo->lpFile[0] == '\0')
    {
        if (pExecInfo)
        {
            pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)SE_ERR_FNF;
        }
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    pExecInfo->hProcess = NULL;
    pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)SE_ERR_FNF;

    CHAR ResolvedFile[MAX_PATH];
    CHAR ResolvedDir[MAX_PATH];
    CHAR TargetPath[MAX_PATH];
    CHAR WorkingDir[MAX_PATH];
    CHAR Arguments[256];
    CHAR CmdLine[512];

    RtlZeroMemory(ResolvedFile, sizeof(ResolvedFile));
    RtlZeroMemory(ResolvedDir,  sizeof(ResolvedDir));
    RtlZeroMemory(TargetPath,   sizeof(TargetPath));
    RtlZeroMemory(WorkingDir,   sizeof(WorkingDir));
    RtlZeroMemory(Arguments,    sizeof(Arguments));
    RtlZeroMemory(CmdLine,      sizeof(CmdLine));

    if (pExecInfo->fMask & SEE_MASK_DOENVSUBST)
    {
        ExpandEnvironmentStringsA((PSTR)pExecInfo->lpFile, ResolvedFile, sizeof(ResolvedFile));
        if (pExecInfo->lpDirectory && pExecInfo->lpDirectory[0] != '\0')
        {
            ExpandEnvironmentStringsA((PSTR)pExecInfo->lpDirectory, ResolvedDir, sizeof(ResolvedDir));
        }
    }
    else
    {
        RtlCopyRawStringN(ResolvedFile, (PCHAR)pExecInfo->lpFile, sizeof(ResolvedFile) - 1);
        if (pExecInfo->lpDirectory && pExecInfo->lpDirectory[0] != '\0')
        {
            RtlCopyRawStringN(ResolvedDir, (PCHAR)pExecInfo->lpDirectory, sizeof(ResolvedDir) - 1);
        }
    }

    INT ShowCmd = pExecInfo->nShow ? pExecInfo->nShow : SW_SHOWNORMAL;

    /* 1. Jika target adalah VeaOS Shortcut (.vs), bongkar dulu */
    if (ShIsShortcutFileA(ResolvedFile))
    {
        VEA_SHORTCUT_INFO ScInfo;
        if (!ShLoadShortcutA(ResolvedFile, &ScInfo))
        {
            pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)SE_ERR_FNF;
            SetLastError(ERROR_FILE_NOT_FOUND);
            return FALSE;
        }

        RtlCopyRawStringN(TargetPath, ScInfo.TargetPath, sizeof(TargetPath) - 1);

        if (ResolvedDir[0] != '\0')
        {
            RtlCopyRawStringN(WorkingDir, ResolvedDir, sizeof(WorkingDir) - 1);
        }
        else if (ScInfo.WorkingDir[0] != '\0')
        {
            RtlCopyRawStringN(WorkingDir, ScInfo.WorkingDir, sizeof(WorkingDir) - 1);
        }

        if (ScInfo.Arguments[0] != '\0' && pExecInfo->lpParameters && pExecInfo->lpParameters[0] != '\0')
        {
            RtlStringCbPrintfA(Arguments, sizeof(Arguments), "%s %s",
                               ScInfo.Arguments, pExecInfo->lpParameters);
        }
        else if (ScInfo.Arguments[0] != '\0')
        {
            RtlCopyRawStringN(Arguments, ScInfo.Arguments, sizeof(Arguments) - 1);
        }
        else if (pExecInfo->lpParameters && pExecInfo->lpParameters[0] != '\0')
        {
            RtlCopyRawStringN(Arguments, (PCHAR)pExecInfo->lpParameters, sizeof(Arguments) - 1);
        }

        if (ScInfo.ShowCommand != 0)
        {
            ShowCmd = (INT)ScInfo.ShowCommand;
        }

        ShFreeShortcut(&ScInfo);
    }
    else
    {
        RtlCopyRawStringN(TargetPath, ResolvedFile, sizeof(TargetPath) - 1);
        if (ResolvedDir[0] != '\0')
        {
            RtlCopyRawStringN(WorkingDir, ResolvedDir, sizeof(WorkingDir) - 1);
        }
        if (pExecInfo->lpParameters && pExecInfo->lpParameters[0] != '\0')
        {
            RtlCopyRawStringN(Arguments, (PCHAR)pExecInfo->lpParameters, sizeof(Arguments) - 1);
        }
    }

    /* Fallback WorkingDir ke %USERPROFILE% jika masih kosong */
    if (WorkingDir[0] == '\0')
    {
        SHGetFolderPathA(NULL, CSIDL_PROFILE, NULL, SHGFP_TYPE_CURRENT, WorkingDir);
    }

    /* 2. Cek apakah target adalah direktori */
    DWORD Attr = GetFileAttributesA(TargetPath);
    if (Attr != INVALID_FILE_ATTRIBUTES && (Attr & FILE_ATTRIBUTE_DIRECTORY))
    {
        RtlStringCbPrintfA(CmdLine, sizeof(CmdLine), "\"D1P1:/VeaOS/explorer.elf\" \"%s\"", TargetPath);
    }
    else
    {
        PCSTR Ext = ShpGetFileExtensionA(TargetPath);

        /* 3. Cek apakah executable langsung (.elf / .exe) atau tanpa ekstensi */
        if (Ext == NULL || ShpIsExecutableExtA(Ext))
        {
            if (Arguments[0] != '\0')
            {
                RtlStringCbPrintfA(CmdLine, sizeof(CmdLine), "\"%s\" %s", TargetPath, Arguments);
            }
            else
            {
                RtlStringCbPrintfA(CmdLine, sizeof(CmdLine), "\"%s\"", TargetPath);
            }
        }
        else
        {
            /* 4. Cari handler asosiasi ekstensi di HKCR */
            CHAR AssocTemplate[256];
            RtlZeroMemory(AssocTemplate, sizeof(AssocTemplate));

            if (!ShpLookupFileAssociationA(Ext, pExecInfo->lpVerb, AssocTemplate, sizeof(AssocTemplate)))
            {
                pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)SE_ERR_NOASSOC;
                SetLastError(ERROR_NO_ASSOCIATION);
                return FALSE;
            }

            ShpFormatAssocCommandA(AssocTemplate, TargetPath, Arguments, CmdLine, sizeof(CmdLine));
        }
    }

    /* 5. Eksekusi proses via CreateProcessA */
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    RtlZeroMemory(&si, sizeof(si));
    si.cb          = sizeof(si);
    si.dwFlags     = STARTF_USESHOWWINDOW;
    si.wShowWindow = (WORD)ShowCmd;
    RtlZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(
            NULL,
            CmdLine,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            (WorkingDir[0] != '\0') ? WorkingDir : NULL,
            &si,
            &pi))
    {
        DWORD Err = GetLastError();
        UINT SeErr = ShpMapWin32ErrorToSeErr(Err);
        pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)SeErr;
        return FALSE;
    }

    CloseHandle(pi.hThread);

    if (pExecInfo->fMask & SEE_MASK_NOCLOSEPROCESS)
    {
        pExecInfo->hProcess = pi.hProcess;
    }
    else
    {
        CloseHandle(pi.hProcess);
    }

    /* Sesuai kontrak Win32: nilai > 32 menandakan sukses */
    pExecInfo->hInstApp = (HINSTANCE)(ULONG_PTR)42;
    return TRUE;
}

HINSTANCE
VEAPI
ShellExecuteA(
    IN HWND  hwnd,
    IN PCSTR lpOperation,
    IN PCSTR lpFile,
    IN PCSTR lpParameters,
    IN PCSTR lpDirectory,
    IN INT   nShowCmd
)
{
    SHELLEXECUTEINFOA sei;
    RtlZeroMemory(&sei, sizeof(sei));
    sei.cbSize       = sizeof(SHELLEXECUTEINFOA);
    sei.fMask        = SEE_MASK_FLAG_NO_UI;
    sei.hwnd         = hwnd;
    sei.lpVerb       = lpOperation;
    sei.lpFile       = lpFile;
    sei.lpParameters = lpParameters;
    sei.lpDirectory  = lpDirectory;
    sei.nShow        = nShowCmd;

    ShellExecuteExA(&sei);
    return sei.hInstApp;
}

/* EOF */