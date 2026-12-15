/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : shortcut.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VS Shortcut Handling
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <shellapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file shortcut.c
 * --------------------------------------------------------------------- */

/* PUBLIC *****************************************************************/

BOOL
VEAPI
ShIsShortcutFileA(
    IN PCSTR pszFileName
)
{
    if (!pszFileName)
    {
        return FALSE;
    }

    ULONG Len = RtlRawStringLength((PCHAR)pszFileName);
    if (Len < 3)
    {
        return FALSE;
    }

    PCSTR Ext = pszFileName + (Len - 3);
    return (Ext[0] == '.' &&
           (Ext[1] == 'v' || Ext[1] == 'V') &&
           (Ext[2] == 's' || Ext[2] == 'S'));
}

BOOL
VEAPI
ShLoadShortcutA(
    IN  PCSTR              pszVsPath,
    OUT PVEA_SHORTCUT_INFO pInfo
)
{
    if (!pszVsPath || !pInfo)
    {
        return FALSE;
    }

    RtlZeroMemory(pInfo, sizeof(VEA_SHORTCUT_INFO));

    HANDLE hFile = CreateFileA(
        (PSTR)pszVsPath,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return FALSE;
    }

    VEA_SHORTCUT Sc;
    DWORD BytesRead = 0;
    RtlZeroMemory(&Sc, sizeof(Sc));

    if (!ReadFile(hFile, &Sc, sizeof(VEA_SHORTCUT), &BytesRead, NULL) ||
        BytesRead < sizeof(VEA_SHORTCUT))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    if (Sc.Magic != VEA_SHORTCUT_MAGIC || Sc.HeaderSize < sizeof(VEA_SHORTCUT))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    pInfo->Subsystem   = Sc.Subsystem;
    pInfo->ShowCommand = Sc.ShowCommand ? Sc.ShowCommand : SW_SHOWNORMAL;
    pInfo->Flags       = Sc.Flags;

    RtlCopyRawStringN(pInfo->DisplayName, Sc.DisplayName, sizeof(pInfo->DisplayName) - 1);
    RtlCopyRawStringN(pInfo->TargetPath,  Sc.TargetPath,  sizeof(pInfo->TargetPath) - 1);
    RtlCopyRawStringN(pInfo->WorkingDir,  Sc.WorkingDir,  sizeof(pInfo->WorkingDir) - 1);
    RtlCopyRawStringN(pInfo->Arguments,   Sc.Arguments,   sizeof(pInfo->Arguments) - 1);

    /* Parse blok ekstensi opsional (ikon custom, dll.) */
    if (Sc.ExtensionOffset >= sizeof(VEA_SHORTCUT) && Sc.ExtensionCount > 0)
    {
        SetFilePointer(hFile, (LONG)Sc.ExtensionOffset, NULL, FILE_BEGIN);
        for (ULONG i = 0; i < Sc.ExtensionCount; i++)
        {
            VS_EXTENSION ExtHdr;
            if (!ReadFile(hFile, &ExtHdr, sizeof(ExtHdr), &BytesRead, NULL) ||
                BytesRead < sizeof(ExtHdr) || ExtHdr.Size < sizeof(ExtHdr))
            {
                break;
            }

            if (ExtHdr.Tag == VS_EXT_TAG_ICON && ExtHdr.Size >= sizeof(VS_EXT_ICON_DATA))
            {
                VS_EXT_ICON_DATA IconExt;
                ULONG PayloadSize = sizeof(VS_EXT_ICON_DATA) - sizeof(VS_EXTENSION);
                if (ReadFile(hFile, &IconExt.IconIndex, PayloadSize, &BytesRead, NULL) &&
                    BytesRead == PayloadSize)
                {
                    pInfo->CustomIconIndex = IconExt.IconIndex;
                    RtlCopyRawStringN(pInfo->CustomIconPath, IconExt.IconPath, MAX_PATH - 1);
                }
            }
            else
            {
                LONG Skip = (LONG)(ExtHdr.Size - sizeof(VS_EXTENSION));
                if (Skip > 0)
                {
                    SetFilePointer(hFile, Skip, NULL, FILE_CURRENT);
                }
            }
        }
    }

    CloseHandle(hFile);

    /* Resolve Ikon: CustomIconPath -> ExtractIcon dari TargetPath -> IDI_APPLICATION */
    if (pInfo->CustomIconPath[0] != '\0')
    {
        pInfo->hIcon = (HICON)LoadImageA(
            NULL,
            pInfo->CustomIconPath,
            IMAGE_ICON,
            0,
            0,
            LR_LOADFROMFILE
        );
    }

    if (pInfo->hIcon == NULL && pInfo->TargetPath[0] != '\0')
    {
        pInfo->hIcon = ExtractIconA(
            GetModuleHandleA(NULL),
            pInfo->TargetPath,
            (UINT)pInfo->CustomIconIndex
        );
    }

    if (pInfo->hIcon == NULL)
    {
        pInfo->hIcon = LoadIconA(NULL, IDI_APPLICATION);
    }

    return TRUE;
}

BOOL
VEAPI
ShSaveShortcutA(
    IN PCSTR                    pszVsPath,
    IN CONST VEA_SHORTCUT_INFO *pInfo
)
{
    if (!pszVsPath || !pInfo || pInfo->TargetPath[0] == '\0')
    {
        return FALSE;
    }

    VEA_SHORTCUT Sc;
    RtlZeroMemory(&Sc, sizeof(Sc));

    Sc.Magic       = VEA_SHORTCUT_MAGIC;
    Sc.Version     = VEA_SHORTCUT_VERSION_1;
    Sc.HeaderSize  = sizeof(VEA_SHORTCUT);
    Sc.Subsystem   = pInfo->Subsystem;
    Sc.ShowCommand = pInfo->ShowCommand ? pInfo->ShowCommand : SW_SHOWNORMAL;
    Sc.Flags       = pInfo->Flags;

    RtlCopyRawStringN(Sc.DisplayName, (PCHAR)pInfo->DisplayName, sizeof(Sc.DisplayName) - 1);
    RtlCopyRawStringN(Sc.TargetPath,  (PCHAR)pInfo->TargetPath,  sizeof(Sc.TargetPath) - 1);
    RtlCopyRawStringN(Sc.WorkingDir,  (PCHAR)pInfo->WorkingDir,  sizeof(Sc.WorkingDir) - 1);
    RtlCopyRawStringN(Sc.Arguments,   (PCHAR)pInfo->Arguments,   sizeof(Sc.Arguments) - 1);

    BOOL HasIconExt = (pInfo->CustomIconPath[0] != '\0' || pInfo->CustomIconIndex != 0);
    if (HasIconExt)
    {
        Sc.ExtensionOffset = sizeof(VEA_SHORTCUT);
        Sc.ExtensionCount  = 1;
    }

    HANDLE hFile = CreateFileA(
        (PSTR)pszVsPath,
        VEA_GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return FALSE;
    }

    DWORD BytesWritten = 0;
    BOOL Ok = WriteFile(hFile, &Sc, sizeof(VEA_SHORTCUT), &BytesWritten, NULL) &&
              (BytesWritten == sizeof(VEA_SHORTCUT));

    if (Ok && HasIconExt)
    {
        VS_EXT_ICON_DATA IconExt;
        RtlZeroMemory(&IconExt, sizeof(IconExt));
        IconExt.Header.Tag   = VS_EXT_TAG_ICON;
        IconExt.Header.Flags = 0;
        IconExt.Header.Size  = sizeof(VS_EXT_ICON_DATA);
        IconExt.IconIndex    = pInfo->CustomIconIndex;
        RtlCopyRawStringN(IconExt.IconPath, (PCHAR)pInfo->CustomIconPath, MAX_PATH - 1);

        Ok = WriteFile(hFile, &IconExt, sizeof(VS_EXT_ICON_DATA), &BytesWritten, NULL) &&
             (BytesWritten == sizeof(VS_EXT_ICON_DATA));
    }

    CloseHandle(hFile);
    return Ok;
}

VOID
VEAPI
ShFreeShortcut(
    IN OUT PVEA_SHORTCUT_INFO pInfo
)
{
    if (!pInfo)
    {
        return;
    }

    if (pInfo->hIcon != NULL)
    {
        DestroyIcon(pInfo->hIcon);
        pInfo->hIcon = NULL;
    }
}
 
/* EOF */