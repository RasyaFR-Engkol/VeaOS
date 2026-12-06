/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : class.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Class Audio
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "audcls.h"

/* Revision History ------------------------------------------------------
 * DATE       : 02-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file class.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

PVOID NotificationEntry = NULL;
static PDEVICE_OBJECT gAudClsDevices[AUDCLS_MAX_DEVICES] = { NULL };

/* PRIVATE ****************************************************************/

static VOID
AudFormatDeviceStrings(
    IN ULONG Index,
    OUT PCHAR DevBuf
)
{
    const CHAR DevPrefix[]  = "/Device/AudCls";
    ULONG i;

    for (i = 0; DevPrefix[i] != '\0'; i++) DevBuf[i] = DevPrefix[i];
    DevBuf[i++] = (CHAR)('0' + (Index % 10));
    DevBuf[i]   = '\0';
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
Aud_SendMiniportIoctl(
    IN PAUDCLS_DEVICE_EXTENSION DevExt,
    IN ULONG IoControlCode,
    IN PVOID InputBuffer OPTIONAL,
    IN ULONG InputLength,
    OUT PVOID OutputBuffer OPTIONAL,
    IN ULONG OutputLength,
    OUT PULONG BytesReturned OPTIONAL
)
{
    POIP Oip;
    POIP_STACK NextStack;
    POBJECT_HEADER Header;
    PVOID SysBuf = NULL;
    ULONG MaxLen;
    VEASTATUS Status;

    if (!DevExt || !DevExt->LowerDeviceObject) {
        return STATUS_DEVICE_NOT_READY;
    }

    Header = OBJECT_TO_OBJECT_HEADER(DevExt->LowerDeviceObject);
    Oip = ObioAllocateOip((UCHAR)(Header->StackDepth + 1));
    if (!Oip) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    MaxLen = (InputLength > OutputLength) ? InputLength : OutputLength;
    if (MaxLen > 0) {
        SysBuf = UlAllocatePoolWithTag(NonPagedPool, MaxLen, AUDCLS_TAG);
        if (!SysBuf) {
            UlFreePoolWithTag(Oip, OB_OIP_TAG);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        RtlZeroMemory(SysBuf, MaxLen);
        if (InputBuffer && InputLength > 0) {
            RtlCopyMemory(SysBuf, InputBuffer, InputLength);
        }
    }

    Oip->AssociatedOip.SystemBuffer = SysBuf;

    NextStack = ObioGetNextOipStackLocation(Oip);
    NextStack->MajorFunction = OIP_MJ_INTERNAL_DEVICE_CTL;
    NextStack->Parameters.DeviceControl.IoControlCode = IoControlCode;
    NextStack->Parameters.DeviceControl.InputBufferLength = InputLength;
    NextStack->Parameters.DeviceControl.OutputBufferLength = OutputLength;

    Status = ObioGoInterruptObject(DevExt->LowerDeviceObject, Oip);
    if (VEA_SUCCESS(Status)) {
        Status = Oip->StatusInformation.Status;
    }

    if (VEA_SUCCESS(Status) && OutputBuffer && OutputLength > 0 && SysBuf) {
        ULONG CopyLen = Oip->StatusInformation.Information;
        if (CopyLen > OutputLength) CopyLen = OutputLength;
        RtlCopyMemory(OutputBuffer, SysBuf, CopyLen);
    }

    if (BytesReturned) {
        *BytesReturned = Oip->StatusInformation.Information;
    }

    if (SysBuf) {
        UlFreePoolWithTag(SysBuf, AUDCLS_TAG);
    }
    UlFreePoolWithTag(Oip, OB_OIP_TAG);
    return Status;
}

VEASTATUS
VEAPI
Aud_DeviceArrival(
    IN PDEVICE_INTERFACE_CHANGE_NOTIFICATION Notif,
    IN PVOID Context)
{
    PDRIVER_OBJECT DriverObject = (PDRIVER_OBJECT)Context;
    PDEVICE_OBJECT ClassDevObj = NULL;
    PDEVICE_OBJECT LowerDevObj = NULL;
    PFILE_OBJECT LowerFileObj = NULL;
    PAUDCLS_DEVICE_EXTENSION DevExt = NULL;
    CHAR DevNameBuf[32];
    ANSI_STRING DevName, SymLink;
    ULONG Slot;
    VEASTATUS Status;

    if (!DriverObject || !Notif || !Notif->SymbolicLinkName) {
        return STATUS_INVALID_PARAMETER;
    }

    for (Slot = 0; Slot < AUDCLS_MAX_DEVICES; Slot++) {
        if (gAudClsDevices[Slot] == NULL) break;
    }
    if (Slot >= AUDCLS_MAX_DEVICES) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Status = ObioGetDeviceObjectPointer(
        Notif->SymbolicLinkName,
        FILE_ALL_ACCESS,
        &LowerFileObj,
        &LowerDevObj
    );
    if (!VEA_SUCCESS(Status) || !LowerDevObj) {
        return Status;
    }

    AudFormatDeviceStrings(Slot, DevNameBuf);
    RtlInitAnsiString(&DevName, DevNameBuf);

    Status = ObioCreateNewDevice(
        DriverObject,
        sizeof(AUDCLS_DEVICE_EXTENSION),
        DevName.Buffer,
        FILE_DEVICE_SOUND,
        &ClassDevObj
    );
    if (!VEA_SUCCESS(Status)) {
        ObDereferenceObject(LowerFileObj);
        return Status;
    }

    DevExt = (PAUDCLS_DEVICE_EXTENSION)ClassDevObj->DeviceExtension;
    RtlZeroMemory(DevExt, sizeof(AUDCLS_DEVICE_EXTENSION));

    KsInitializeSpinlock(&DevExt->StateLock);
    DevExt->DeviceIndex       = Slot;
    DevExt->SelfDeviceObject  = ClassDevObj;
    DevExt->LowerDeviceObject = LowerDevObj;
    DevExt->LowerFileObject   = LowerFileObj;
    DevExt->State             = AUD_STATE_STOPPED;
    DevExt->ClientActive      = FALSE;

    Status = Aud_SendMiniportIoctl(
        DevExt,
        IOCTL_AUDMP_GET_CAPS,
        NULL,
        0,
        &DevExt->Caps,
        sizeof(AUD_MINIPORT_CAPS),
        NULL
    );
    if (!VEA_SUCCESS(Status) || DevExt->Caps.BufferSize == 0 || DevExt->Caps.ChunkSize == 0) {
        DPRINT("AUDCLS: Miniport failed IOCTL_AUDMP_GET_CAPS (0x%08X)\n", Status);
        ObDereferenceObject(LowerFileObj);
        ObioDeleteDevice(ClassDevObj);
        return STATUS_UNSUCCESSFUL;
    }

    DevExt->Format.SampleRate    = (DevExt->Caps.MaxSampleRate >= 44100) ? 44100 : DevExt->Caps.MaxSampleRate;
    DevExt->Format.BitsPerSample = (DevExt->Caps.SupportedBitsMask & AUD_FMT_BIT_16) ? 16 : 8;
    DevExt->Format.Channels      = (DevExt->Caps.MaxChannels >= 2) ? 2 : 1;

    DevExt->Volume.Left  = 100;
    DevExt->Volume.Right = 100;
    DevExt->Volume.Mute  = FALSE;

    Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_SET_FORMAT, &DevExt->Format, sizeof(DevExt->Format), NULL, 0, NULL);
    Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_SET_VOLUME, &DevExt->Volume, sizeof(DevExt->Volume), NULL, 0, NULL);

    DevExt->DeviceReady = TRUE;
    ClassDevObj->Flags &= ~DO_DEVICE_INITIALIZING;
    gAudClsDevices[Slot] = ClassDevObj;

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
Aud_DeviceRemoval(
    IN PDEVICE_INTERFACE_CHANGE_NOTIFICATION Notif,
    IN PVOID Context)
{
#if 0
    ULONG Slot;

    for (Slot = 0; Slot < AUDCLS_MAX_DEVICES; Slot++) {
        PDEVICE_OBJECT DevObj = gAudClsDevices[Slot];
        if (!DevObj) continue;

        PAUDCLS_DEVICE_EXTENSION DevExt = (PAUDCLS_DEVICE_EXTENSION)DevObj->DeviceExtension;
        DevExt->DeviceReady = FALSE;

        if (DevExt->State == AUD_STATE_RUNNING) {
            Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_STOP, NULL, 0, NULL, 0, NULL);
            DevExt->State = AUD_STATE_STOPPED;
        }

        ObioDeleteSymbolicLink(&DevExt->SymbolicLinkName);
        if (DevExt->LowerFileObject) {
            ObDereferenceObject(DevExt->LowerFileObject);
        }
        ObioDeleteDevice(DevObj);
        gAudClsDevices[Slot] = NULL;
    }

    return STATUS_SUCCESS;
#endif
    return STATUS_NOT_IMPLEMENTED;
}

VEASTATUS
VEAPI
Aud_PnpCallback(
    IN PVOID NotifStruct,
    IN PVOID Context
)
{
    PDEVICE_INTERFACE_CHANGE_NOTIFICATION Notif = 
        (PDEVICE_INTERFACE_CHANGE_NOTIFICATION)NotifStruct;
    
    if (IsEqualGUID(&Notif->Event, &GUID_DEVICE_INTERFACE_ARRIVAL))
    {
        return Aud_DeviceArrival(Notif, Context);
    }
    else if (IsEqualGUID(&Notif->Event, &GUID_DEVICE_INTERFACE_REMOVAL))
    {
        return Aud_DeviceRemoval(Notif, Context);
    }

    return STATUS_INVALID_DEVICE_REQUEST;
}

VEASTATUS
VEAPI
DriverEntry(IN PDRIVER_OBJECT DriverObject)
{
    VEASTATUS Status;

    Status = ObioRegisterPlugPlayNotification(
        EventCategoryDeviceInterfaceChange,
        PNPNOTIFY_DEVICE_INTERFACE_INCLUDE_EXISTING_INTERFACES,
        (PVOID)&VEA_GUID_DEVINTERFACE_AUDIO,
        DriverObject,
        Aud_PnpCallback,
        (PVOID)DriverObject,
        &NotificationEntry
    );

    if (!VEA_SUCCESS(Status)) return Status;

    Status = ObioAttachInterruptToThisObject(
        DriverObject,
        Aud_ObIntHandler
    );

    if (!VEA_SUCCESS(Status)) return Status;

    return STATUS_SUCCESS;
}