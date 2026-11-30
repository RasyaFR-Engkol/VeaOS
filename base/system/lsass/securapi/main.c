/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "kpcfunc.h"
#include "vz_wrappers.h"
#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define LSA_AUTH_PORT_NAME  "/LsaAuthenticationPort"

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
LsaConnectUntrusted(
    OUT PHANDLE LsaHandle
)
{
    ANSI_STRING PortName;
    SECURITY_QUALITY_OF_SERVICE DynamicQos;

    if (LsaHandle == NULL)
    {
        DPRINT("[SECURAPI] LsaHandle is NULL\n");
        return STATUS_INVALID_PARAMETER;
    }

    *LsaHandle = NULL;
    RtlInitAnsiString(&PortName, LSA_AUTH_PORT_NAME);

    RtlZeroMemory(&DynamicQos, sizeof(DynamicQos));
    DynamicQos.Length = sizeof(DynamicQos);
    DynamicQos.ImpersonationLevel = SecurityIdentification;
    DynamicQos.ContextTrackingMode = SECURITY_DYNAMIC_TRACKING;
    DynamicQos.EffectiveOnly = TRUE;

    return VeaConnectPort(
        LsaHandle,
        &PortName,
        &DynamicQos,
        NULL,
        NULL,
        (KPC_PORT_MODE)0,
        NULL,
        NULL
    );
}

VEASTATUS
VEAPI
LsaLookupAuthenticationPackage(
    IN HANDLE LsaHandle,
    IN PCSTR PackageName,
    OUT PULONG AuthenticationPackage
)
{
    LSA_API_MSG Msg;
    SIZE_T NameLen;
    VEASTATUS Status;

    if (LsaHandle == NULL || PackageName == NULL || AuthenticationPackage == NULL)
    {
        DPRINT("[SECURAPI] LsaHandle or PackageName or AuthenticationPackage is NULL\n");
        return STATUS_INVALID_PARAMETER;
    }

    NameLen = RtlRawStringLength(PackageName);
    if (NameLen >= LSA_MAX_PACKAGE_NAME)
    {
        return STATUS_NAME_TOO_LONG;
    }

    RtlZeroMemory(&Msg, sizeof(LSA_API_MSG));
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.Header.DataLength = sizeof(LSA_API_MSG) - sizeof(KPC_MESSAGE_HEADER);
    Msg.Header.TotalLength = sizeof(LSA_API_MSG);
    Msg.ApiNumber = LsaLookupAuthenticationPackageApi;

    Msg.Data.LookupPackage.PackageNameLength = (ULONG)NameLen;
    RtlCopyMemory(Msg.Data.LookupPackage.PackageName, (PVOID)PackageName, NameLen + 1);

    Status = VeaRequestWaitReplyPort(
        LsaHandle,
        &Msg.Header,
        &Msg.Header
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (!VEA_SUCCESS(Msg.Status))
    {
        return Msg.Status;
    }

    *AuthenticationPackage = Msg.Data.LookupPackage.AuthenticationPackage;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
LsaLogonUser(
    IN HANDLE LsaHandle,
    IN ULONG AuthenticationPackage,
    IN ULONG LogonType,
    IN PVOID AuthenticationInformation,
    IN ULONG AuthenticationInformationLength,
    OUT PHANDLE Token,
    OUT PLUID LogonId,
    OUT PVEASTATUS SubStatus
)
{
    LSA_API_MSG Msg;
    VEASTATUS Status;

    if (LsaHandle == NULL ||
        AuthenticationInformation == NULL ||
        AuthenticationInformationLength > LSA_MAX_AUTH_BUFFER ||
        Token == NULL)
    {
        DPRINT("[SECURAPI] LsaHandle or AuthenticationInformation is NULL\n");
        DPRINT("[SCURAPI] AuthenticationInformationLength: %d\n", AuthenticationInformationLength);
        return STATUS_INVALID_PARAMETER;
    }

    RtlZeroMemory(&Msg, sizeof(LSA_API_MSG));
    Msg.Header.DataLength = sizeof(LSA_API_MSG) - sizeof(KPC_MESSAGE_HEADER);
    Msg.Header.TotalLength = sizeof(LSA_API_MSG);
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.ApiNumber = LsaLogonUserApi;
    Msg.Data.LogonUser.AuthenticationPackage = AuthenticationPackage;
    Msg.Data.LogonUser.LogonType = LogonType;
    Msg.Data.LogonUser.AuthInfoLength = AuthenticationInformationLength;
    RtlCopyMemory(
        Msg.Data.LogonUser.AuthInfo,
        AuthenticationInformation,
        AuthenticationInformationLength
    );

    Status = VeaRequestWaitReplyPort(
        LsaHandle,
        &Msg.Header,
        &Msg.Header
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (SubStatus != NULL)
    {
        *SubStatus = Msg.Data.LogonUser.SubStatus;
    }

    if (!VEA_SUCCESS(Msg.Status))
    {
        return Msg.Status;
    }

    *Token = Msg.Data.LogonUser.TokenHandle;
    if (LogonId != NULL)
    {
        *LogonId = Msg.Data.LogonUser.LogonId;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
LsaDeregisterLogonProcess(
    IN HANDLE LsaHandle
)
{
    LSA_API_MSG Msg;

    if (LsaHandle == NULL)
    {
        DPRINT("[SECURAPI] LsaHandle is NULL\n");
        return STATUS_INVALID_PARAMETER;
    }

    RtlZeroMemory(&Msg, sizeof(LSA_API_MSG));
    Msg.Header.DataLength = sizeof(LSA_API_MSG) - sizeof(KPC_MESSAGE_HEADER);
    Msg.Header.TotalLength = sizeof(LSA_API_MSG);
    Msg.Header.MessageType = KPC_REQUEST;
    Msg.ApiNumber = LsaDeregisterLogonProcessApi;

    VeaRequestWaitReplyPort(LsaHandle, &Msg.Header, &Msg.Header);
    return VzClose(LsaHandle);
}