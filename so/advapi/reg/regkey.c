/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : regkey.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Advance API VeaKey 
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "objattr.h"
#include <advapi_private.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file regkey.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static HANDLE gHklmRootHandle = NULL;
static HANDLE gHkcuRootHandle = NULL;
static HANDLE gHkcrRootHandle = NULL;
static HANDLE gHkuRootHandle  = NULL;

/* PRIVATE ****************************************************************/

static LSTATUS
AdvpStatusToWin32(
    IN VEASTATUS Status
)
{
    if (VEA_SUCCESS(Status))
        return ERROR_SUCCESS;

    switch (Status)
    {
        case STATUS_OBJECT_NAME_NOT_FOUND:
        case STATUS_OBJECT_PATH_NOT_FOUND:
            return ERROR_FILE_NOT_FOUND;

        case STATUS_ACCESS_DENIED:
            return ERROR_ACCESS_DENIED;

        case STATUS_INVALID_HANDLE:
            return ERROR_INVALID_HANDLE;

        case STATUS_INVALID_PARAMETER:
        case STATUS_OBJECT_PATH_INVALID:
        case STATUS_NAME_TOO_LONG:
            return ERROR_INVALID_PARAMETER;

        case STATUS_BUFFER_TOO_SMALL:
        case STATUS_BUFFER_OVERFLOW:
            return ERROR_MORE_DATA;

        case STATUS_NO_MORE_ENTRIES:
            return ERROR_NO_MORE_ITEMS;

        default:
            return ERROR_INVALID_PARAMETER;
    }
}

static BOOLEAN
AdvpNormalizeSubKey(
    IN  PSTR lpSubKey,
    OUT PCHAR  OutBuf,
    IN  ULONG  OutBufSize,
    OUT PUSHORT OutLen
)
{
    if (!OutBuf || OutBufSize == 0)
        return FALSE;

    OutBuf[0] = '\0';
    *OutLen = 0;

    if (!lpSubKey)
        return TRUE;

    while (*lpSubKey == '\\' || *lpSubKey == '/')
        lpSubKey++;

    ULONG i = 0;
    while (lpSubKey[i] != '\0')
    {
        if (i + 1 >= OutBufSize)
            return FALSE;

        CHAR c = lpSubKey[i];
        OutBuf[i] = (c == '\\') ? '/' : c;
        i++;
    }

    /* Hapus trailing slash jika ada */
    while (i > 0 && OutBuf[i - 1] == '/')
        i--;

    OutBuf[i] = '\0';
    *OutLen = (USHORT)i;
    return TRUE;
}

static BOOLEAN
AdvpSidToStringA(
    IN  PVEA_SID  Sid,
    OUT PCHAR OutBuf,
    IN  ULONG OutBufSize
)
{
    if (!Sid || !OutBuf || OutBufSize < 32)
        return FALSE;

    /* Format: S-<Revision>-<Authority>-<MachineID>-<UserID> */
    /* Untuk Rasya -> "S-83-5-21-1000" (atau jika Revision == 'S', tetap unik & deterministik) */
    VEASTATUS Status = RtlStringCbPrintfA(
        OutBuf,
        OutBufSize,
        "S-%u-%u-%u-%u",
        (ULONG)Sid->Revision,
        (ULONG)Sid->Authority,
        Sid->MachineID,
        Sid->UserID
    );

    return VEA_SUCCESS(Status);
}

static BOOLEAN
AdvpGetCurrentUserRegistryPath(
    OUT PCHAR OutPath,
    IN  ULONG OutPathSize,
    OUT PBOOLEAN IsImpersonating OPTIONAL
)
{
    HANDLE hToken = NULL;
    BOOLEAN Impersonating = FALSE;
    VEASTATUS Status;

    if (IsImpersonating)
        *IsImpersonating = FALSE;

    /* 1. Cek Thread Token dulu (jika sedang impersonating client) */
    Status = VzOpenThreadToken(NtCurrentThread(), TOKEN_QUERY, TRUE, &hToken);
    if (VEA_SUCCESS(Status) && hToken != NULL)
    {
        Impersonating = TRUE;
    }
    else
    {
        /* 2. Fallback ke Process Primary Token */
        Status = VzOpenProcessToken(NtCurrentProcess(), TOKEN_QUERY, &hToken);
        if (!VEA_SUCCESS(Status) || hToken == NULL)
            return FALSE;
    }

    UCHAR TokenInfoBuf[128];
    ULONG ReturnLength = 0;
    RtlZeroMemory(TokenInfoBuf, sizeof(TokenInfoBuf));

    Status = VzQueryInformationToken(
        hToken,
        TokenUser,
        TokenInfoBuf,
        sizeof(TokenInfoBuf),
        &ReturnLength
    );
    VeaClose(hToken);

    if (!VEA_SUCCESS(Status))
        return FALSE;

    PTOKEN_USER TokenUserInfo = (PTOKEN_USER)TokenInfoBuf;
    CHAR SidString[96];
    if (!AdvpSidToStringA(TokenUserInfo->User.Sid, SidString, sizeof(SidString)))
        return FALSE;

    /* SYSTEM (S-1-5-18) selalu pakai .DEFAULT */
    if (RtlRawStringCompare(SidString, "S-1-5-18") == 0)
        return FALSE;

    RtlStringCbPrintfA(OutPath, OutPathSize, "/REGISTRY/USER/%s", SidString);
    if (IsImpersonating)
        *IsImpersonating = Impersonating;

    return TRUE;
}

static VEASTATUS
AdvpOpenRootPath(
    IN  PSTR  RootPath,
    OUT PHANDLE OutHandle
)
{
    ANSI_STRING PathStr;
    OBJECT_ATTRIBUTES ObjAttr;

    RtlInitAnsiString(&PathStr, (PCHAR)RootPath);
    InitializeObjectAttributes(&ObjAttr, &PathStr, 0, NULL, NULL);

    return VeaOpenVeaKey(OutHandle, KEY_READ | KEY_WRITE, &ObjAttr);
}

static LSTATUS
AdvpResolveBaseKey(
    IN  HKEY    hKey,
    OUT PHANDLE RealHandle,
    OUT PSTR   *OutDirectPrefix
)
{
    if (!hKey || !RealHandle || !OutDirectPrefix)
        return ERROR_INVALID_HANDLE;

    *RealHandle      = NULL;
    *OutDirectPrefix = NULL;

    if (!IS_PREDEFINED_HKEY(hKey))
    {
        *RealHandle = (HANDLE)hKey;
        return ERROR_SUCCESS;
    }

    switch ((ULONG_PTR)hKey)
    {
        case (ULONG_PTR)HKEY_LOCAL_MACHINE:
            *OutDirectPrefix = "/REGISTRY/MACHINE";
            return ERROR_SUCCESS;

        case (ULONG_PTR)HKEY_USERS:
            *OutDirectPrefix = "/REGISTRY/USER";
            return ERROR_SUCCESS;

        case (ULONG_PTR)HKEY_CURRENT_USER:
        {
            CHAR UserKeyPath[128];
            BOOLEAN Impersonating = FALSE;

            /* Jika sudah di-cache dan tidak sedang impersonating, pakai cache */
            if (gHkcuRootHandle != NULL && !Impersonating)
            {
                *RealHandle = gHkcuRootHandle;
                return ERROR_SUCCESS;
            }

            if (AdvpGetCurrentUserRegistryPath(UserKeyPath, sizeof(UserKeyPath), &Impersonating))
            {
                HANDLE hUserKey = NULL;
                VEASTATUS Status = AdvpOpenRootPath(UserKeyPath, &hUserKey);
                if (VEA_SUCCESS(Status))
                {
                    if (!Impersonating)
                    {
                        gHkcuRootHandle = hUserKey;
                    }
                    *RealHandle = hUserKey;
                    return ERROR_SUCCESS;
                }
            }

            /* Fallback ke .DEFAULT jika hive user belum di-mount atau proses SYSTEM */
            if (gHkcuRootHandle == NULL)
            {
                VEASTATUS Status = AdvpOpenRootPath("/REGISTRY/USER/.DEFAULT", &gHkcuRootHandle);
                if (!VEA_SUCCESS(Status))
                    return AdvpStatusToWin32(Status);
            }

            *RealHandle = gHkcuRootHandle;
            return ERROR_SUCCESS;
        }

        case (ULONG_PTR)HKEY_CLASSES_ROOT:
            if (gHkcrRootHandle == NULL)
            {
                VEASTATUS Status = AdvpOpenRootPath("/REGISTRY/MACHINE/SOFTWARE/Classes", &gHkcrRootHandle);
                if (!VEA_SUCCESS(Status))
                    return AdvpStatusToWin32(Status);
            }
            *RealHandle = gHkcrRootHandle;
            return ERROR_SUCCESS;

        default:
            return ERROR_INVALID_HANDLE;
    }
}

/* PUBLIC *****************************************************************/

LSTATUS
VEAPI
RegOpenKeyExA(
    IN     HKEY   hKey,
    IN     PCSTR  lpSubKey,
    IN     DWORD  ulOptions,
    IN     REGSAM samDesired,
    OUT    HKEY  *phkResult
)
{
    UNREFERENCED_PARAMETER(ulOptions);

    if (!phkResult)
        return ERROR_INVALID_PARAMETER;

    *phkResult = NULL;

    HANDLE BaseHandle = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    CHAR NormPath[256];
    USHORT NormLen = 0;
    if (!AdvpNormalizeSubKey((PSTR)lpSubKey, NormPath, sizeof(NormPath), &NormLen))
        return ERROR_INVALID_PARAMETER;

    /* Jika subkey kosong */
    if (NormLen == 0)
    {
        if (IS_PREDEFINED_HKEY(hKey))
        {
            *phkResult = hKey;
            return ERROR_SUCCESS;
        }
        *phkResult = hKey;
        return ERROR_SUCCESS;
    }

    CHAR FullPath[320];
    ANSI_STRING SubKeyStr;
    OBJECT_ATTRIBUTES ObjAttr;

    if (DirectPrefix != NULL)
    {
        RtlStringCbPrintfA(FullPath, sizeof(FullPath), "%s/%s", DirectPrefix, NormPath);
        RtlInitAnsiString(&SubKeyStr, FullPath);
        InitializeObjectAttributes(&ObjAttr, &SubKeyStr, 0, NULL, NULL);
    }
    else
    {
        SubKeyStr.Buffer        = NormPath;
        SubKeyStr.Length        = NormLen;
        SubKeyStr.MaximumLength = NormLen + 1;
        InitializeObjectAttributes(&ObjAttr, &SubKeyStr, 0, BaseHandle, NULL);
    }

    HANDLE OpenedHandle = NULL;
    VEASTATUS Status = VeaOpenVeaKey(&OpenedHandle, samDesired, &ObjAttr);
    if (!VEA_SUCCESS(Status))
        return AdvpStatusToWin32(Status);

    *phkResult = (HKEY)OpenedHandle;
    return ERROR_SUCCESS;
}

LSTATUS
VEAPI
RegCreateKeyExA(
    IN     HKEY   hKey,
    IN     PCSTR  lpSubKey,
    IN     DWORD  Reserved,
    IN     PSTR   lpClass,
    IN     DWORD  dwOptions,
    IN     REGSAM samDesired,
    IN     PVOID  lpSecurityAttributes,
    OUT    PHKEY  phkResult,
    OUT    PDWORD lpdwDisposition
)
{
    UNREFERENCED_PARAMETER(Reserved);
    UNREFERENCED_PARAMETER(lpSecurityAttributes);

    if (!phkResult || !lpSubKey || lpSubKey[0] == '\0')
        return ERROR_INVALID_PARAMETER;

    *phkResult = NULL;

    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    CHAR NormPath[256];
    USHORT NormLen = 0;
    if (!AdvpNormalizeSubKey((PSTR)lpSubKey, NormPath, sizeof(NormPath), &NormLen) || NormLen == 0)
        return ERROR_INVALID_PARAMETER;

    CHAR FullPath[320];
    ANSI_STRING SubKeyStr;
    OBJECT_ATTRIBUTES ObjAttr;

    if (DirectPrefix != NULL)
    {
        RtlStringCbPrintfA(FullPath, sizeof(FullPath), "%s/%s", DirectPrefix, NormPath);
        RtlInitAnsiString(&SubKeyStr, FullPath);
        InitializeObjectAttributes(&ObjAttr, &SubKeyStr, 0, NULL, NULL);
    }
    else
    {
        SubKeyStr.Buffer        = NormPath;
        SubKeyStr.Length        = NormLen;
        SubKeyStr.MaximumLength = NormLen + 1;
        InitializeObjectAttributes(&ObjAttr, &SubKeyStr, 0, BaseHandle, NULL);
    }

    ANSI_STRING ClassStr;
    PANSI_STRING pClassStr = NULL;
    if (lpClass)
    {
        RtlInitAnsiString(&ClassStr, lpClass);
        pClassStr = &ClassStr;
    }

    HANDLE CreatedHandle = NULL;
    ULONG Disposition = 0;
    VEASTATUS Status = VzCreateKey(
        &CreatedHandle,
        samDesired,
        &ObjAttr,
        0,
        pClassStr,
        dwOptions,
        &Disposition
    );

    if (!VEA_SUCCESS(Status))
        return AdvpStatusToWin32(Status);

    *phkResult = (HKEY)CreatedHandle;
    if (lpdwDisposition)
        *lpdwDisposition = Disposition;

    return ERROR_SUCCESS;
}

LSTATUS
VEAPI
RegQueryValueExA(
    IN     HKEY   hKey,
    IN     PCSTR  lpValueName,
    IN     PDWORD lpReserved,
    OUT    PDWORD lpType,
    OUT    PBYTE  lpData,
    IN OUT PDWORD lpcbData
)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (lpData != NULL && lpcbData == NULL)
        return ERROR_INVALID_PARAMETER;

    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    if (!BaseHandle)
        return ERROR_INVALID_HANDLE;

    ANSI_STRING ValNameStr;
    RtlInitAnsiString(&ValNameStr, (PCHAR)(lpValueName ? lpValueName : ""));

    ULONG Type = 0;
    ULONG ResultLen = 0;
    ULONG InputSize = (lpcbData != NULL) ? *lpcbData : 0;

    VEASTATUS Status = VeaQueryValueKey(
        BaseHandle,
        &ValNameStr,
        &Type,
        lpData,
        InputSize,
        &ResultLen
    );

    if (lpType)
        *lpType = Type;

    if (lpcbData)
        *lpcbData = ResultLen;

    /* Di Win32: jika lpData == NULL, query ukuran selalu sukses meski InputSize == 0 */
    if (lpData == NULL && Status == STATUS_BUFFER_TOO_SMALL)
        return ERROR_SUCCESS;

    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegSetValueExA(
    IN HKEY        hKey,
    IN PCSTR       lpValueName,
    IN DWORD       Reserved,
    IN DWORD       dwType,
    IN CONST BYTE *lpData,
    IN DWORD       cbData
)
{
    UNREFERENCED_PARAMETER(Reserved);

    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    if (!BaseHandle)
        return ERROR_INVALID_HANDLE;

    ANSI_STRING ValNameStr;
    RtlInitAnsiString(&ValNameStr, (PCHAR)(lpValueName ? lpValueName : ""));

    VEASTATUS Status = VeaSetValueKey(
        BaseHandle,
        &ValNameStr,
        0,
        dwType,
        (PVOID)lpData,
        cbData
    );

    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegEnumKeyExA(
    IN     HKEY   hKey,
    IN     DWORD  dwIndex,
    OUT    PSTR   lpName,
    IN OUT PDWORD lpcchName,
    IN     PDWORD lpReserved,
    OUT    PSTR   lpClass,
    IN OUT PDWORD lpcchClass,
    OUT    PVOID  lpftLastWriteTime
)
{
    UNREFERENCED_PARAMETER(lpReserved);
    UNREFERENCED_PARAMETER(lpftLastWriteTime);

    if (!lpName || !lpcchName)
        return ERROR_INVALID_PARAMETER;

    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    if (!BaseHandle)
        return ERROR_INVALID_HANDLE;

    ULONG NameLen = 0;
    VEASTATUS Status = VeaEnumerateKey(
        BaseHandle,
        dwIndex,
        lpName,
        *lpcchName,
        &NameLen,
        NULL,
        NULL
    );

    if (VEA_SUCCESS(Status))
        *lpcchName = NameLen;

    if (lpClass && lpcchClass && *lpcchClass > 0)
    {
        lpClass[0] = '\0';
        *lpcchClass = 0;
    }

    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegEnumValueA(
    IN     HKEY   hKey,
    IN     DWORD  dwIndex,
    OUT    PSTR   lpValueName,
    IN OUT PDWORD lpcchValueName,
    IN     PDWORD lpReserved,
    OUT    PDWORD lpType,
    OUT    PBYTE  lpData,
    IN OUT PDWORD lpcbData
)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (!lpValueName || !lpcchValueName)
        return ERROR_INVALID_PARAMETER;

    if (lpData != NULL && lpcbData == NULL)
        return ERROR_INVALID_PARAMETER;

    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    if (!BaseHandle)
        return ERROR_INVALID_HANDLE;

    ULONG NameLen = 0;
    ULONG Type = 0;
    ULONG DataLen = 0;
    ULONG DataCap = (lpcbData != NULL) ? *lpcbData : 0;

    VEASTATUS Status = VeaEnumerateValueKey(
        BaseHandle,
        dwIndex,
        lpValueName,
        *lpcchValueName,
        &NameLen,
        &Type,
        lpData,
        DataCap,
        &DataLen
    );

    if (VEA_SUCCESS(Status))
        *lpcchValueName = NameLen;

    if (lpType)
        *lpType = Type;

    if (lpcbData)
        *lpcbData = DataLen;

    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegCloseKey(
    IN HKEY hKey
)
{
    if (!hKey)
        return ERROR_INVALID_HANDLE;

    /* Pseudo-handle HKLM/HKCU/HKCR/HKU tidak boleh ditutup */
    if (IS_PREDEFINED_HKEY(hKey))
        return ERROR_SUCCESS;

    VEASTATUS Status = STATUS_SUCCESS;
    VeaClose((HANDLE)hKey);
    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegFlushKey(
    IN HKEY hKey
)
{
    HANDLE BaseHandle   = NULL;
    PSTR   DirectPrefix = NULL;
    LSTATUS WinErr = AdvpResolveBaseKey(hKey, &BaseHandle, &DirectPrefix);
    if (WinErr != ERROR_SUCCESS)
        return WinErr;

    if (!BaseHandle)
        return ERROR_INVALID_HANDLE;

    VEASTATUS Status = VeaFlushKey(BaseHandle);
    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegDisablePredefinedCache(VOID)
{
    if (gHkcuRootHandle != NULL)
    {
        VeaClose(gHkcuRootHandle);
        gHkcuRootHandle = NULL;
    }
    return ERROR_SUCCESS;
}

LSTATUS
VEAPI
RegOpenCurrentUser(
    IN  REGSAM samDesired,
    OUT PHKEY  phkResult
)
{
    if (!phkResult)
        return ERROR_INVALID_PARAMETER;

    *phkResult = NULL;

    CHAR UserKeyPath[128];
    if (!AdvpGetCurrentUserRegistryPath(UserKeyPath, sizeof(UserKeyPath), NULL))
    {
        RtlStringCbPrintfA(UserKeyPath, sizeof(UserKeyPath), "/REGISTRY/USER/.DEFAULT");
    }

    ANSI_STRING PathStr;
    OBJECT_ATTRIBUTES ObjAttr;
    RtlInitAnsiString(&PathStr, UserKeyPath);
    InitializeObjectAttributes(&ObjAttr, &PathStr, 0, NULL, NULL);

    HANDLE hUserKey = NULL;
    VEASTATUS Status = VeaOpenVeaKey(&hUserKey, samDesired, &ObjAttr);
    if (!VEA_SUCCESS(Status))
        return AdvpStatusToWin32(Status);

    *phkResult = (HKEY)hUserKey;
    return ERROR_SUCCESS;
}

LSTATUS
VEAPI
RegLoadKeyA(
    IN HKEY  hKey,
    IN PCSTR lpSubKey,
    IN PCSTR lpFile
)
{
    if (!lpSubKey || lpSubKey[0] == '\0' || !lpFile || lpFile[0] == '\0')
        return ERROR_INVALID_PARAMETER;

    PSTR BasePrefix = NULL;
    if (hKey == HKEY_USERS)
        BasePrefix = "/REGISTRY/USER";
    else if (hKey == HKEY_LOCAL_MACHINE)
        BasePrefix = "/REGISTRY/MACHINE";
    else
        return ERROR_INVALID_HANDLE;

    CHAR NormSubKey[128];
    USHORT NormLen = 0;
    if (!AdvpNormalizeSubKey((PSTR)lpSubKey, NormSubKey, sizeof(NormSubKey), &NormLen) || NormLen == 0)
        return ERROR_INVALID_PARAMETER;

    CHAR FullTargetPath[256];
    RtlStringCbPrintfA(FullTargetPath, sizeof(FullTargetPath), "%s/%s", BasePrefix, NormSubKey);

    ANSI_STRING TargetStr, FileStr;
    OBJECT_ATTRIBUTES TargetAttr, FileAttr;
    RtlInitAnsiString(&TargetStr, FullTargetPath);
    RtlInitAnsiString(&FileStr, (PCHAR)lpFile);

    InitializeObjectAttributes(&TargetAttr, &TargetStr, 0, NULL, NULL);
    InitializeObjectAttributes(&FileAttr, &FileStr, 0, NULL, NULL);

    VEASTATUS Status = VzLoadKey(&TargetAttr, &FileAttr);
    return AdvpStatusToWin32(Status);
}

LSTATUS
VEAPI
RegUnLoadKeyA(
    IN HKEY  hKey,
    IN PCSTR lpSubKey
)
{
    if (!lpSubKey || lpSubKey[0] == '\0')
        return ERROR_INVALID_PARAMETER;

    PSTR BasePrefix = NULL;
    if (hKey == HKEY_USERS)
        BasePrefix = "/REGISTRY/USER";
    else if (hKey == HKEY_LOCAL_MACHINE)
        BasePrefix = "/REGISTRY/MACHINE";
    else
        return ERROR_INVALID_HANDLE;

    CHAR NormSubKey[128];
    USHORT NormLen = 0;
    if (!AdvpNormalizeSubKey((PSTR)lpSubKey, NormSubKey, sizeof(NormSubKey), &NormLen) || NormLen == 0)
        return ERROR_INVALID_PARAMETER;

    CHAR FullTargetPath[256];
    RtlStringCbPrintfA(FullTargetPath, sizeof(FullTargetPath), "%s/%s", BasePrefix, NormSubKey);

    ANSI_STRING TargetStr;
    OBJECT_ATTRIBUTES TargetAttr;
    RtlInitAnsiString(&TargetStr, FullTargetPath);
    InitializeObjectAttributes(&TargetAttr, &TargetStr, 0, NULL, NULL);

    VEASTATUS Status = VzUnloadKey(&TargetAttr);
    return AdvpStatusToWin32(Status);
}

/* EOF */