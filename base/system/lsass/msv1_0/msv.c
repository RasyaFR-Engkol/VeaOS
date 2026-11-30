/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : msv.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file msv.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

extern PVEA_SID LsapEveryoneSid;
extern PVEA_SID LsapAdministratorsSid;
extern PVEA_SID LsapUsersSid;

static ULONG MsvpPackageId = 0;
static PVOID MsvpDispatchTable = NULL;
static ULONG MsvpNextLogonLuid = 0x00001000;

VEASTATUS VEAPI SampVerifyUserCredentials(
    IN PCSTR UserName,
    IN PCSTR Password,
    OUT PVEA_SID UserSid,
    OUT PBOOLEAN IsAdmin,
    OUT PVEASTATUS SubStatus
);

/* PRIVATE ****************************************************************/

static
VEASTATUS
MsvpBuildTokenInformation(
    IN PCSTR AccountName,
    IN PCSTR AuthorityName,
    IN PVEA_SID UserSid,
    IN BOOLEAN IsAdmin,
    OUT PLSA_TOKEN_INFORMATION_V1 *OutTokenInfo
)
{
    PLSA_TOKEN_INFORMATION_V1 TokenInfo;
    PTOKEN_GROUPS Groups;
    PVEA_SID StoredUserSid;
    ULONG GroupCount = IsAdmin ? 3 : 2;
    SIZE_T GroupsSize;

    //
    // Allocate main block of LSA_TOKEN_INFORMATION_V1
    //

    TokenInfo = (PLSA_TOKEN_INFORMATION_V1)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(LSA_TOKEN_INFORMATION_V1)
    );
    if (TokenInfo == NULL)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    //
    // Copy UserSid to heap so it's still alive even tho the stack frame finished
    //

    StoredUserSid = (PVEA_SID)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(VEA_SID)
    );
    if (StoredUserSid == NULL)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, TokenInfo);
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlCopyMemory(StoredUserSid, UserSid, sizeof(VEA_SID));

    //
    // make TOKEN_GROUPS (Everyone, Users, and Administrator if admin)
    //

    GroupsSize = sizeof(TOKEN_GROUPS) + (GroupCount * sizeof(SID_AND_ATTRIBUTES));
    Groups = (PTOKEN_GROUPS)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        GroupsSize
    );
    if (Groups == NULL)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, StoredUserSid);
        RtlFreeHeap(RtlGetProcessHeap(), 0, TokenInfo);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Groups->GroupCount = GroupCount;

    Groups->Groups[0].Sid = LsapEveryoneSid;
    Groups->Groups[0].Attributes = SF_GROUP_MANDATORY | SF_GROUP_ENABLED_BY_DEFAULT | SF_GROUP_ENABLED;

    Groups->Groups[1].Sid = LsapUsersSid;
    Groups->Groups[1].Attributes = SF_GROUP_MANDATORY | SF_GROUP_ENABLED_BY_DEFAULT | SF_GROUP_ENABLED;

    if (IsAdmin)
    {
        Groups->Groups[2].Sid = LsapAdministratorsSid;
        Groups->Groups[2].Attributes = SF_GROUP_MANDATORY | SF_GROUP_ENABLED_BY_DEFAULT | SF_GROUP_ENABLED | SF_GROUP_OWNER;
    }

    //
    // Fill out account credential
    //

    TokenInfo->ExpirationTime.QuadPart = 0x7FFFFFFFFFFFFFFFLL;
    TokenInfo->User.User.Sid = StoredUserSid;
    TokenInfo->User.User.Attributes = 0;

    TokenInfo->Groups = Groups;
    TokenInfo->PrimaryGroup.PrimaryGroup = LsapUsersSid;
    TokenInfo->Owner.Owner = IsAdmin ? LsapAdministratorsSid : StoredUserSid;
    TokenInfo->Privileges = NULL;
    TokenInfo->DefaultDacl.DefaultDacl = NULL;

    RtlCopyRawStringN(TokenInfo->AccountName, AccountName, MSV1_0_MAX_NAME_LENGTH - 1);
    RtlCopyRawStringN(TokenInfo->AuthorityName, AuthorityName, MSV1_0_MAX_NAME_LENGTH - 1);

    *OutTokenInfo = TokenInfo;
    return STATUS_SUCCESS;
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
LsaApInitializePackage(
    IN ULONG AuthenticationPackageId,
    IN PVOID LsaDispatchTable,
    OUT PCHAR *AuthenticationPackageName
)
{
    MsvpPackageId = AuthenticationPackageId;
    MsvpDispatchTable = LsaDispatchTable;

    if (AuthenticationPackageName != NULL)
    {
        *AuthenticationPackageName = MSV1_0_PACKAGE_NAME;
    }

    KdPrintf("[MSV1_0] Initialized package '%s' (ID=%u)\n",
             MSV1_0_PACKAGE_NAME, MsvpPackageId);

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
LsaApLogonUser(
    IN PCLIENT_ID ClientId,
    IN PVOID AuthenticationInformation,
    IN ULONG AuthenticationInformationLength,
    OUT PVOID *ProfileBuffer,
    OUT PULONG ProfileBufferLength,
    OUT PLUID LogonId,
    OUT PLSA_TOKEN_INFORMATION_V1 *TokenInformation,
    OUT PVEASTATUS SubStatus
)
{
    PMSV1_0_INTERACTIVE_LOGON LogonInfo;
    VEA_SID UserSid;
    BOOLEAN IsAdmin = FALSE;
    VEASTATUS Status;

    UNREFERENCED_PARAMETER(ClientId);

    if (SubStatus != NULL)
    {
        *SubStatus = STATUS_SUCCESS;
    }

    if (AuthenticationInformation == NULL ||
        AuthenticationInformationLength < sizeof(MSV1_0_INTERACTIVE_LOGON) ||
        LogonId == NULL ||
        TokenInformation == NULL)
    {
        DPRINT("[MSV] Something is NULL or length less\n");
        return STATUS_INVALID_PARAMETER;
    }

    LogonInfo = (PMSV1_0_INTERACTIVE_LOGON)AuthenticationInformation;
    if (LogonInfo->MessageType != MsV1_0InteractiveLogon)
    {
        DPRINT("[MSV] LogonInfo->MessageType is MISMATCH: %d\n", LogonInfo->MessageType);
        return STATUS_INVALID_PARAMETER;
    }

    // Pastikan string selalu null-terminated
    LogonInfo->LogonDomainName[MSV1_0_MAX_NAME_LENGTH - 1] = '\0';
    LogonInfo->UserName[MSV1_0_MAX_NAME_LENGTH - 1] = '\0';
    LogonInfo->Password[MSV1_0_MAX_PASSWORD_LENGTH - 1] = '\0';

    KdPrintf("[MSV1_0] Authenticating user '%s'...\n", LogonInfo->UserName);

    //
    // 1. Verifikasi user & password ke SAM Server (samsrv.so)
    //
    RtlZeroMemory(&UserSid, sizeof(VEA_SID));
    Status = SampVerifyUserCredentials(
        LogonInfo->UserName,
        LogonInfo->Password,
        &UserSid,
        &IsAdmin,
        SubStatus
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[MSV1_0] Authentication failed for '%s' (Status=0x%08X)\n",
                 LogonInfo->UserName, Status);
        return Status;
    }

    //
    // 2. Generate LUID sesi baru (bisa diganti VeaAllocateLocallyUniqueId jika tersedia)
    //
    LogonId->LowPart = MsvpNextLogonLuid++;
    LogonId->HighPart = 0;

    //
    // 3. Susun struktur token info untuk dicetak lsasrv lewat VeaCreateToken
    //
    Status = MsvpBuildTokenInformation(
        LogonInfo->UserName,
        (LogonInfo->LogonDomainName[0] != '\0') ? LogonInfo->LogonDomainName : "VEATHORITAS",
        &UserSid,
        IsAdmin,
        TokenInformation
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (ProfileBuffer != NULL) *ProfileBuffer = NULL;
    if (ProfileBufferLength != NULL) *ProfileBufferLength = 0;

    KdPrintf("[MSV1_0] User '%s' authenticated (LogonId=0x%X, Admin=%u)\n",
             LogonInfo->UserName, LogonId->LowPart, IsAdmin);

    return STATUS_SUCCESS;
}

/* EOF */