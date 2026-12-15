/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : folder.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Known folder find
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "usererror.h"
#include <shellapi_priv.h>
#include <vktypes.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file folder.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _CSIDL_FOLDER_ENTRY
{
    INT   Csidl;
    BOOL  IsCommon;
    PCSTR RegValueName;
    PCSTR DefaultPath;
} CSIDL_FOLDER_ENTRY, *PCSIDL_FOLDER_ENTRY;

static CONST CSIDL_FOLDER_ENTRY gFolderTable[] =
{
    /* Per-User Folders (HKCU\Software\VeaOS\CurrentVersion\Explorer\User Shell Folders) */
    { CSIDL_DESKTOP,                 FALSE, "Desktop",        "%USERPROFILE%/Desktop" },
    { CSIDL_DESKTOPDIRECTORY,        FALSE, "Desktop",        "%USERPROFILE%/Desktop" },
    { CSIDL_PERSONAL,                FALSE, "Personal",       "%USERPROFILE%/Documents" },
    { CSIDL_FAVORITES,               FALSE, "Favorites",      "%USERPROFILE%/Favorites" },
    { CSIDL_MYMUSIC,                 FALSE, "My Music",       "%USERPROFILE%/Music" },
    { CSIDL_MYPICTURES,              FALSE, "My Pictures",    "%USERPROFILE%/Pictures" },
    { CSIDL_MYVIDEO,                 FALSE, "My Video",       "%USERPROFILE%/Videos" },
    { CSIDL_STARTMENU,               FALSE, "Start Menu",     "%USERPROFILE%/Start Menu" },
    { CSIDL_PROGRAMS,                FALSE, "Programs",       "%USERPROFILE%/Start Menu/Programs" },
    { CSIDL_STARTUP,                 FALSE, "Startup",        "%USERPROFILE%/Start Menu/Programs/Startup" },
    { CSIDL_RECENT,                  FALSE, "Recent",         "%USERPROFILE%/Recent" },
    { CSIDL_SENDTO,                  FALSE, "SendTo",         "%USERPROFILE%/SendTo" },
    { CSIDL_APPDATA,                 FALSE, "AppData",        "%USERPROFILE%/AppData/Roaming" },
    { CSIDL_LOCAL_APPDATA,           FALSE, "Local AppData",  "%USERPROFILE%/AppData/Local" },
    { CSIDL_PROFILE,                 FALSE, NULL,             "%USERPROFILE%" },

    /* Common / System Folders (HKLM\Software\VeaOS\CurrentVersion\Explorer\User Shell Folders) */
    { CSIDL_COMMON_DESKTOPDIRECTORY, TRUE,  "Common Desktop",   "D1P1:/Users/Public/Desktop" },
    { CSIDL_COMMON_DOCUMENTS,        TRUE,  "Common Documents", "D1P1:/Users/Public/Documents" },
    { CSIDL_COMMON_MUSIC,            TRUE,  "CommonMusic",      "D1P1:/Users/Public/Music" },
    { CSIDL_COMMON_PICTURES,         TRUE,  "CommonPictures",   "D1P1:/Users/Public/Pictures" },
    { CSIDL_COMMON_VIDEO,            TRUE,  "CommonVideo",      "D1P1:/Users/Public/Videos" },
    { CSIDL_COMMON_STARTMENU,        TRUE,  "Common Start Menu","D1P1:/ProgramData/Start Menu" },
    { CSIDL_COMMON_PROGRAMS,         TRUE,  "Common Programs",  "D1P1:/ProgramData/Start Menu/Programs" },
    { CSIDL_COMMON_STARTUP,          TRUE,  "Common Startup",   "D1P1:/ProgramData/Start Menu/Programs/Startup" },
    { CSIDL_COMMON_APPDATA,          TRUE,  "Common AppData",   "D1P1:/ProgramData" },
    { CSIDL_WINDOWS,                 TRUE,  NULL,               "%SYSTEMROOT%" },
    { CSIDL_SYSTEM,                  TRUE,  NULL,               "%SYSTEMROOT%/SystemReserved" },
    { CSIDL_FONTS,                   TRUE,  "Fonts",            "%SYSTEMROOT%/Fonts" },
    { CSIDL_RESOURCES,               TRUE,  NULL,               "%SYSTEMROOT%/Resources" },
    { CSIDL_PROGRAM_FILES,           TRUE,  NULL,               "D1P1:/Program Files" }
};

/* PRIVATE ****************************************************************/

static
PCSIDL_FOLDER_ENTRY
ShpFindFolderEntry(
    IN INT FolderId
)
{
    ULONG Count = sizeof(gFolderTable) / sizeof(gFolderTable[0]);
    for (ULONG i = 0; i < Count; i++)
    {
        if (gFolderTable[i].Csidl == FolderId)
        {
            return &gFolderTable[i];
        }
    }
    return NULL;
}

static
BOOL
ShpQueryRegistryFolder(
    IN  BOOL  IsCommon,
    IN  PCSTR ValueName,
    OUT PSTR  OutRawPath,
    IN  DWORD OutSize
)
{
    if (!ValueName || !OutRawPath || OutSize == 0)
    {
        return FALSE;
    }

    HKEY hRoot = IsCommon ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    HKEY hKey  = NULL;

    LONG Status = RegOpenKeyExA(
        hRoot,
        "Software\\VeaOS\\CurrentVersion\\Explorer\\User Shell Folders",
        0,
        KEY_READ,
        &hKey
    );
    if (Status != ERROR_SUCCESS || !hKey)
    {
        return FALSE;
    }

    DWORD Type = 0;
    DWORD Size = OutSize;
    Status = RegQueryValueExA(
        hKey,
        (PSTR)ValueName,
        NULL,
        &Type,
        (PBYTE)OutRawPath,
        &Size
    );
    RegCloseKey(hKey);

    return (Status == ERROR_SUCCESS &&
            (Type == FILE_KEY_STRING || Type == FILE_KEY_EXPAND_STRING) &&
            OutRawPath[0] != '\0');
}

static
BOOL
ShpCreateDirectoryRecursiveA(
    IN PCSTR FullPath
)
{
    CHAR Temp[MAX_PATH];
    RtlZeroMemory(Temp, sizeof(Temp));
    RtlCopyRawStringN(Temp, (PCHAR)FullPath, sizeof(Temp) - 1);

    /* Lewati prefix drive/volume seperti "D1P1:/" */
    PSTR p = Temp;
    while (*p && *p != ':')
    {
        p++;
    }
    if (*p == ':')
    {
        p++;
        if (*p == '/' || *p == '\\')
        {
            p++;
        }
    }
    else
    {
        p = Temp;
        if (*p == '/' || *p == '\\')
        {
            p++;
        }
    }

    for (; *p != '\0'; p++)
    {
        if (*p == '/' || *p == '\\')
        {
            CHAR Saved = *p;
            *p = '\0';

            DWORD Attr = GetFileAttributesA(Temp);
            if (Attr == INVALID_FILE_ATTRIBUTES)
            {
                if (!CreateDirectoryA(Temp, NULL))
                {
                    return FALSE;
                }
            }

            *p = Saved;
        }
    }

    DWORD FinalAttr = GetFileAttributesA(Temp);
    if (FinalAttr == INVALID_FILE_ATTRIBUTES)
    {
        return CreateDirectoryA(Temp, NULL);
    }

    return (FinalAttr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

/* PUBLIC *****************************************************************/

HRESULT
VEAPI
SHGetFolderPathA(
    IN  HWND   hwndOwner,
    IN  INT    nFolder,
    IN  HANDLE hToken,
    IN  DWORD  dwFlags,
    OUT PSTR   pszPath
)
{
    UNREFERENCED_PARAMETER(hwndOwner);
    UNREFERENCED_PARAMETER(hToken);

    if (!pszPath)
    {
        return E_INVALIDARG;
    }

    pszPath[0] = '\0';

    INT   FolderId = nFolder & ~CSIDL_FLAG_MASK;
    DWORD Flags    = (DWORD)(nFolder & CSIDL_FLAG_MASK);

    PCSIDL_FOLDER_ENTRY Entry = ShpFindFolderEntry(FolderId);
    if (!Entry)
    {
        return E_INVALIDARG;
    }

    CHAR RawPath[MAX_PATH];
    RtlZeroMemory(RawPath, sizeof(RawPath));

    BOOL Found = FALSE;
    if (dwFlags == SHGFP_TYPE_CURRENT && Entry->RegValueName != NULL)
    {
        Found = ShpQueryRegistryFolder(Entry->IsCommon, Entry->RegValueName, RawPath, sizeof(RawPath));
    }

    if (!Found)
    {
        RtlCopyRawStringN(RawPath, (PCHAR)Entry->DefaultPath, sizeof(RawPath) - 1);
    }

    DWORD ExpandedLen = ExpandEnvironmentStringsA(RawPath, pszPath, MAX_PATH);
    if (ExpandedLen == 0 || ExpandedLen > MAX_PATH)
    {
        pszPath[0] = '\0';
        return E_FAIL;
    }

    if (Flags & CSIDL_FLAG_CREATE)
    {
        if (!ShpCreateDirectoryRecursiveA(pszPath))
        {
            return E_FAIL;
        }
    }

    return S_OK;
}

BOOL
VEAPI
SHGetSpecialFolderPathA(
    IN  HWND  hwndOwner,
    OUT PSTR  pszPath,
    IN  INT   csidl,
    IN  BOOL  fCreate
)
{
    INT FolderArg = csidl | (fCreate ? CSIDL_FLAG_CREATE : 0);
    return (SHGetFolderPathA(hwndOwner, FolderArg, NULL, SHGFP_TYPE_CURRENT, pszPath) == S_OK);
}

/* EOF */