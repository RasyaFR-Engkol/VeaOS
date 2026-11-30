/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : lsa.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file lsa.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static VEA_SID LsapEveryoneSidBuffer;
static VEA_SID LsapLocalSystemSidBuffer;
static VEA_SID LsapAdministratorsSidBuffer;
static VEA_SID LsapUsersSidBuffer;

PVEA_SID LsapEveryoneSid       = &LsapEveryoneSidBuffer;
PVEA_SID LsapLocalSystemSid    = &LsapLocalSystemSidBuffer;
PVEA_SID LsapAdministratorsSid = &LsapAdministratorsSidBuffer;
PVEA_SID LsapUsersSid          = &LsapUsersSidBuffer;

RTL_CRITICAL_SECTION LsapCriticalSection;
LIST_ENTRY LsapLogonSessionList;
LIST_ENTRY LsapAuthPackageList;
static ULONG LsapNextPackageId = 1;

#define SYSTEM_LUID_LOW     0x000003E7
#define SYSTEM_LUID_HIGH    0

/* PRIVATE ****************************************************************/

static
VEASTATUS
LsapInitSids(VOID)
{
    VEASTATUS Status;

    //
    // Initialize every well known SID
    //

    Status = RtlInitializeSid(
        LsapEveryoneSid,
        SECURITY_WORLD_SID_AUTHORITY,
        SECURITY_WORLD_RID,
        0
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = RtlInitializeSid(
        LsapLocalSystemSid,
        SECURITY_NT_AUTHORITY,
        SECURITY_LOCAL_SYSTEM_RID,
        0
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = RtlInitializeSid(
        LsapAdministratorsSid,
        SECURITY_NT_AUTHORITY,
        SECURITY_BUILTIN_DOMAIN_RID,
        DOMAIN_ALIAS_RID_ADMINS
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = RtlInitializeSid(
        LsapUsersSid,
        SECURITY_NT_AUTHORITY,
        SECURITY_BUILTIN_DOMAIN_RID,
        DOMAIN_ALIAS_RID_USERS
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    return STATUS_SUCCESS;
}

static
VEASTATUS
LsapLoadAuthPackage(
    IN PCHAR ModuleName
)
{
    PLSAP_AUTH_PACKAGE Package;
    HMODULE ModuleHandle;
    PLSA_AP_INITIALIZE_PACKAGE InitProc;
    PLSA_AP_LOGON_USER LogonProc;
    PCHAR PackageName = NULL;
    VEASTATUS Status;

    ModuleHandle = LoadLibraryA(ModuleName);
    if (ModuleHandle == NULL)
    {
        KdPrintf("[LSASRV] Failed to load auth package module: %s\n", ModuleName);
        return STATUS_DLL_NOT_FOUND;
    }

    InitProc = (PLSA_AP_INITIALIZE_PACKAGE)GetProcAddress(
        ModuleHandle, 
        "LsaApInitializePackage"
    );

    LogonProc = (PLSA_AP_LOGON_USER)GetProcAddress(
        ModuleHandle,
        "LsaApLogonUser"
    );

    if (InitProc == NULL || LogonProc == NULL)
    {
        KdPrintf("[LSASRV] Missing required exports in %s\n", ModuleName);
        return STATUS_ENTRYPOINT_NOT_FOUND;
    }

    Package = (PLSAP_AUTH_PACKAGE)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(LSAP_AUTH_PACKAGE)
    );
    if (Package == NULL)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Package->PackageId = LsapNextPackageId++;
    Package->ModuleHandle = ModuleHandle;
    Package->InitializePackage = InitProc;
    Package->LogonUser = LogonProc;

    //
    // MSV1_0 Package is ready now. We can call them, and even use them.
    // Initialize them for now
    //

    Status = Package->InitializePackage(
        Package->PackageId,
        NULL, /* TODO: Isi dispatch table helper lsasrv jika dibutuhkan */
        &PackageName
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] LsaApInitializePackage failed for %s (0x%08X)\n",
                 ModuleName, Status);
        RtlFreeHeap(RtlGetProcessHeap(), 0, Package);
        return Status;
    }

    RtlInitAnsiString(&Package->Name, PackageName ? PackageName : ModuleName);

    RtlEnterCriticalSection(&LsapCriticalSection);
    InsertTailList(&LsapAuthPackageList, &Package->Entry);
    RtlLeaveCriticalSection(&LsapCriticalSection);

    KdPrintf("[LSASRV] Loaded auth package '%s' (ID=%u)\n",
             Package->Name.Buffer, Package->PackageId);

    return STATUS_SUCCESS;
}

VEASTATUS
WINAPI
LsapCreateLogonSession(
    IN PLUID LogonId,
    IN ULONG LogonType,
    IN PCHAR AccountName,
    IN PCHAR AuthorityName,
    IN PVEA_SID UserSid
)
{
    PLSAP_LOGON_SESSION Session;

    Session = (PLSAP_LOGON_SESSION)RtlAllocateHeap(
        RtlGetProcessHeap(),
        HEAP_ZERO_MEMORY,
        sizeof(LSAP_LOGON_SESSION)
    );
    if (Session == NULL)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Session->LogonId = *LogonId;
    Session->LogonType = LogonType;
    Session->ReferenceCount = 1;
    Session->UserSid = UserSid;
    RtlInitAnsiString(&Session->AccountName, AccountName);
    RtlInitAnsiString(&Session->AuthorityName, AuthorityName);

    RtlEnterCriticalSection(&LsapCriticalSection);
    InsertTailList(&LsapLogonSessionList, &Session->Entry);
    RtlLeaveCriticalSection(&LsapCriticalSection);

    return STATUS_SUCCESS;
}

/* PUBLIC *****************************************************************/

VEASTATUS
WINAPI
LsapInitLsa(VOID)
{
    VEASTATUS Status;
    LUID SystemLuid = { SYSTEM_LUID_LOW, SYSTEM_LUID_HIGH };

    //
    // Initialize Critical Section and Head Linked List
    //

    RtlInitializeCriticalSection(&LsapCriticalSection);
    InitializeListHead(&LsapLogonSessionList);
    InitializeListHead(&LsapAuthPackageList);

    //
    // Initialize well known SIDS
    //

    Status = LsapInitSids();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] LsapInitSids failed (0x%08X)\n", Status);
        return Status;
    }

    //
    // Register builtin session LocalSystem (LUID 0x3E7)
    //

    Status = LsapCreateLogonSession(
        &SystemLuid,
        0,
        "SYSTEM",
        "VEATHORITAS",
        NULL /* TODO: Fill this with LsapLocalSystemSid */
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] Failed to register SYSTEM logon session (0x%08X)\n", Status);
        return Status;
    }

    //
    // Load MSV1_0 Authentication package
    //

    Status = LsapLoadAuthPackage("msv1_0.so");
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] Failed to load msv1_0.so (0x%08X)\n", Status);
        return Status;
    }

    //
    // Create LPC Port
    //

    Status = LsapStartAuthPort();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] Failed to start auth port (0x%08X)\n", Status);
        return Status;
    }

    OBJECT_ATTRIBUTES EvtAttr;
    ANSI_STRING EvtName;
    HANDLE hInitEvent = NULL;

    RtlInitAnsiString(&EvtName, "/LsaAuthenticationInitialized");
    RtlZeroMemory(&EvtAttr, sizeof(OBJECT_ATTRIBUTES));
    EvtAttr.ObjectName = &EvtName;

    if (VEA_SUCCESS(VeaOpenEvent(&hInitEvent, EVENT_MODIFY_STATE, &EvtAttr)))
    {
        VeaSetEvent(hInitEvent, NULL);
        VeaClose(hInitEvent);
    }

    KdPrintf("[LSASRV] LSA initialization stage complete.\n");
    return STATUS_SUCCESS;
}