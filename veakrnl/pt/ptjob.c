/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : ptjob.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Executive Job Object Manager
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

POBJECT_TYPE PtEjobType = NULL;
LIST_ENTRY PtJobListHead;

VOID
VEAPI
PtpDeleteJob(
    IN PVOID Object
)
{
    PEJOB Job = (PEJOB)Object;

    if (!Job)
    {
        return;
    }

    if (Job->LimitFlags & JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)
    {
        PtpTerminateJobObject(Job, STATUS_SUCCESS);
    }
}

BOOLEAN
VEAPI
PtpInitJobSupport(VOID)
{
    OBJECT_TYPE_INITIALIZER JobInitializer;

    InitializeListHead(&PtJobListHead);
    RtlZeroMemory(&JobInitializer, sizeof(OBJECT_TYPE_INITIALIZER));

    JobInitializer.Length = sizeof(OBJECT_TYPE_INITIALIZER);
    JobInitializer.ObjectSize = sizeof(EJOB);
    JobInitializer.PoolTag = 'boJP';
    JobInitializer.PoolType = NonPagedPool;
    JobInitializer.DeleteRoutine = PtpDeleteJob;

    return VEA_SUCCESS(ObCreateObjectType("Job", &JobInitializer, &PtEjobType));
}

VEASTATUS
VEAPI
PtpAssignProcessToJob(
    IN PEJOB Job,
    IN PEPROCESS Process
)
{
    KIRQL OldIrql;

    if (!Job || !Process)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Process->Job != NULL)
    {
        return STATUS_ACCESS_DENIED;
    }

    KsAcquireSpinLock(&Job->JobLock, &OldIrql);

    if ((Job->LimitFlags & JOB_OBJECT_LIMIT_ACTIVE_PROCESS) &&
        Job->ActiveProcessLimit > 0 &&
        Job->ActiveProcesses >= Job->ActiveProcessLimit)
    {
        KsReleaseSpinLock(&Job->JobLock, OldIrql);
        return STATUS_QUOTA_EXCEEDED;
    }

    /* Reset Event ke non-signaled karena ada proses aktif di dalam Job */
    if (Job->ActiveProcesses == 0)
    {
        KsClearEvent(&Job->Event);
    }

    ObReferenceObject(Job);
    Process->Job = Job;
    InsertTailList(&Job->ProcessListHead, &Process->JobLinks);

    Job->ActiveProcesses++;
    Job->TotalProcesses++;

    KsReleaseSpinLock(&Job->JobLock, OldIrql);
    return STATUS_SUCCESS;
}

VOID
VEAPI
PtpRemoveProcessFromJob(
    IN PEPROCESS Process
)
{
    PEJOB Job;
    KIRQL OldIrql;

    if (!Process || !Process->Job)
    {
        return;
    }

    Job = Process->Job;

    KsAcquireSpinLock(&Job->JobLock, &OldIrql);

    if (!IsListEmpty(&Process->JobLinks) && Process->JobLinks.Flink != NULL)
    {
        RemoveEntryList(&Process->JobLinks);
        InitializeListHead(&Process->JobLinks);
    }

    if (Job->ActiveProcesses > 0)
    {
        Job->ActiveProcesses--;
    }
    Job->TotalTerminatedProcesses++;

    /* Signal Event jika seluruh proses anggota Job sudah selesai */
    if (Job->ActiveProcesses == 0)
    {
        KsSetEvent(&Job->Event, FALSE);
    }

    Process->Job = NULL;
    KsReleaseSpinLock(&Job->JobLock, OldIrql);

    ObDereferenceObject(Job);
}

VEASTATUS
VEAPI
PtpTerminateJobObject(
    IN PEJOB Job,
    IN VEASTATUS ExitStatus
)
{
    PLIST_ENTRY NextEntry;
    PEPROCESS TargetProcess;
    KIRQL OldIrql;

    if (!Job)
    {
        return STATUS_INVALID_PARAMETER;
    }

    KsAcquireSpinLock(&Job->JobLock, &OldIrql);

    NextEntry = Job->ProcessListHead.Flink;
    while (NextEntry != &Job->ProcessListHead)
    {
        TargetProcess = CONTAINING_RECORD(NextEntry, EPROCESS, JobLinks);
        NextEntry = NextEntry->Flink;

        if (TargetProcess->Settings.ProcessDelete)
        {
            continue;
        }

        ObReferenceObject(TargetProcess);
        KsReleaseSpinLock(&Job->JobLock, OldIrql);

        PtpTerminateProcess(TargetProcess, ExitStatus);

        ObDereferenceObject(TargetProcess);
        KsAcquireSpinLock(&Job->JobLock, &OldIrql);

        NextEntry = Job->ProcessListHead.Flink;
    }

    KsReleaseSpinLock(&Job->JobLock, OldIrql);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaCreateJobObject(
    OUT PHANDLE JobHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL
)
{
    VEASTATUS Status;
    PEJOB Job = NULL;
    HANDLE LocalHandle = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    if (!JobHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    Status = ObCreateObject(
        PreviousMode,
        PtEjobType,
        ObjectAttributes,
        PreviousMode,
        NULL,
        sizeof(EJOB),
        0,
        0,
        (PVOID*)&Job
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    RtlZeroMemory(Job, sizeof(EJOB));
    KsInitializeEvent(&Job->Event, NotificationEvent, FALSE);
    InitializeListHead(&Job->JobLinks);
    InitializeListHead(&Job->ProcessListHead);
    KsInitializeSpinlock(&Job->JobLock);

    Status = ObInsertObject(
        Job,
        NULL,
        DesiredAccess,
        0,
        NULL,
        &LocalHandle
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            *JobHandle = LocalHandle;
        }
        _VEA_EXCEPT(1)
        {
            ObCloseHandle(LocalHandle, UserMode);
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        *JobHandle = LocalHandle;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaAssignProcessToJobObject(
    IN HANDLE JobHandle,
    IN HANDLE ProcessHandle
)
{
    VEASTATUS Status;
    PEJOB Job = NULL;
    PEPROCESS Process = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    Status = ObReferenceObjectByHandle(
        JobHandle,
        JOB_OBJECT_ASSIGN_PROCESS,
        PtEjobType,
        PreviousMode,
        (PVOID*)&Job
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = ObReferenceObjectByHandle(
        ProcessHandle,
        PROCESS_SET_QUOTA | PROCESS_TERMINATE,
        PtEprocessType,
        PreviousMode,
        (PVOID*)&Process
    );
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(Job);
        return Status;
    }

    if (Process == PtSystemProcess)
    {
        ObDereferenceObject(Process);
        ObDereferenceObject(Job);
        return STATUS_ACCESS_DENIED;
    }

    Status = PtpAssignProcessToJob(Job, Process);

    ObDereferenceObject(Process);
    ObDereferenceObject(Job);
    return Status;
}

VEASTATUS
VEAPI
VeaTerminateJobObject(
    IN HANDLE JobHandle,
    IN VEASTATUS ExitStatus
)
{
    VEASTATUS Status;
    PEJOB Job = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    Status = ObReferenceObjectByHandle(
        JobHandle,
        JOB_OBJECT_TERMINATE,
        PtEjobType,
        PreviousMode,
        (PVOID*)&Job
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = PtpTerminateJobObject(Job, ExitStatus);

    ObDereferenceObject(Job);
    return Status;
}

/* EOF */