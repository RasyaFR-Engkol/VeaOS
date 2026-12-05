/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : services.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Services
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <srv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file services.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static LIST_ENTRY gServiceListHead;
static HANDLE gServicesReadyEvent = NULL;

/* PRIVATE ****************************************************************/

static PCSTR
ScmpStateToString(
    IN ULONG State
)
{
    switch (State)
    {
        case SERVICE_STOPPED:       return "STOPPED";
        case SERVICE_START_PENDING: return "START_PENDING";
        case SERVICE_STOP_PENDING:  return "STOP_PENDING";
        case SERVICE_RUNNING:       return "RUNNING";
        default:                    return "UNKNOWN";
    }
}

static BOOLEAN
ScmpIsValidServiceElf(
    IN PCSTR ImagePath
)
{
    HANDLE hFile = CreateFileA(
        ImagePath,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE || hFile == NULL)
    {
        return FALSE;
    }

    ELF32_EHDR Ehdr;
    DWORD BytesRead = 0;
    RtlZeroMemory(&Ehdr, sizeof(Ehdr));

    BOOLEAN Ok = ReadFile(hFile, &Ehdr, sizeof(Ehdr), &BytesRead, NULL);
    CloseHandle(hFile);

    if (!Ok || BytesRead < sizeof(Ehdr))
    {
        return FALSE;
    }

    if (Ehdr.e_ident[0] != 0x7F ||
        Ehdr.e_ident[1] != 'E'  ||
        Ehdr.e_ident[2] != 'L'  ||
        Ehdr.e_ident[3] != 'F')
    {
        return FALSE;
    }

    /* Terima hanya ET_EXEC (2), tolak ET_DYN / .so (3) */
    if (Ehdr.e_type != ET_EXEC)
    {
        return FALSE;
    }

    return TRUE;
}

static PSCM_SERVICE_ENTRY
ScmpFindServiceByName(
    IN PCSTR Name
)
{
    ANSI_STRING TargetStr, EntryStr;
    RtlInitAnsiString(&TargetStr, (PSTR)Name);

    for (PLIST_ENTRY Next = gServiceListHead.Flink;
         Next != &gServiceListHead;
         Next = Next->Flink)
    {
        PSCM_SERVICE_ENTRY Entry = CONTAINING_RECORD(Next, SCM_SERVICE_ENTRY, ListEntry);
        RtlInitAnsiString(&EntryStr, Entry->ServiceName);

        if (RtlEqualString(&EntryStr, &TargetStr, TRUE))
        {
            return Entry;
        }
    }
    return NULL;
}

static PSCM_SERVICE_ENTRY
ScmpFindServiceByPid(
    IN ULONG ProcessId
)
{
    PLIST_ENTRY Next;
    for (Next = gServiceListHead.Flink;
         Next != &gServiceListHead;
         Next = Next->Flink)
    {
        PSCM_SERVICE_ENTRY Entry = CONTAINING_RECORD(Next, SCM_SERVICE_ENTRY, ListEntry);
        if (Entry->ProcessId == ProcessId)
        {
            return Entry;
        }
    }
    return NULL;
}

static VOID
ScmpDumpServiceList(VOID)
{
    PLIST_ENTRY Next;
    ULONG Count = 0;

    KdPrintf("\n[SCM] ==================== SERVICE DATABASE DUMP ====================\n");
    for (Next = gServiceListHead.Flink;
         Next != &gServiceListHead;
         Next = Next->Flink)
    {
        PSCM_SERVICE_ENTRY Entry = CONTAINING_RECORD(Next, SCM_SERVICE_ENTRY, ListEntry);
        Count++;
        KdPrintf("[SCM] #%lu %-16s | Type=0x%02X | Start=%lu | State=%-13s | PID=%lu | Path=%s\n",
                 Count,
                 Entry->ServiceName,
                 Entry->ServiceType,
                 Entry->StartType,
                 ScmpStateToString(Entry->Status.dwCurrentState),
                 Entry->ProcessId,
                 Entry->ImagePath);
    }
    if (Count == 0)
    {
        KdPrintf("[SCM] (Tidak ada service yang terdaftar)\n");
    }
    KdPrintf("[SCM] ===============================================================\n\n");
}

static VOID
ScmDispatchApi(
    IN OUT PSERVICE_MESSAGE Msg
)
{
    PSCM_SERVICE_ENTRY Entry = NULL;

    switch (Msg->ApiNumber)
    {
        case ScmApiOpenManager:
            Msg->Data.Open.OutHandle = (HANDLE)0x1; /* Pseudo SCM database handle */
            Msg->Status = STATUS_SUCCESS;
            break;

        case ScmApiOpenService:
            Entry = ScmpFindServiceByName(Msg->Data.Open.ServiceName);
            if (!Entry)
            {
                Msg->Data.Open.OutHandle = NULL;
                Msg->Status = STATUS_OBJECT_NAME_NOT_FOUND;
            }
            else
            {
                Msg->Data.Open.OutHandle = (HANDLE)Entry;
                Msg->Status = STATUS_SUCCESS;
            }
            break;

        case ScmApiCloseHandle:
            Msg->Status = STATUS_SUCCESS;
            break;

        case ScmApiQueryServiceStatus:
            Entry = (PSCM_SERVICE_ENTRY)Msg->Data.Control.ServiceHandle;
            if (!Entry)
            {
                Msg->Status = STATUS_INVALID_HANDLE;
                break;
            }
            RtlCopyMemory(&Msg->Data.Control.ServiceStatus,
                          &Entry->Status,
                          sizeof(SERVICE_STATUS));
            Msg->Status = STATUS_SUCCESS;
            break;

        case ScmApiSetServiceStatus:
            Entry = ScmpFindServiceByPid(Msg->Data.Worker.ProcessId);
            if (!Entry && Msg->Data.Worker.ServiceName[0] != '\0')
            {
                Entry = ScmpFindServiceByName(Msg->Data.Worker.ServiceName);
            }

            if (!Entry)
            {
                KdPrintf("[SCM/KPC] SetServiceStatus: service PID=%lu tidak ditemukan\n",
                         Msg->Data.Worker.ProcessId);
                Msg->Status = STATUS_OBJECT_NAME_NOT_FOUND;
                break;
            }

            RtlCopyMemory(&Entry->Status,
                          &Msg->Data.Worker.ServiceStatus,
                          sizeof(SERVICE_STATUS));

            KdPrintf("[SCM/KPC] Service '%s' (PID=%lu) -> State=%u\n",
                     Entry->ServiceName,
                     Entry->ProcessId,
                     Entry->Status.dwCurrentState
            );

            Msg->Status = STATUS_SUCCESS;
            break;

        default:
            KdPrintf("[SCM/KPC] Unknown ApiNumber=%u\n", Msg->ApiNumber);
            Msg->Status = STATUS_INVALID_PARAMETER;
            break;
    }
}

/* PUBLIC *****************************************************************/

VOID
WINAPI
ScmLoadAutoStartServices(VOID)
{
    HKEY hServicesRoot = NULL;
    LSTATUS Err;
    DWORD Index = 0;
    CHAR SubKeyName[SCM_MAX_SERVICE_NAME];
    
    Err = RegOpenKeyExA(
        HKEY_LOCAL_MACHINE,
        "SYSTEM\\CurrentControlSet\\Services",
        0,
        KEY_READ,
        &hServicesRoot
    );
    if (Err != ERROR_SUCCESS || !hServicesRoot)
    {
        DPRINT("[SCM] Error openig: %d\n", Err);
        return;
    }

    for (;;)
    {
        PSCM_SERVICE_ENTRY Entry;
        DWORD NameLen = sizeof(SubKeyName);
        DWORD SvcType = 0;
        DWORD StartType = 0;
        DWORD ValType = 0;
        DWORD ValSize = sizeof(DWORD);
        CHAR ImagePath[260];

        RtlZeroMemory(SubKeyName, sizeof(SubKeyName));

        Err = RegEnumKeyExA(
            hServicesRoot,
            Index,
            SubKeyName,
            &NameLen,
            NULL,
            NULL,
            NULL,
            NULL
        );

        if (Err == ERROR_NO_MORE_ITEMS)
        {
            break;
        }

        Index++;

        if (Err != ERROR_SUCCESS || NameLen == 0)
        {
            continue;
        }

        HKEY hSvcKey = NULL;
        if (RegOpenKeyExA(hServicesRoot, SubKeyName, 0, KEY_READ, &hSvcKey) != ERROR_SUCCESS)
        {
            continue;
        }

        if (RegQueryValueExA(hSvcKey, "Type", NULL, &ValType, (PBYTE)&SvcType, &ValSize) != ERROR_SUCCESS)
        {
            RegCloseKey(hSvcKey);
            continue;
        }

        ValSize = sizeof(DWORD);
        if (RegQueryValueExA(hSvcKey, "Start", NULL, &ValType, (PBYTE)&StartType, &ValSize) != ERROR_SUCCESS)
        {
            RegCloseKey(hSvcKey);
            continue;
        }

        RtlZeroMemory(ImagePath, sizeof(ImagePath));
        ValSize = sizeof(ImagePath) - 1;
        if (RegQueryValueExA(hSvcKey, "ImagePath", NULL, &ValType, (PBYTE)ImagePath, &ValSize) != ERROR_SUCCESS ||
            ImagePath[0] == '\0')
        {
            RegCloseKey(hSvcKey);
            continue;
        }

        RegCloseKey(hSvcKey);

        // FIXME:
        if (SvcType != SERVICE_WIN32_OWN_PROCESS)
        {
            continue;
        }

        Entry = (PSCM_SERVICE_ENTRY)RtlAllocateHeap(
            RtlGetProcessHeap(),
            HEAP_ZERO_MEMORY,
            sizeof(SCM_SERVICE_ENTRY)
        );
        
        if (!Entry)
        {
            continue;
        }

        RtlCopyMemory(Entry->ServiceName, SubKeyName, sizeof(Entry->ServiceName) - 1);
        RtlCopyMemory(Entry->ImagePath, ImagePath, sizeof(Entry->ImagePath) - 1);
        Entry->ServiceType = SvcType;
        Entry->StartType   = StartType;

        Entry->Status.dwServiceType  = SvcType;
        Entry->Status.dwCurrentState = SERVICE_STOPPED;

        InsertTailList(&gServiceListHead, &Entry->ListEntry);

        if (StartType == SERVICE_AUTO_START)
        {
            if (!ScmpIsValidServiceElf(Entry->ImagePath))
            {
                continue;
            }

            STARTUPINFOA Si;
            PROCESS_INFORMATION Pi;
            RtlZeroMemory(&Si, sizeof(Si));
            RtlZeroMemory(&Pi, sizeof(Pi));
            Si.cb = sizeof(Si);

            if (CreateProcessA(
                    Entry->ImagePath,
                    NULL,
                    NULL,
                    NULL,
                    FALSE,
                    0,
                    NULL,
                    NULL,
                    &Si,
                    &Pi))
            {
                Entry->ProcessId             = Pi.dwProcessId;
                Entry->ProcessHandle         = Pi.hProcess;
                Entry->Status.dwCurrentState = SERVICE_START_PENDING;

                if (Pi.hThread)
                {
                    CloseHandle(Pi.hThread);
                }
            }
        }
    }

    RegCloseKey(hServicesRoot);
    ScmpDumpServiceList();
}
 
INT
WINAPI
WinMain(
    IN HINSTANCE hInstance,
    IN HINSTANCE hPrevInstance,
    IN PSTR lStr,
    IN INT nCmdShow
)
{
    VEASTATUS Status;
    HANDLE PortHandle;
    OBJECT_ATTRIBUTES Attributes, EventAttr;
    ANSI_STRING PortName, EventName;
    SERVICE_MESSAGE ReceiveMsg;
    SERVICE_MESSAGE ReplyMsg;
    PKPC_MESSAGE_HEADER ReplyPtr = NULL;

    InitializeListHead(&gServiceListHead);

    //
    // Create KPC Port for Services (/ServicesCtrlPort) & create event
    // for ServicesReady
    // 

    RtlInitAnsiString(&PortName, "/ServicesCtrlPort");
    InitializeObjectAttributes(&Attributes, &PortName, 0, NULL, NULL);

    Status = VeaCreatePort(
        &PortHandle,
        &Attributes,
        sizeof(SERVICE_MESSAGE),
        sizeof(SERVICE_MESSAGE),
        KPC_MODE_MESSAGE
    );
    if (!VEA_SUCCESS(Status))
    {
        ExitProcess(1);
        return -1;
    }

    RtlInitAnsiString(&EventName, "/BaseNamedObjects/ServicesReady");
    InitializeObjectAttributes(&EventAttr, &EventName, OBJ_OPENIF, NULL, NULL);

    Status = VeaCreateEvent(&gServicesReadyEvent, EVENT_ALL_ACCESS, &EventAttr, 0, FALSE);
    if (!VEA_SUCCESS(Status))
    {
        VeaClose(PortHandle);
        ExitProcess(1);
        return -1;
    }

    ScmLoadAutoStartServices(); 

    Status = VeaSetEvent(gServicesReadyEvent, NULL);
    KdPrintf("[SCM] VeaSetEvent(handle=%p) -> Status=0x%08X\n", gServicesReadyEvent, Status);
    KdPrintf("[SCM] /BaseNamedObjects/ServicesReady signaled. Entering KPC server loop...\n");

    for (;;)
    {
        RtlZeroMemory(&ReceiveMsg, sizeof(ReceiveMsg));

        Status = VeaReplyWaitReceivePort(
            PortHandle,
            NULL,
            ReplyPtr,
            &ReceiveMsg.Header
        );

        ReplyPtr = NULL;

        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[SCM/KPC] VeaReplyWaitReceivePort error: 0x%08X\n", Status);
            VeaYieldExecution();
            continue;
        }

        if (ReceiveMsg.Header.MessageType == KPC_CONNECTION_REQUEST)
        {
            HANDLE hClientComm = NULL;
            Status = VeaAcceptConnectPort(
                &hClientComm,
                NULL,
                &ReceiveMsg.Header,
                TRUE,
                NULL,
                NULL
            );
            if (VEA_SUCCESS(Status))
            {
                KdPrintf("[SCM/KPC] Client connected (PID=0x%X, CommHandle=%p)\n",
                         ReceiveMsg.Header.ClientId.UniqueProcess, hClientComm);
            }
        }
        else if (ReceiveMsg.Header.MessageType == KPC_PORT_CLOSED ||
                 ReceiveMsg.Header.MessageType == KPC_CLIENT_DIED)
        {
            KdPrintf("[SCM/KPC] Client disconnected (PID=0x%X)\n",
                     ReceiveMsg.Header.ClientId.UniqueProcess);
        }
        else
        {
            RtlCopyMemory(&ReplyMsg, &ReceiveMsg, sizeof(SERVICE_MESSAGE));
            ReplyMsg.Header.TotalLength = sizeof(SERVICE_MESSAGE);
            ReplyMsg.Header.DataLength  = sizeof(SERVICE_MESSAGE) - sizeof(KPC_MESSAGE_HEADER);
            ReplyMsg.Header.MessageId   = ReceiveMsg.Header.MessageId;

            ScmDispatchApi(&ReplyMsg);
            ReplyPtr = &ReplyMsg.Header;
        }
    }
}

/* EOF */