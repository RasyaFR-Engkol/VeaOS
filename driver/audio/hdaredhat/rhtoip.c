/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : rhtoip.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "redhat.h"

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file rhtoip.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

VEASTATUS
VEAPI
rht_CompleteOip(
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

static
VEASTATUS
rht_StartDevice(
    IN PDEVICE_OBJECT Fdo,
    IN POIP Oip
)
{
    PRHT_DEVICE_EXTENSION DevExt = (PRHT_DEVICE_EXTENSION)Fdo->DeviceExtension;
    HDA_CODEC_INFO CodecInfo;
    VEASTATUS Status;

    /* 1. Ambil info codec & StreamTag dari soundhda.ko PDO */
    RtlZeroMemory(&CodecInfo, sizeof(CodecInfo));
    Status = rht_SendBusIoctl(
        DevExt,
        IOCTL_HDA_GET_CODEC_INFO,
        NULL,
        0,
        &CodecInfo,
        sizeof(CodecInfo),
        NULL
    );
    if (!VEA_SUCCESS(Status)) {
        DPRINT("HDA-REDHAT: Failed IOCTL_HDA_GET_CODEC_INFO (0x%08X)\n", Status);
        return rht_CompleteOip(Oip, Status, 0);
    }

    DevExt->CodecAddress = CodecInfo.CodecAddress;
    DevExt->AfgNid       = CodecInfo.AfgNid;
    DevExt->StreamTag    = CodecInfo.StreamTag;
    DevExt->VendorId     = CodecInfo.VendorId;
    DevExt->DeviceId     = CodecInfo.DeviceId;

    /* 2. Enumerate widget & aktifkan jalur Pin -> DAC */
    Status = rht_EnumerateWidgets(DevExt);
    if (!VEA_SUCCESS(Status)) {
        return rht_CompleteOip(Oip, Status, 0);
    }

    Status = rht_FindOutputPath(DevExt);
    if (!VEA_SUCCESS(Status)) {
        return rht_CompleteOip(Oip, Status, 0);
    }

    Status = rht_SetupOutputPath(DevExt);
    if (!VEA_SUCCESS(Status)) {
        return rht_CompleteOip(Oip, Status, 0);
    }

    DPRINT("HDA-REDHAT: Bound DAC=0x%02X Pin=0x%02X StreamTag=%u\n",
       DevExt->AudioOutputNID, DevExt->PinWidgetNID, DevExt->StreamTag);

    /* 3. Ikat StreamTag dari bus ke DAC + set format default 48kHz 16-bit stereo */
    rht_SendCommand(DevExt, COMMAND_HDA_SET_STREAM_CHAN(
        DevExt->CodecAddress, DevExt->AudioOutputNID, DevExt->StreamTag, 0));
    rht_SendCommand(DevExt, COMMAND_HDA_SET_CONV_FORMAT(
        DevExt->CodecAddress, DevExt->AudioOutputNID, 0x0011));

    rht_SetOutputVolume(DevExt, 100, 100, FALSE);

    DevExt->IsStarted = TRUE;

    /* 4. Publikasikan VEA_GUID_DEVINTERFACE_AUDIO untuk ditangkap audcls.ko */
    RtlInitAnsiString(&DevExt->SymbolicLinkName, NULL);
    Status = ObioRegisterDeviceInterface(
        DevExt->PhysicalDeviceObject,
        &VEA_GUID_DEVINTERFACE_AUDIO,
        NULL,
        &DevExt->SymbolicLinkName
    );
    if (VEA_SUCCESS(Status)) {
        ObioSetDeviceInterfaceState(&DevExt->SymbolicLinkName, TRUE);
        DPRINT("HDA-REDHAT: Interface enabled: %s\n", DevExt->SymbolicLinkName.Buffer);
    }

    return rht_CompleteOip(Oip, STATUS_SUCCESS, 0);
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
rht_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PRHT_DEVICE_EXTENSION DevExt = (PRHT_DEVICE_EXTENSION)Fdo->DeviceExtension;
    POIP_STACK Stack = ObioGetCurrentOipStackLocation(Oip);

    switch (Stack->MajorFunction)
    {
        case OIP_MJ_PNP:
        {
            if (Stack->MinorFunction == OIP_MN_START_DEVICE) {
                return rht_StartDevice(Fdo, Oip);
            }
            ObioSkipCurrentOipStackLocation(Oip);
            return ObioCallObject(DevExt->LowerDeviceObject, Oip);
        }

        case OIP_MJ_CREATE:
        case OIP_MJ_CLOSE:
        case OIP_MJ_POWER:
            return rht_CompleteOip(Oip, STATUS_SUCCESS, 0);

        case OIP_MJ_INTERNAL_DEVICE_CTL:
        case OIP_MJ_DEVICE_CONTROL:
        {
            ULONG Code = Stack->Parameters.DeviceControl.IoControlCode;
            ULONG InLen = Stack->Parameters.DeviceControl.InputBufferLength;
            ULONG OutLen = Stack->Parameters.DeviceControl.OutputBufferLength;
            PVOID SysBuf = Oip->AssociatedOip.SystemBuffer;

            if (!DevExt->IsStarted) {
                return rht_CompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
            }

            if (Code == IOCTL_AUDMP_GET_CAPS)
            {
                if (OutLen < sizeof(AUD_MINIPORT_CAPS) || !SysBuf) {
                    return rht_CompleteOip(Oip, STATUS_BUFFER_TOO_SMALL, 0);
                }

                PAUD_MINIPORT_CAPS Caps = (PAUD_MINIPORT_CAPS)SysBuf;
                RtlZeroMemory(Caps, sizeof(AUD_MINIPORT_CAPS));
                Caps->BufferSize        = 16384;
                Caps->ChunkSize         = 2048;
                Caps->MinSampleRate     = 8000;
                Caps->MaxSampleRate     = 192000;
                Caps->MaxChannels       = 2;
                Caps->SupportedBitsMask = AUD_FMT_BIT_8 | AUD_FMT_BIT_16 |
                                          AUD_FMT_BIT_20 | AUD_FMT_BIT_24 | AUD_FMT_BIT_32;
                RtlCopyMemory(Caps->HardwareName, "QEMU Red Hat HDA", 17);

                return rht_CompleteOip(Oip, STATUS_SUCCESS, sizeof(AUD_MINIPORT_CAPS));
            }
            else if (Code == IOCTL_AUDMP_SET_VOLUME)
            {
                if (InLen < sizeof(AUD_VOLUME_PARAMS) || !SysBuf) {
                    return rht_CompleteOip(Oip, STATUS_BUFFER_TOO_SMALL, 0);
                }
                PAUD_VOLUME_PARAMS Vol = (PAUD_VOLUME_PARAMS)SysBuf;
                VEASTATUS St = rht_SetOutputVolume(DevExt, Vol->Left, Vol->Right, Vol->Mute);
                return rht_CompleteOip(Oip, St, 0);
            }
            else if (Code == IOCTL_AUDMP_SET_FORMAT)
            {
                if (InLen < sizeof(AUD_FORMAT_PARAMS) || !SysBuf) {
                    return rht_CompleteOip(Oip, STATUS_BUFFER_TOO_SMALL, 0);
                }

                USHORT EncodedFmt = 0;
                VEASTATUS St = rht_SendBusIoctl(
                    DevExt,
                    IOCTL_HDA_SET_FORMAT,
                    SysBuf,
                    sizeof(AUD_FORMAT_PARAMS),
                    &EncodedFmt,
                    sizeof(USHORT),
                    NULL
                );
                if (VEA_SUCCESS(St)) {
                    rht_SendCommand(DevExt, COMMAND_HDA_SET_CONV_FORMAT(
                        DevExt->CodecAddress, DevExt->AudioOutputNID, EncodedFmt));
                }
                return rht_CompleteOip(Oip, St, 0);
            }

            /* START, STOP, REGISTER_EVENT, GET_POSITION, WRITE_BUFFER forward to soundhda.ko */
            {
                ULONG Info = 0;
                VEASTATUS St = rht_SendBusIoctl(
                    DevExt,
                    Code,
                    (InLen > 0) ? SysBuf : NULL,
                    InLen,
                    (OutLen > 0) ? SysBuf : NULL,
                    OutLen,
                    &Info
                );

                return rht_CompleteOip(Oip, St, Info);
            }
        }
    }

    return rht_CompleteOip(Oip, STATUS_NOT_SUPPORTED, 0);
}

/* EOF */