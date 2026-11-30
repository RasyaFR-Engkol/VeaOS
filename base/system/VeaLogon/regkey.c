/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : regkey.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : REGKEY Wrapper
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "../VeaLogonScr/logon.h"

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file regkey.c
 * --------------------------------------------------------------------- */

VEASTATUS
LogonOpenRegKey(
    OUT PHANDLE KeyHandle,
    IN  PCSTR   KeyPath
)
{
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING PathStr;

    RtlInitAnsiString(&PathStr, (PCHAR)KeyPath);
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    ObjAttr.ObjectName = &PathStr;

    return VeaOpenVeaKey(KeyHandle, KEY_READ, &ObjAttr);
}

BOOLEAN
LogonQueryRegString(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PCHAR  OutBuffer,
    IN  ULONG  BufferSize,
    IN  PCSTR  DefaultValue
)
{
    ANSI_STRING ValName;
    ULONG Type = 0;
    ULONG ResultLen = 0;
    VEASTATUS Status;

    if (OutBuffer == NULL || BufferSize == 0)
    {
        return FALSE;
    }

    RtlZeroMemory(OutBuffer, BufferSize);
    RtlInitAnsiString(&ValName, (PCHAR)ValueName);

    Status = VeaQueryValueKey(
        KeyHandle,
        &ValName,
        &Type,
        OutBuffer,
        BufferSize - 1,
        &ResultLen
    );

    if (VEA_SUCCESS(Status) && ResultLen > 0 && OutBuffer[0] != '\0')
    {
        OutBuffer[BufferSize - 1] = '\0';
        return TRUE;
    }

    if (DefaultValue != NULL)
    {
        RtlCopyRawStringN(OutBuffer, DefaultValue, BufferSize - 1);
    }

    return FALSE;
}

ULONG
LogonQueryRegDword(
    IN HANDLE KeyHandle,
    IN PCSTR  ValueName,
    IN ULONG  DefaultValue
)
{
    ANSI_STRING ValName;
    ULONG Type = 0;
    ULONG Data = 0;
    ULONG ResultLen = 0;
    VEASTATUS Status;

    RtlInitAnsiString(&ValName, (PCHAR)ValueName);

    Status = VeaQueryValueKey(
        KeyHandle,
        &ValName,
        &Type,
        &Data,
        sizeof(ULONG),
        &ResultLen
    );

    if (VEA_SUCCESS(Status) && ResultLen == sizeof(ULONG))
    {
        return Data;
    }

    return DefaultValue;
}

/* EOF */