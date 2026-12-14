/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : kpcdelete.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Delete and lose KPC port
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 14-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file kpcdelete.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static VOID
KpcpWakeWaitingThreadsForProcess(
    IN PKPC_PORT_OBJECT QueuePort,
    IN PEPROCESS        TargetProcess
)
{
    KIRQL OldIrql;
    PLIST_ENTRY Entry, NextEntry;
    PKPC_MESSAGE_NODE MsgNode;

    if (!QueuePort || !TargetProcess) return;

    KsAcquireSpinLock(&QueuePort->QueueLock, &OldIrql);

    /* Cek di MessageQueueHead */
    for (Entry = QueuePort->MessageQueueHead.Flink;
         Entry != &QueuePort->MessageQueueHead;
         Entry = NextEntry)
    {
        NextEntry = Entry->Flink;
        MsgNode = CONTAINING_RECORD(Entry, KPC_MESSAGE_NODE, QueueListEntry);

        PETHREAD ReqThread = (PETHREAD)MsgNode->RequestingThread;
        if (ReqThread && ReqThread->ThreadProcess == TargetProcess)
        {
            RemoveEntryList(Entry);
            if (ReqThread->Tcb.State != Terminated)
            {
                KsReleaseSemaphore(&ReqThread->KpcReplySemaphore, 1, FALSE);
            }
            UlFreePool(MsgNode);
        }
    }

    /* Cek di LpcReplyChain */
    for (Entry = QueuePort->LpcReplyChain.Flink;
         Entry != &QueuePort->LpcReplyChain;
         Entry = NextEntry)
    {
        NextEntry = Entry->Flink;
        MsgNode = CONTAINING_RECORD(Entry, KPC_MESSAGE_NODE, QueueListEntry);

        PETHREAD ReqThread = (PETHREAD)MsgNode->RequestingThread;
        if (ReqThread && ReqThread->ThreadProcess == TargetProcess)
        {
            RemoveEntryList(Entry);
            if (ReqThread->Tcb.State != Terminated)
            {
                KsReleaseSemaphore(&ReqThread->KpcReplySemaphore, 1, FALSE);
            }
            UlFreePool(MsgNode);
        }
    }

    KsReleaseSpinLock(&QueuePort->QueueLock, OldIrql);
}

static VOID
KpcpDrainPortQueues(
    IN PKPC_PORT_OBJECT Port
)
{
    KIRQL OldIrql;
    PLIST_ENTRY Entry;
    PKPC_MESSAGE_NODE MsgNode;

    KsAcquireSpinLock(&Port->QueueLock, &OldIrql);

    while (!IsListEmpty(&Port->MessageQueueHead))
    {
        Entry = RemoveHeadList(&Port->MessageQueueHead);
        MsgNode = CONTAINING_RECORD(Entry, KPC_MESSAGE_NODE, QueueListEntry);

        /* Jika Node ini ConnectionRequest yang ditolak/belum di-accept, bersihkan ServerCommPort-nya */
        if (MsgNode->Header.MessageType == KPC_CONNECTION_REQUEST)
        {
            PKPC_PORT_OBJECT PendingServerComm = (PKPC_PORT_OBJECT)(ULONG_PTR)MsgNode->Header.MessageId;
            if (PendingServerComm && PendingServerComm->Type == KpcServerCommunicationPort)
            {
                if (PendingServerComm->ConnectedPort)
                {
                    PendingServerComm->ConnectedPort->ConnectedPort = NULL;
                    PendingServerComm->ConnectedPort = NULL;
                }
                KsReleaseSpinLock(&Port->QueueLock, OldIrql);
                ObDereferenceObject(PendingServerComm);
                KsAcquireSpinLock(&Port->QueueLock, &OldIrql);
            }
        }
        else if (MsgNode->RequestingThread != NULL)
        {
            PETHREAD WaitingThread = (PETHREAD)MsgNode->RequestingThread;
            if (WaitingThread->Tcb.State != Terminated)
            {
                KsReleaseSemaphore(&WaitingThread->KpcReplySemaphore, 1, FALSE);
            }
        }

        UlFreePool(MsgNode);
    }

    while (!IsListEmpty(&Port->LpcReplyChain))
    {
        Entry = RemoveHeadList(&Port->LpcReplyChain);
        MsgNode = CONTAINING_RECORD(Entry, KPC_MESSAGE_NODE, QueueListEntry);

        if (MsgNode->RequestingThread != NULL)
        {
            PETHREAD WaitingThread = (PETHREAD)MsgNode->RequestingThread;
            if (WaitingThread->Tcb.State != Terminated)
            {
                KsReleaseSemaphore(&WaitingThread->KpcReplySemaphore, 1, FALSE);
            }
        }

        UlFreePool(MsgNode);
    }

    KsReleaseSpinLock(&Port->QueueLock, OldIrql);
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
KpcpDeletePort(
    IN PVOID Object
)
{
    PKPC_PORT_OBJECT Port = (PKPC_PORT_OBJECT)Object;

    if (!Port)
    {
        return;
    }

    KpcpDrainPortQueues(Port);

    if (Port->Type == KpcServerCommunicationPort)
    {
        SfDeleteClientSecurity(&Port->SecurityClientContext);

        if (Port->ServerProcessPort != NULL)
        {
            ObDereferenceObject(Port->ServerProcessPort);
            Port->ServerProcessPort = NULL;
        }
    }
}

VOID
VEAPI
KpcpClosePort(
    IN PEPROCESS Process,
    IN PVOID     Object,
    IN ULONG     GrantedAccess,
    IN ULONG     ProcessHandleCount,
    IN ULONG     SystemHandleCount
)
{
    PKPC_PORT_OBJECT Port = (PKPC_PORT_OBJECT)Object;
    PKPC_PORT_OBJECT PeerPort = NULL;

    UNREFERENCED_PARAMETER(Process);
    UNREFERENCED_PARAMETER(GrantedAccess);
    UNREFERENCED_PARAMETER(ProcessHandleCount);

    if (!Port)
    {
        return;
    }

    /* Hanya putus koneksi jika handle terakhir ke port ini benar-benar ditutup */
    if (SystemHandleCount > 1)
    {
        return;
    }

    /* Putus hubungan dengan port lawan (ClientComm <-> ServerComm) */
    PeerPort = (PKPC_PORT_OBJECT)_InterlockedExchangePointer(
        (PVOID *)&Port->ConnectedPort,
        NULL
    );

    if (PeerPort != NULL)
    {
        _InterlockedCompareExchangePointer(
            (PVOID *)&PeerPort->ConnectedPort,
            NULL,
            Port
        );
    }

    /* Jika ServerCommPort ditutup, bangunkan thread client yang masih nunggu reply di ServerProcessPort */
    if (Port->Type == KpcServerCommunicationPort &&
        Port->ServerProcessPort != NULL &&
        PeerPort != NULL)
    {
        KpcpWakeWaitingThreadsForProcess(Port->ServerProcessPort, PeerPort->CreatorProcess);
    }

    /* Jika ClientCommPort ditutup, kirim notifikasi KPC_PORT_CLOSED ke server */
    if (Port->Type == KpcClientCommunicationPort && PeerPort != NULL)
    {
        PKPC_PORT_OBJECT NotifyPort = PeerPort->ServerProcessPort
                                      ? PeerPort->ServerProcessPort
                                      : PeerPort;

        PKPC_MESSAGE_NODE CloseNode = (PKPC_MESSAGE_NODE)UlAllocatePoolWithTag(
            NonPagedPool,
            sizeof(KPC_MESSAGE_NODE),
            TAG_KPC_MESSAGE
        );
        if (CloseNode != NULL)
        {
            KIRQL OldIrql;
            RtlZeroMemory(CloseNode, sizeof(KPC_MESSAGE_NODE));
            CloseNode->Header.TotalLength = sizeof(KPC_MESSAGE_HEADER);
            CloseNode->Header.MessageType = KPC_PORT_CLOSED; /* tambahin di enum KPC_MESSAGE_TYPE */
            CloseNode->Header.MessageId   = (ULONG)(ULONG_PTR)PeerPort;
            if (Port->CreatorProcess)
            {
                CloseNode->Header.ClientId.UniqueProcess = Port->CreatorProcess->UniqueProcessId;
            }

            KsAcquireSpinLock(&NotifyPort->QueueLock, &OldIrql);
            InsertTailList(&NotifyPort->MessageQueueHead, &CloseNode->QueueListEntry);
            KsReleaseSpinLock(&NotifyPort->QueueLock, OldIrql);

            KsReleaseSemaphore(&NotifyPort->MesssageSemaphore, 1, FALSE);
        }
    }

    /* Kuras semua antrean pesan & bangunkan thread yang masih menunggu reply */
    KpcpDrainPortQueues(Port);
}

/* EOF */