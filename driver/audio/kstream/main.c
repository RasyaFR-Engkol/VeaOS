/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : KSTREAM Main Logic
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "kstream.h"

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static PDEVICE_OBJECT gKStreamDevices[KSTREAM_MAX_DEVICES] = { NULL };
static volatile BOOLEAN gKStreamStopScanner = FALSE;

/* PRIVATE ****************************************************************/

static VEASTATUS
KSTREAM_CompleteOip(
    IN POIP Oip,
    IN VEASTATUS Status,
    IN ULONG_PTR Information
)
{
    Oip->StatusInformation.Status = Status;
    Oip->StatusInformation.Information = Information;
    ObioCompleteRequest(Oip);
    return Status;
}

static VOID
KSTREAM_FormatAudClsPath(
    IN ULONG Index,
    OUT PCHAR Buf
)
{
    const CHAR Prefix[] = "/Device/AudCls";
    ULONG i;

    for (i = 0; Prefix[i] != '\0'; i++) {
        Buf[i] = Prefix[i];
    }
    Buf[i++] = (CHAR)('0' + (Index % 10));
    Buf[i]   = '\0';
}

static VOID
KSTREAM_BuildDevicePaths(
    IN ULONG Index,
    OUT PCHAR DevBuf,
    OUT PCHAR DosBuf,
    OUT PCHAR CatBuf
)
{
    const CHAR DevPrefix[] = "/Device/KStream";
    const CHAR DosPrefix[] = "/DosDevices/KStream";
    const CHAR CatPrefix[] = "/KSTREAM#RENDER#";
    const CHAR CatSuffix[] = "#{65e8773e-8f56-11d0-a3b9-00a0c9223196}";
    CHAR Digit = (CHAR)('0' + (Index % 10));
    ULONG i, j;

    for (i = 0; DevPrefix[i] != '\0'; i++) DevBuf[i] = DevPrefix[i];
    DevBuf[i++] = Digit;
    DevBuf[i]   = '\0';

    for (i = 0; DosPrefix[i] != '\0'; i++) DosBuf[i] = DosPrefix[i];
    DosBuf[i++] = Digit;
    DosBuf[i]   = '\0';

    for (i = 0; CatPrefix[i] != '\0'; i++) CatBuf[i] = CatPrefix[i];
    CatBuf[i++] = Digit;
    for (j = 0; CatSuffix[j] != '\0'; j++) CatBuf[i++] = CatSuffix[j];
    CatBuf[i]   = '\0';
}

static VOID
VEAPI
KSTREAM_ScannerThread(IN PVOID Context)
{
    PDRIVER_OBJECT DriverObject = (PDRIVER_OBJECT)Context;
    LARGE_INTEGER Interval;
    ULONG Slot;

    /* Interval negatif = waktu relatif dalam satuan 100-nanosecond (500 ms) */
    Interval.QuadPart = -500LL * 10000LL;

    while (!gKStreamStopScanner)
    {
        for (Slot = 0; Slot < KSTREAM_MAX_DEVICES; Slot++)
        {
            if (gKStreamDevices[Slot] == NULL) {
                KSTREAM_BindAudClsSlot(DriverObject, Slot);
            }
        }

        KsDelayExecutionThread(KernelMode, FALSE, &Interval);
    }

    while (1) __YieldProcessor();
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
KSTREAM_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
)
{
    PDEVICE_OBJECT DevObj = (PDEVICE_OBJECT)Object;
    PKSTREAM_DEVICE_EXTENSION DevExt = (PKSTREAM_DEVICE_EXTENSION)DevObj->DeviceExtension;
    POIP_STACK Stack = ObioGetCurrentOipStackLocation(Oip);

    if (!DevExt || !DevExt->LowerDeviceObject) {
        return KSTREAM_CompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
    }

    switch (Stack->MajorFunction)
    {
        case OIP_MJ_CREATE:
        case OIP_MJ_CLEANUP:
        case OIP_MJ_CLOSE:
        case OIP_MJ_WRITE:
        case OIP_MJ_DEVICE_CONTROL:
        case OIP_MJ_INTERNAL_DEVICE_CTL:
        {
            ObioSkipCurrentOipStackLocation(Oip);
            return ObioCallObject(DevExt->LowerDeviceObject, Oip);
        }

        default:
            return KSTREAM_CompleteOip(Oip, STATUS_NOT_SUPPORTED, 0);
    }
}

VEASTATUS
VEAPI
KSTREAM_BindAudClsSlot(
    IN PDRIVER_OBJECT DriverObject,
    IN ULONG Slot
)
{
    CHAR AudClsBuf[32], DevBuf[32], DosBuf[40], CatBuf[96];
    ANSI_STRING AudClsName, DevName, DosName, CatName;
    PDEVICE_OBJECT AudDevObj = NULL;
    PDEVICE_OBJECT KsDevObj = NULL;
    PVOID AudObject = NULL;
    PKSTREAM_DEVICE_EXTENSION DevExt;
    POBJECT_HEADER ObjHeader, ObjHeader2;
    OBJECT_ATTRIBUTES AudClsAttributes;
    VEASTATUS Status;

    if (Slot >= KSTREAM_MAX_DEVICES || gKStreamDevices[Slot] != NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    KSTREAM_FormatAudClsPath(Slot, AudClsBuf);
    RtlInitAnsiString(&AudClsName, AudClsBuf);

    InitializeObjectAttributes(
        &AudClsAttributes,
        &AudClsName,
        OBJ_CASE_INSENSITIVE,
        NULL,
        NULL
    );

    Status = ObReferenceObjectByName(
        &AudClsAttributes,
        NULL,
        &AudObject
    );
    if (!VEA_SUCCESS(Status) || !AudObject) {
        return Status;
    }

    AudDevObj = (PDEVICE_OBJECT)AudObject;
    if (AudDevObj->Flags & DO_DEVICE_INITIALIZING) {
        ObDereferenceObject(AudDevObj);
        return STATUS_DEVICE_NOT_READY;
    }

    KSTREAM_BuildDevicePaths(Slot, DevBuf, DosBuf, CatBuf);
    RtlInitAnsiString(&DevName, DevBuf);

    Status = ObioCreateNewDevice(
        DriverObject,
        sizeof(KSTREAM_DEVICE_EXTENSION),
        DevName.Buffer,
        FILE_DEVICE_SOUND,
        &KsDevObj
    );
    if (!VEA_SUCCESS(Status)) {
        ObDereferenceObject(AudDevObj);
        return Status;
    }

    /* Wajib +1 agar ObioSkipCurrentOipStackLocation punya slot stack cukup ke bawah */
    ObjHeader = OBJECT_TO_OBJECT_HEADER(KsDevObj);
    ObjHeader2 = OBJECT_TO_OBJECT_HEADER(AudDevObj);
    ObjHeader->StackDepth = (UCHAR)(ObjHeader2->StackDepth + 1);

    DevExt = (PKSTREAM_DEVICE_EXTENSION)KsDevObj->DeviceExtension;
    RtlZeroMemory(DevExt, sizeof(KSTREAM_DEVICE_EXTENSION));

    DevExt->DeviceIndex       = Slot;
    DevExt->SelfDeviceObject  = KsDevObj;
    DevExt->LowerDeviceObject = AudDevObj;
    DevExt->LowerFileObject   = NULL;

    RtlInitAnsiString(&DosName, DosBuf);
    ObCreateSymbolicObject2(DosName.Buffer, &DevName);

    RtlInitAnsiString(&CatName, CatBuf);
    ObCreateSymbolicObject2(CatName.Buffer, &DevName);

    KsDevObj->Flags &= ~DO_DEVICE_INITIALIZING;
    gKStreamDevices[Slot] = KsDevObj;

    DPRINT("KSTREAM: Bound %s -> %s (%s)\n", DevBuf, AudClsBuf, CatBuf);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
DriverEntry(IN PVOID Object)
{
    PDRIVER_OBJECT DriverObject = (PDRIVER_OBJECT)Object;
    HANDLE ThreadHandle = NULL;
    VEASTATUS Status;

    Status = ObioAttachInterruptToThisObject(DriverObject, KSTREAM_ObIntHandler);
    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    Status = PtCreateSystemThread(
        &ThreadHandle,
        0x1000000,
        NULL,
        NULL,
        NULL,
        KSTREAM_ScannerThread,
        DriverObject
    );
    if (!VEA_SUCCESS(Status)) {
        DPRINT("KSTREAM: Failed to create scanner thread (0x%08X)\n", Status);
        return Status;
    }

    ObCloseHandle(ThreadHandle, KernelMode);

    return STATUS_SUCCESS;
}

/* EOF */