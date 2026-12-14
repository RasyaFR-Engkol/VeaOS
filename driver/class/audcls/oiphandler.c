/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : oiphandler.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Audio OIP Handler
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "audcls.h"

/* Revision History ------------------------------------------------------
 * DATE       : 02-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file oiphandler.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
VEASTATUS
Aud_CompleteOip(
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
ULONG
Aud_CalcAvailableBytes(
    IN PAUDCLS_DEVICE_EXTENSION DevExt,
    IN ULONG PlayOffset
)
{
    ULONG BufSize = DevExt->Caps.BufferSize;
    ULONG Queued;

    if (BufSize <= 4) {
        return 0;
    }

    if (DevExt->WriteOffset >= PlayOffset) {
        Queued = DevExt->WriteOffset - PlayOffset;
    } else {
        Queued = (BufSize - PlayOffset) + DevExt->WriteOffset;
    }

    return (BufSize > Queued + 4) ? (BufSize - Queued - 4) : 0;
}

static
VEASTATUS
Aud_SendWriteChunk(
    IN PAUDCLS_DEVICE_EXTENSION DevExt,
    IN ULONG Offset,
    IN PUCHAR Data,
    IN ULONG Length
)
{
    ULONG PktSize = FIELD_OFFSET(AUD_WRITE_PACKET, Data) + Length;
    PAUD_WRITE_PACKET Pkt;
    VEASTATUS Status;

    Pkt = (PAUD_WRITE_PACKET)UlAllocatePoolWithTag(NonPagedPool, PktSize, AUDCLS_TAG);
    if (!Pkt) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Pkt->Offset = Offset;
    Pkt->Length = Length;
    RtlCopyMemory(Pkt->Data, Data, Length);

    Status = Aud_SendMiniportIoctl(
        DevExt,
        IOCTL_AUDMP_WRITE_BUFFER,
        Pkt,
        PktSize,
        NULL,
        0,
        NULL
    );

    UlFreePoolWithTag(Pkt, AUDCLS_TAG);
    return Status;
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
Aud_WritePcmRingBuffer(
    IN PAUDCLS_DEVICE_EXTENSION DevExt, 
    IN PUCHAR PcmData, 
    IN ULONG Length, 
    OUT PULONG BytesWritten)
{
    AUD_MINIPORT_POSITION MpPos;
    ULONG BufSize, Avail, ToWrite, FirstPart, SecondPart;
    VEASTATUS Status;

    if (!DevExt || !PcmData || !BytesWritten) {
        return STATUS_INVALID_PARAMETER;
    }

    *BytesWritten = 0;
    if (Length == 0) {
        return STATUS_SUCCESS;
    }

    RtlZeroMemory(&MpPos, sizeof(MpPos));
    Status = Aud_SendMiniportIoctl(
        DevExt,
        IOCTL_AUDMP_GET_POSITION,
        NULL,
        0,
        &MpPos,
        sizeof(MpPos),
        NULL
    );
    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    BufSize = DevExt->Caps.BufferSize;
    Avail = Aud_CalcAvailableBytes(DevExt, MpPos.PlayOffset);
    if (Avail == 0) {
        return STATUS_SUCCESS;
    }

    ToWrite = (Length < Avail) ? Length : Avail;
    FirstPart = BufSize - DevExt->WriteOffset;
    if (FirstPart > ToWrite) {
        FirstPart = ToWrite;
    }

    Status = Aud_SendWriteChunk(DevExt, DevExt->WriteOffset, PcmData, FirstPart);
    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    SecondPart = ToWrite - FirstPart;
    if (SecondPart > 0) {
        Status = Aud_SendWriteChunk(DevExt, 0, PcmData + FirstPart, SecondPart);
        if (!VEA_SUCCESS(Status)) {
            DevExt->WriteOffset = (DevExt->WriteOffset + FirstPart) % BufSize;
            *BytesWritten = FirstPart;
            return Status;
        }
    }

    DevExt->WriteOffset = (DevExt->WriteOffset + ToWrite) % BufSize;
    *BytesWritten = ToWrite;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
Aud_ObIntHandler(
    IN PVOID Object,
    IN POIP Oip
)
{
    PDEVICE_OBJECT DevObj = (PDEVICE_OBJECT)Object;
    PAUDCLS_DEVICE_EXTENSION DevExt = (PAUDCLS_DEVICE_EXTENSION)DevObj->DeviceExtension;
    POIP_STACK Stack = ObioGetCurrentOipStackLocation(Oip);
    VEASTATUS Status = STATUS_NOT_SUPPORTED;
    ULONG_PTR Information = 0;

    if (!DevExt || !DevExt->DeviceReady) {
        return Aud_CompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
    }

    switch (Stack->MajorFunction)
    {
        case OIP_MJ_CREATE:
        {
            if (DevExt->ClientActive) {
                DPRINT("[AUDCLS] Client Active\n");
                Status = STATUS_DEVICE_BUSY;
            } else {
                DevExt->ClientActive = TRUE;
                DevExt->WriteOffset  = 0;
                Status = STATUS_SUCCESS;
            }
            break;
        }

        case OIP_MJ_CLEANUP:
        case OIP_MJ_CLOSE:
        {
            if (DevExt->State != AUD_STATE_STOPPED) {
                Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_STOP, NULL, 0, NULL, 0, NULL);
                DevExt->State = AUD_STATE_STOPPED;
            }
            DevExt->WriteOffset  = 0;
            DevExt->ClientActive = FALSE;
            Status = STATUS_SUCCESS;
            break;
        }

        case OIP_MJ_WRITE:
        {
            ULONG InLen = Stack->Parameters.ReadWrite.Length;
            PVOID SysBuf = Oip->AssociatedOip.SystemBuffer;
            ULONG Written = 0;

            if (!SysBuf && InLen > 0) {
                Status = STATUS_INVALID_PARAMETER;
                break;
            }

            Status = Aud_WritePcmRingBuffer(DevExt, (PUCHAR)SysBuf, InLen, &Written);
            Information = Written;
            break;
        }

        case OIP_MJ_DEVICE_CONTROL:
        case OIP_MJ_INTERNAL_DEVICE_CTL:
        {
            ULONG Code   = Stack->Parameters.DeviceControl.IoControlCode;
            ULONG InLen  = Stack->Parameters.DeviceControl.InputBufferLength;
            ULONG OutLen = Stack->Parameters.DeviceControl.OutputBufferLength;
            PVOID SysBuf = Oip->AssociatedOip.SystemBuffer;

            switch (Code)
            {
                case IOCTL_AUDCLS_GET_CAPS:
                {
                    if (OutLen < sizeof(AUD_MINIPORT_CAPS) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }
                    RtlCopyMemory(SysBuf, &DevExt->Caps, sizeof(AUD_MINIPORT_CAPS));
                    Information = sizeof(AUD_MINIPORT_CAPS);
                    Status = STATUS_SUCCESS;
                    break;
                }

                case IOCTL_AUDCLS_SET_FORMAT:
                {
                    if (InLen < sizeof(AUD_FORMAT_PARAMS) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }
                    if (DevExt->State == AUD_STATE_RUNNING) {
                        DPRINT("[AUDCLS] AUDIO State running\n");
                        Status = STATUS_DEVICE_BUSY;
                        break;
                    }

                    Status = Aud_SendMiniportIoctl(
                        DevExt,
                        IOCTL_AUDMP_SET_FORMAT,
                        SysBuf,
                        sizeof(AUD_FORMAT_PARAMS),
                        NULL,
                        0,
                        NULL
                    );
                    if (VEA_SUCCESS(Status)) {
                        RtlCopyMemory(&DevExt->Format, SysBuf, sizeof(AUD_FORMAT_PARAMS));
                        DevExt->WriteOffset = 0;
                    }
                    break;
                }

                case IOCTL_AUDCLS_SET_STATE:
                {
                    AUD_STREAM_STATE NewState;

                    if (InLen < sizeof(AUD_STREAM_STATE) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }

                    NewState = *(PAUD_STREAM_STATE)SysBuf;
                    if (NewState == DevExt->State) {
                        Status = STATUS_SUCCESS;
                        break;
                    }

                    if (NewState == AUD_STATE_RUNNING) {
                        Status = Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_START, NULL, 0, NULL, 0, NULL);
                        if (VEA_SUCCESS(Status)) {
                            DevExt->State = AUD_STATE_RUNNING;
                        }
                    } else if (NewState == AUD_STATE_PAUSED) {
                        Status = Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_STOP, NULL, 0, NULL, 0, NULL);
                        if (VEA_SUCCESS(Status)) {
                            DevExt->State = AUD_STATE_PAUSED;
                        }
                    } else if (NewState == AUD_STATE_STOPPED) {
                        AUD_MINIPORT_POSITION MpPos;
                        ULONG StopOffset = DevExt->WriteOffset;
                        VEASTATUS PositionStatus;

                        RtlZeroMemory(&MpPos, sizeof(MpPos));
                        Status = Aud_SendMiniportIoctl(
                            DevExt,
                            IOCTL_AUDMP_GET_POSITION,
                            NULL,
                            0,
                            &MpPos,
                            sizeof(MpPos),
                            NULL
                        );
                        if (!VEA_SUCCESS(Status)) {
                            break;
                        }

                        if (DevExt->Caps.BufferSize > 0) {
                            StopOffset = MpPos.PlayOffset % DevExt->Caps.BufferSize;
                        }

                        Status = Aud_SendMiniportIoctl(DevExt, IOCTL_AUDMP_STOP, NULL, 0, NULL, 0, NULL);
                        if (VEA_SUCCESS(Status)) {
                            DevExt->State = AUD_STATE_STOPPED;
                            RtlZeroMemory(&MpPos, sizeof(MpPos));
                            PositionStatus = Aud_SendMiniportIoctl(
                                DevExt,
                                IOCTL_AUDMP_GET_POSITION,
                                NULL,
                                0,
                                &MpPos,
                                sizeof(MpPos),
                                NULL
                            );
                            if (VEA_SUCCESS(PositionStatus) && DevExt->Caps.BufferSize > 0) {
                                StopOffset = MpPos.PlayOffset % DevExt->Caps.BufferSize;
                            } else if (!VEA_SUCCESS(PositionStatus)) {
                                DPRINT("AUDCLS: GET_POSITION after STOP failed: 0x%08X\n",
                                       PositionStatus);
                            }
                            DevExt->WriteOffset = StopOffset;
                        }
                    } else {
                        Status = STATUS_INVALID_PARAMETER;
                    }

                    DPRINT("AUDCLS: SET_STATE %u -> Status=0x%08X (WriteOffset=%u)\n",
                        NewState, Status, DevExt->WriteOffset);
                    break;
                }

                case IOCTL_AUDCLS_SET_VOLUME:
                {
                    if (InLen < sizeof(AUD_VOLUME_PARAMS) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }

                    Status = Aud_SendMiniportIoctl(
                        DevExt,
                        IOCTL_AUDMP_SET_VOLUME,
                        SysBuf,
                        sizeof(AUD_VOLUME_PARAMS),
                        NULL,
                        0,
                        NULL
                    );
                    if (VEA_SUCCESS(Status)) {
                        RtlCopyMemory(&DevExt->Volume, SysBuf, sizeof(AUD_VOLUME_PARAMS));
                    }
                    break;
                }

                case IOCTL_AUDCLS_GET_VOLUME:
                {
                    if (OutLen < sizeof(AUD_VOLUME_PARAMS) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }
                    RtlCopyMemory(SysBuf, &DevExt->Volume, sizeof(AUD_VOLUME_PARAMS));
                    Information = sizeof(AUD_VOLUME_PARAMS);
                    Status = STATUS_SUCCESS;
                    break;
                }

                case IOCTL_AUDCLS_REGISTER_EVENT:
                {
                    if (InLen < sizeof(HANDLE) || !SysBuf) {
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }

                    Status = Aud_SendMiniportIoctl(
                        DevExt,
                        IOCTL_AUDMP_REGISTER_EVENT,
                        SysBuf,
                        sizeof(HANDLE),
                        NULL,
                        0,
                        NULL
                    );

                    DPRINT("AUDCLS:Status=0x%08X (WriteOffset=%u)\n",
                       Status, DevExt->WriteOffset);
                    break;
                }

                case IOCTL_AUDCLS_GET_POSITION:
                {
                    AUD_MINIPORT_POSITION MpPos;
                    PAUDCLS_POSITION OutPos;

                    if (OutLen < sizeof(AUDCLS_POSITION) || !SysBuf) {
                        DPRINT("AUDCLS GET_POSITION buffer too small: OutLen=%u Required=%u SystemBuffer=%p\n",
                               OutLen, (ULONG)sizeof(AUDCLS_POSITION), SysBuf);
                        Status = STATUS_BUFFER_TOO_SMALL;
                        break;
                    }

                    RtlZeroMemory(&MpPos, sizeof(MpPos));
                    Status = Aud_SendMiniportIoctl(
                        DevExt,
                        IOCTL_AUDMP_GET_POSITION,
                        NULL,
                        0,
                        &MpPos,
                        sizeof(MpPos),
                        NULL
                    );
                    if (VEA_SUCCESS(Status)) {
                        OutPos = (PAUDCLS_POSITION)SysBuf;
                        OutPos->PlayOffset      = MpPos.PlayOffset;
                        OutPos->WriteOffset     = DevExt->WriteOffset;
                        OutPos->AvailableBytes  = Aud_CalcAvailableBytes(DevExt, MpPos.PlayOffset);
                        OutPos->BufferSize      = MpPos.BufferSize;
                        OutPos->ChunkSize       = MpPos.ChunkSize;
                        OutPos->CompletedChunks = MpPos.CompletedChunks;
                        OutPos->State           = DevExt->State;
                        Information = sizeof(AUDCLS_POSITION);
                    }
                    break;
                }

                case IOCTL_AUDCLS_WRITE_PCM:
                {
                    ULONG Written = 0;

                    if (!SysBuf && InLen > 0) {
                        Status = STATUS_INVALID_PARAMETER;
                        break;
                    }

                    Status = Aud_WritePcmRingBuffer(DevExt, (PUCHAR)SysBuf, InLen, &Written);
                    Information = Written;
                    break;
                }

                default:
                {
                    Status = STATUS_INVALID_DEVICE_REQUEST;
                    break;
                }
            }
            break;
        }

        default:
        {
            Status = STATUS_NOT_IMPLEMENTED;
            break;
        }
    }

    return Aud_CompleteOip(Oip, Status, Information);
}