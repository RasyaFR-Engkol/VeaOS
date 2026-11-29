/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : ptveapi.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VEAPI 
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 21-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file ptveapi.c
 * --------------------------------------------------------------------- */

VEAPI_CALLOUTS_FPNS PtpVeapiCallouts = { 0 };

VOID
VEAPI
PtEstablishVeapiCallouts(
    IN PVEAPI_CALLOUTS_FPNS CalloutData
)
{
    if (!CalloutData)
    {
        return;
    }

    /* Salin seluruh pointer fungsi dari veapi.ko ke kernel */
    RtlCopyMemory(&PtpVeapiCallouts, CalloutData, sizeof(VEAPI_CALLOUTS_FPNS));

    /* Update ukuran body objek supaya ObCreateObject alokasi ukuran yang pas */
    if (UlWindowStationObjectType && CalloutData->WindowStationObjectSize > 0)
    {
        UlWindowStationObjectType->ObjectSize = CalloutData->WindowStationObjectSize;
    }

    if (UlDesktopObjectType && CalloutData->DesktopObjectSize > 0)
    {
        UlDesktopObjectType->ObjectSize = CalloutData->DesktopObjectSize;
    }

    DPRINT("[PT] VEAPI callouts established (WinStaSize=%u, DeskSize=%u)\n",
           CalloutData->WindowStationObjectSize,
           CalloutData->DesktopObjectSize);
}

VEASTATUS
VEAPI
PtpConvertToGuiThread(
    OUT PVOID *OutOldStackBase OPTIONAL
)
{
    PKTHREAD  CurrentThread  = PtGetCurrentThread();
    PEPROCESS CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
    PVOID     OldStackBase   = NULL;
    VEASTATUS Status;

    if (OutOldStackBase)
    {
        *OutOldStackBase = NULL;
    }

    if (CurrentThread->PreviousMode == KernelMode)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!PtpVeapiCallouts.ProcessCallout || !PtpVeapiCallouts.ThreadCallout)
    {
        return STATUS_ACCESS_DENIED;
    }

    if ((ULONG_PTR)CurrentThread->ServiceTable == (ULONG_PTR)KsServiceTableDescriptorShadow)
    {
        return STATUS_ALREADY_WIN32;
    }

    if (!CurrentThread->LargeStack)
    {
        PVOID NewStackBase = MmCreateKernelStack(TRUE, 0);
        if (!NewStackBase)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        PVOID NewStackLimit = (PVOID)((ULONG_PTR)NewStackBase - KERNEL_LARGE_STACK_SIZE);
        OldStackBase = KsSwitchKernelStack(NewStackBase, NewStackLimit);
    }

    Status = PtpVeapiCallouts.ProcessCallout(CurrentProcess, TRUE);
    if (!VEA_SUCCESS(Status))
    {
        if (OldStackBase)
        {
            if (OutOldStackBase) *OutOldStackBase = OldStackBase;
            else MmDeleteKernelStack(OldStackBase, FALSE);
        }
        return Status;
    }

    CurrentThread->ServiceTable = KsServiceTableDescriptorShadow;

    Status = PtpVeapiCallouts.ThreadCallout(
        (PETHREAD)CurrentThread,
        VeapiThreadCalloutInitialize
    );
    if (!VEA_SUCCESS(Status))
    {
        CurrentThread->ServiceTable = KsServiceTableDescriptor;
        if (OldStackBase)
        {
            if (OutOldStackBase) *OutOldStackBase = OldStackBase;
            else MmDeleteKernelStack(OldStackBase, FALSE);
        }
        return Status;
    }

    if (OutOldStackBase)
    {
        *OutOldStackBase = OldStackBase;
    }
    else if (OldStackBase)
    {
        MmDeleteKernelStack(OldStackBase, FALSE);
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
PtConvertToGuiThread(VOID)
{
    return PtpConvertToGuiThread(NULL);
}

PVOID
VEAPI
PtGetCurrentThreadVeapiThread(VOID)
{
    return ((PKTHREAD)PtGetCurrentThread())->Win32Thread;
}

/* EOF */