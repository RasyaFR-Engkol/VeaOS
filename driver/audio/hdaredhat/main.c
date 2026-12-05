/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : HDA Red Hat
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "redhat.h"

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

VEASTATUS
VEAPI
rht_AddDevice(IN PDRIVER_OBJECT DriverObject, IN PDEVICE_OBJECT PhysicalDeviceObject)
{
    PDEVICE_OBJECT Fdo = NULL;
    PRHT_DEVICE_EXTENSION DevExt = NULL;
    VEASTATUS Status;

    DPRINT("HDA-REDHAT: AddDevice for PDO %p\n", PhysicalDeviceObject);

    Status = ObioCreateNewDevice(
        DriverObject,
        sizeof(RHT_DEVICE_EXTENSION),
        NULL,
        FILE_DEVICE_SOUND,
        &Fdo
    );
    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    DevExt = (PRHT_DEVICE_EXTENSION)Fdo->DeviceExtension;
    RtlZeroMemory(DevExt, sizeof(RHT_DEVICE_EXTENSION));

    DevExt->PhysicalDeviceObject = PhysicalDeviceObject;
    DevExt->LowerDeviceObject = ObioAttachObject(Fdo, PhysicalDeviceObject);
    if (!DevExt->LowerDeviceObject) {
        ObioDeleteDevice(Fdo);
        return STATUS_UNSUCCESSFUL;
    }

    Fdo->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
DriverEntry(IN PDRIVER_OBJECT DriverObject)
{
    DriverObject->AddDeviceRoutine = rht_AddDevice;

    return ObioAttachInterruptToThisObject(
        DriverObject,
        rht_ObIntHandler
    );
}

/* EOF */