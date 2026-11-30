/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : lsaport.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : LSA Port
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "kpcfunc.h"
#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file lsaport.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

HANDLE LsapAuthPortHandle = NULL;

/* PRIVATE ****************************************************************/

static
VEASTATUS
LsapHandleLookupPackage(IN OUT PLSA_API_MSG Msg)
{
    PLIST_ENTRY Entry;
    PLSAP_AUTH_PACKAGE Package;

    //
    // Prevent buffer overflow
    //

    Msg->Data.LookupPackage.PackageName[LSA_MAX_PACKAGE_NAME - 1] = '\0';

    RtlEnterCriticalSection(&LsapCriticalSection);

    for (Entry = LsapAuthPackageList.Flink;
         Entry != &LsapAuthPackageList;
         Entry = Entry->Flink)
    {
        Package = CONTAINING_RECORD(Entry, LSAP_AUTH_PACKAGE, Entry);
        if (RtlRawStringCompare(Package->Name.Buffer, Msg->Data.LookupPackage.PackageName) == 0)
        {
            Msg->Data.LookupPackage.AuthenticationPackage = Package->PackageId;
            RtlLeaveCriticalSection(&LsapCriticalSection);
            return STATUS_SUCCESS;
        }
    }

    RtlLeaveCriticalSection(&LsapCriticalSection);
    return STATUS_NO_SUCH_PACKAGE;
}

static
VEASTATUS
LsapHandleLogonUser(
    IN OUT PLSA_API_MSG Msg
)
{
    PLIST_ENTRY Entry;
    PLSAP_AUTH_PACKAGE TargetPackage = NULL;
    PLSA_TOKEN_INFORMATION_V1 TokenInfo = NULL;
    LUID NewLogonId = { 0, 0 };
    VEASTATUS SubStatus = STATUS_SUCCESS;
    VEASTATUS Status;
    HANDLE LocalTokenHandle = NULL;
    HANDLE ClientProcessHandle = NULL;
    HANDLE RemoteTokenHandle = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    TOKEN_SOURCE TokenSource;

    //
    // 1. Cari Authentication Package berdasarkan PackageId
    //
    RtlEnterCriticalSection(&LsapCriticalSection);
    for (Entry = LsapAuthPackageList.Flink;
         Entry != &LsapAuthPackageList;
         Entry = Entry->Flink)
    {
        PLSAP_AUTH_PACKAGE Pkg = CONTAINING_RECORD(Entry, LSAP_AUTH_PACKAGE, Entry);
        if (Pkg->PackageId == Msg->Data.LogonUser.AuthenticationPackage)
        {
            TargetPackage = Pkg;
            break;
        }
    }
    RtlLeaveCriticalSection(&LsapCriticalSection);

    if (TargetPackage == NULL)
    {
        return STATUS_NO_SUCH_PACKAGE;
    }

    //
    // 2. Panggil msv1_0.so -> LsaApLogonUser()
    //
    Status = TargetPackage->LogonUser(
        &Msg->Header.ClientId,
        Msg->Data.LogonUser.AuthInfo,
        Msg->Data.LogonUser.AuthInfoLength,
        NULL,
        NULL,
        &NewLogonId,
        &TokenInfo,
        &SubStatus
    );

    Msg->Data.LogonUser.SubStatus = SubStatus;
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    //
    // 3. Catat sesi baru ke LsapLogonSessionList
    //
    Status = LsapCreateLogonSession(
        &NewLogonId,
        Msg->Data.LogonUser.LogonType,
        TokenInfo->AccountName,
        TokenInfo->AuthorityName,
        TokenInfo->User.User.Sid
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    //
    // 4. Cetak Primary Access Token lewat syscall VeaCreateToken()
    //
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    RtlZeroMemory(&TokenSource, sizeof(TOKEN_SOURCE));
    RtlCopyMemory(TokenSource.SourceName, "User32  ", 8);
    TokenSource.SourceIdentifier = NewLogonId;

    Status = VeaCreateToken(
        &LocalTokenHandle,
        TOKEN_ALL_ACCESS,
        &ObjAttr,
        TokenPrimary,
        &NewLogonId,
        &TokenInfo->ExpirationTime,
        &TokenInfo->User,
        TokenInfo->Groups,
        TokenInfo->Privileges,
        &TokenInfo->Owner,
        &TokenInfo->PrimaryGroup,
        &TokenInfo->DefaultDacl,
        &TokenSource
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] VeaCreateToken failed (0x%08X)\n", Status);
        return Status;
    }

    //
    // 5. Duplikat handle token ke proses client (VeaLogonScr.elf)
    //
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    Status = VeaOpenProcess(
        &ClientProcessHandle,
        PROCESS_DUP_HANDLE,
        &ObjAttr,
        &Msg->Header.ClientId
    );
    if (VEA_SUCCESS(Status))
    {
        Status = VeaDuplicateObject(
            NtCurrentProcess(),
            LocalTokenHandle,
            ClientProcessHandle,
            &RemoteTokenHandle,
            0,
            0,
            DUPLICATE_SAME_ACCESS | DUPLICATE_CLOSE_SOURCE
        );
        VeaClose(ClientProcessHandle);
    }
    else
    {
        VeaClose(LocalTokenHandle);
        return Status;
    }

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    //
    // 6. Bersihkan alokasi sementara TokenInfo (UserSid tetap hidup di LogonSession)
    //
    if (TokenInfo->Groups != NULL)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, TokenInfo->Groups);
    }
    RtlFreeHeap(RtlGetProcessHeap(), 0, TokenInfo);

    Msg->Data.LogonUser.LogonId = NewLogonId;
    Msg->Data.LogonUser.TokenHandle = RemoteTokenHandle;

    return STATUS_SUCCESS;
}

VOID
WINAPI
LsapDispatchApi(
    IN OUT PKPC_MESSAGE_HEADER Header
)
{
    PLSA_API_MSG Msg = (PLSA_API_MSG)Header;

    switch (Msg->ApiNumber)
    {
        case LsaLookupAuthenticationPackageApi:
        {
            Msg->Status = LsapHandleLookupPackage(Msg);
            break;
        }

        case LsaLogonUserApi:
        {
            Msg->Status = LsapHandleLogonUser(Msg);
            break;
        }

        case LsaDeregisterLogonProcessApi:
        {
            Msg->Status = STATUS_SUCCESS;
            break;
        }

        default:
        {
            KdPrintf("[LSASRV] Unknown LSA API: %u\n", Msg->ApiNumber);
            Msg->Status = STATUS_INVALID_PARAMETER;
            break;
        }
    }

    //
    // Update ukuran reply sebelum dikembalikan lewat VeaReplyWaitReceivePort
    //
    Msg->Header.DataLength = sizeof(LSA_API_MSG) - sizeof(KPC_MESSAGE_HEADER);
    Msg->Header.TotalLength = sizeof(LSA_API_MSG);
}

static
ULONG
VEAPI
LsapAuthPortThread(IN PVOID Context)
{
    VEASTATUS Status;
    HANDLE ClientPortHandle = NULL;
    LSA_API_MSG RequestMessage;
    PKPC_MESSAGE_HEADER ReplyMessage = NULL;

    KdPrintf("[LSASRV] Auth port worker thread running...\n");

    for (;;)
    {
        Status = VeaReplyWaitReceivePort(
            LsapAuthPortHandle,
            NULL,
            ReplyMessage,
            &RequestMessage.Header
        );
        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[LSASRV] ReplyWaitReceivePort failed (0x%08X)\n", Status);
            ReplyMessage = NULL;
            continue;
        }

        ReplyMessage = NULL;

        switch (RequestMessage.Header.MessageType)
        {
            case KPC_CONNECTION_REQUEST:
            {
                Status = VeaAcceptConnectPort(
                    &ClientPortHandle,
                    NULL,
                    &RequestMessage.Header,
                    TRUE,   // Accept connection
                    NULL,
                    NULL
                );
                if (VEA_SUCCESS(Status))
                {
                    KdPrintf("[LSASRV] Accepted auth client connection (Handle=%p)\n",
                             ClientPortHandle);
                }
                break;
            }

            case KPC_REQUEST:
            {
                //
                // Dispatch API LSA:
                // 1. LsaLookupAuthenticationPackage -> cari ID msv1_0.so
                // 2. LsaLogonUser -> lempar ke Package->LogonUser() + bikin Token
                //
                LsapDispatchApi(&RequestMessage.Header);
                ReplyMessage = &RequestMessage.Header;
                break;
            }

            case KPC_PORT_CLOSED:
            case KPC_CLIENT_DIED:
            {
                // Tutup handle komunikasi client kalau VeaLogonScr putus
                break;
            }

            default:
                break;
        }
    }

    return 0;
}

/* PUBLIC *****************************************************************/

VEASTATUS
WINAPI
LsapStartAuthPort(VOID)
{
    VEASTATUS Status;
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING PortName;
    HANDLE ThreadHandle = NULL;

    RtlInitAnsiString(&PortName, LSA_AUTH_PORT_NAME);
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    ObjAttr.ObjectName = &PortName;

    //
    // 1. Buat named port di Object Manager namespace (/LsaAuthenticationPort)
    //
    Status = VeaCreatePort(
        &LsapAuthPortHandle,
        &ObjAttr,
        LSA_MAX_MESSAGE_LENGTH,
        LSA_MAX_MESSAGE_LENGTH,
        0
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] Failed to create %s (0x%08X)\n",
                 LSA_AUTH_PORT_NAME, Status);
        return Status;
    }

    //
    // 2. Spawn worker thread agar tetap hidup setelah main thread WinMain exit
    //
    Status = RtlCreateUserThread(
        NtCurrentProcess(),
        NULL,
        FALSE,
        0,
        0,
        0,
        LsapAuthPortThread,
        NULL,
        &ThreadHandle,
        NULL
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASRV] Failed to create auth port thread (0x%08X)\n", Status);
        VeaClose(LsapAuthPortHandle);
        LsapAuthPortHandle = NULL;
        return Status;
    }

    VeaClose(ThreadHandle);
    KdPrintf("[LSASRV] Listening on %s (Port=%p)\n",
             LSA_AUTH_PORT_NAME, LsapAuthPortHandle);

    return STATUS_SUCCESS;
}

/* EOF */