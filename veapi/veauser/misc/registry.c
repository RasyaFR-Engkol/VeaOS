/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : registry.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Registry
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file registry.c
 * --------------------------------------------------------------------- */

VEASTATUS
VEAPI
Reg_OpenKey(
    IN  PCSTR       KeyPath,
    IN  ACCESS_MASK DesiredAccess,
    OUT PHANDLE     OutKeyHandle
)
{
    ANSI_STRING PathStr;
    OBJECT_ATTRIBUTES ObjAttr;

    if (!KeyPath || !OutKeyHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *OutKeyHandle = NULL;
    RtlInitAnsiString(&PathStr, KeyPath);
    InitializeObjectAttributes(&ObjAttr, &PathStr, 0, NULL, NULL);

    return VeaOpenVeaKey(OutKeyHandle, DesiredAccess, &ObjAttr);
}

VEASTATUS
VEAPI
Reg_CreateKey(
    IN  PCSTR       KeyPath,
    IN  ACCESS_MASK DesiredAccess,
    OUT PHANDLE     OutKeyHandle,
    OUT PULONG      Disposition OPTIONAL
)
{
    ANSI_STRING PathStr;
    OBJECT_ATTRIBUTES ObjAttr;

    if (!KeyPath || !OutKeyHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *OutKeyHandle = NULL;
    RtlInitAnsiString(&PathStr, KeyPath);
    InitializeObjectAttributes(&ObjAttr, &PathStr, OBJ_CASE_INSENSITIVE, NULL, NULL);

    return VeaCreateKey(
        OutKeyHandle,
        DesiredAccess,
        &ObjAttr,
        0,
        NULL,
        REG_OPTION_NON_VOLATILE,
        Disposition
    );
}

VOID
VEAPI
Reg_CloseKey(
    IN HANDLE KeyHandle
)
{
    if (KeyHandle != NULL)
    {
        ObCloseHandle(KeyHandle, KernelMode);
    }
}

VEASTATUS
VEAPI
Reg_QueryString(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PCHAR  OutBuffer,
    IN  ULONG  BufferSize
)
{
    ANSI_STRING NameStr;
    ULONG Type = 0;
    ULONG ResultLen = 0;
    VEASTATUS Status;

    if (!KeyHandle || !ValueName || !OutBuffer || BufferSize == 0)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlZeroMemory(OutBuffer, BufferSize);
    RtlInitAnsiString(&NameStr, ValueName);

    Status = VeaQueryValueKey(
        KeyHandle,
        &NameStr,
        &Type,
        OutBuffer,
        BufferSize - 1,
        &ResultLen
    );

    if (!VEA_SUCCESS(Status))
    {
        OutBuffer[0] = '\0';
        return Status;
    }

    if (Type != FILE_KEY_STRING && Type != FILE_KEY_EXPAND_STRING)
    {
        OutBuffer[0] = '\0';
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    OutBuffer[BufferSize - 1] = '\0';
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
Reg_QueryDword(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PULONG OutValue
)
{
    ANSI_STRING NameStr;
    ULONG Type = 0;
    ULONG Data = 0;
    ULONG ResultLen = 0;
    VEASTATUS Status;

    if (!KeyHandle || !ValueName || !OutValue)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlInitAnsiString(&NameStr, ValueName);

    Status = VeaQueryValueKey(
        KeyHandle,
        &NameStr,
        &Type,
        &Data,
        sizeof(ULONG),
        &ResultLen
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (Type != FILE_KEY_DWORD || ResultLen < sizeof(ULONG))
    {
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    *OutValue = Data;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
Reg_SetString(
    IN HANDLE  KeyHandle,
    IN PCSTR   ValueName,
    IN PCSTR   StringData,
    IN BOOLEAN FlushNow
)
{
    ANSI_STRING NameStr;
    ULONG Len = 0;
    VEASTATUS Status;

    if (!KeyHandle || !ValueName)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!StringData)
    {
        StringData = "";
    }

    while (StringData[Len] != '\0')
    {
        Len++;
    }

    RtlInitAnsiString(&NameStr, ValueName);

    Status = VeaSetValueKey(
        KeyHandle,
        &NameStr,
        0,
        FILE_KEY_STRING,
        (PVOID)StringData,
        Len + 1
    );

    if (VEA_SUCCESS(Status) && FlushNow)
    {
        VeaFlushKey(KeyHandle);
    }

    return Status;
}

VEASTATUS
VEAPI
Reg_SetDword(
    IN HANDLE  KeyHandle,
    IN PCSTR   ValueName,
    IN ULONG   ValueData,
    IN BOOLEAN FlushNow
)
{
    ANSI_STRING NameStr;
    VEASTATUS Status;

    if (!KeyHandle || !ValueName)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlInitAnsiString(&NameStr, ValueName);

    Status = VeaSetValueKey(
        KeyHandle,
        &NameStr,
        0,
        FILE_KEY_DWORD,
        &ValueData,
        sizeof(ULONG)
    );

    if (VEA_SUCCESS(Status) && FlushNow)
    {
        VeaFlushKey(KeyHandle);
    }

    return Status;
}

VEASTATUS
VEAPI
Reg_DeleteValue(
    IN HANDLE KeyHandle,
    IN PCSTR  ValueName
)
{
    UNREFERENCED_PARAMETER(KeyHandle);
    UNREFERENCED_PARAMETER(ValueName);

    return STATUS_NOT_IMPLEMENTED;
}

/* EOF */