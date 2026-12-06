/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : hdadispatcher.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 10-2026 til FOREVER ------------------------------- */

#include <veaddk.h>
#include <ddk/auddi.h>
#include "hdaheader.h"
#include "hdaioctl.h"

/* Revision History ------------------------------------------------------
 * DATE       : 02-10-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file hdadispatcher.c
 * --------------------------------------------------------------------- */

static CHAR
HdaHexDigit(IN ULONG Val)
{
    Val &= 0xF;
    return (Val < 10) ? (CHAR)('0' + Val) : (CHAR)('A' + (Val - 10));
}

static PCHAR
HdaBuildCodecHardwareId(IN USHORT VendorId, IN USHORT DeviceId)
{
    const CHAR Template[] = "HDAUDIO/FUNC_01&VEN_0000&DEV_0000";
    PCHAR IdBuf = (PCHAR)UlAllocatePoolWithTag(NonPagedPool, sizeof(Template) + 1, TAG_OBIO);
    ULONG i;

    if (!IdBuf) return NULL;
    for (i = 0; i < sizeof(Template); i++) IdBuf[i] = Template[i];
    IdBuf[sizeof(Template)] = '\0';

    IdBuf[20] = HdaHexDigit(VendorId >> 12);
    IdBuf[21] = HdaHexDigit(VendorId >> 8);
    IdBuf[22] = HdaHexDigit(VendorId >> 4);
    IdBuf[23] = HdaHexDigit(VendorId);

    IdBuf[29] = HdaHexDigit(DeviceId >> 12);
    IdBuf[30] = HdaHexDigit(DeviceId >> 8);
    IdBuf[31] = HdaHexDigit(DeviceId >> 4);
    IdBuf[32] = HdaHexDigit(DeviceId);

    return IdBuf;
}

VEASTATUS
VEAPI
HDACompleteOip(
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

VEASTATUS
VEAPI
HDAPdoDispatch(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Pdo = (PDEVICE_OBJECT)Object;
    PHDA_PDO_EXTENSION PdoExt = (PHDA_PDO_EXTENSION)Pdo->DeviceExtension;
    PDEVICE_OBJECT Fdo = PdoExt->ParentFdo;
    PHDA_DEVICE_EXTENSION FdoExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;
    VEASTATUS Status = STATUS_NOT_SUPPORTED;
    ULONG Information = 0;

    switch (OipStack->MajorFunction)
    {
        case OIP_MJ_PNP:
        {
            switch (OipStack->MinorFunction)
            {
                case OIP_MN_START_DEVICE:
                case OIP_MN_QUERY_CAPABILITIES:
                    Status = STATUS_SUCCESS;
                    break;

                case OIP_MN_QUERY_ID:
                {
                    switch (OipStack->Parameters.QueryId.IdType)
                    {
                        case BusQueryDeviceID:
                        case BusQueryHardwareIDs:
                        {
                            PCHAR HwId = HdaBuildCodecHardwareId(PdoExt->VendorId, PdoExt->DeviceId);
                            if (!HwId) {
                                Status = STATUS_INSUFFICIENT_RESOURCES;
                            } else {
                                Information = (ULONG_PTR)HwId;
                                Status = STATUS_SUCCESS;
                            }
                            break;
                        }

                        case BusQueryInstanceID:
                        {
                            PCHAR InstId = (PCHAR)UlAllocatePoolWithTag(NonPagedPool, 4, TAG_OBIO);
                            if (!InstId) {
                                Status = STATUS_INSUFFICIENT_RESOURCES;
                            } else {
                                InstId[0] = HdaHexDigit(PdoExt->CodecAddress >> 4);
                                InstId[1] = HdaHexDigit(PdoExt->CodecAddress);
                                InstId[2] = '\0';
                                InstId[3] = '\0';
                                Information = (ULONG_PTR)InstId;
                                Status = STATUS_SUCCESS;
                            }
                            break;
                        }

                        default:
                            Status = STATUS_NOT_SUPPORTED;
                            break;
                    }
                    break;
                }

                default:
                    Status = STATUS_NOT_SUPPORTED;
                    break;
            }
            break;
        }

        case OIP_MJ_INTERNAL_DEVICE_CTL:
        case OIP_MJ_DEVICE_CONTROL:
        {
            ULONG Code = OipStack->Parameters.DeviceControl.IoControlCode;
            ULONG InLen = OipStack->Parameters.DeviceControl.InputBufferLength;
            ULONG OutLen = OipStack->Parameters.DeviceControl.OutputBufferLength;
            PVOID SysBuf = Oip->AssociatedOip.SystemBuffer;

            if (Code == IOCTL_HDA_SEND_VERB)
            {
                if (InLen < sizeof(HDA_VERB_TRANSACTION) || OutLen < sizeof(HDA_VERB_TRANSACTION) || !SysBuf) {
                    Status = STATUS_BUFFER_TOO_SMALL;
                } else {
                    PHDA_VERB_TRANSACTION Tx = (PHDA_VERB_TRANSACTION)SysBuf;
                    Tx->Response = HDASendCommand(FdoExt, Tx->Command);
                    Information = sizeof(HDA_VERB_TRANSACTION);
                    Status = (Tx->Response == 0xFFFFFFFF) ? STATUS_UNSUCCESSFUL : STATUS_SUCCESS;
                }
                break;
            }
            else if (Code == IOCTL_HDA_GET_CODEC_INFO)
            {
                if (OutLen < sizeof(HDA_CODEC_INFO) || !SysBuf) {
                    Status = STATUS_BUFFER_TOO_SMALL;
                } else {
                    PHDA_CODEC_INFO Info = (PHDA_CODEC_INFO)SysBuf;
                    RtlZeroMemory(Info, sizeof(HDA_CODEC_INFO));
                    Info->CodecAddress = PdoExt->CodecAddress;
                    Info->AfgNid       = PdoExt->AfgNid;
                    Info->StreamTag    = FdoExt->StreamTag;
                    Info->VendorId     = PdoExt->VendorId;
                    Info->DeviceId     = PdoExt->DeviceId;
                    Information = sizeof(HDA_CODEC_INFO);
                    Status = STATUS_SUCCESS;
                }
                break;
            }

            /* Stream IOCTLs (START, STOP, REGISTER_EVENT, GET_POSITION, WRITE_BUFFER, SET_FORMAT) */
            /* HDAOipMjDevCtl completes locally; don't complete this OIP twice. */
            return HDAOipMjDevCtl(Fdo, Oip, OipStack);
        }

        case OIP_MJ_CREATE:
        case OIP_MJ_CLOSE:
            Status = STATUS_SUCCESS;
            break;

        default:
            Status = STATUS_NOT_SUPPORTED;
            break;
    }

    return HDACompleteOip(Oip, Status, Information);
}

VEASTATUS
VEAPI
HDAOipMjCreate(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PHDA_DEVICE_EXTENSION DevExt;

    if (!Fdo || !Fdo->DeviceExtension) {
        return HDACompleteOip(Oip, STATUS_INVALID_PARAMETER, 0);
    }

    DevExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;

    if (!DevExt->IsStarted) {
        return HDACompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
    }

    /* Tolak jika sudah ada handle usermode yang aktif memakai stream */
    if (DevExt->UserModeActive) {
        DPRINT("[SOUNDHDA] DEVICE IS BUSY. UserModeActive: %d\n", DevExt->UserModeActive);
        return HDACompleteOip(Oip, STATUS_DEVICE_BUSY, 0);
    }

    /* Bersihkan sisa sampel lama di ring buffer sebelum dipakai */
    if (DevExt->StreamBuffer && DevExt->StreamBufferSize > 0) {
        RtlZeroMemory(DevExt->StreamBuffer, DevExt->StreamBufferSize);
    }

    DevExt->UserModeActive = TRUE;

    return HDACompleteOip(Oip, STATUS_SUCCESS, 0);
}

VEASTATUS
VEAPI
HDAOipMjClose(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PHDA_DEVICE_EXTENSION DevExt;

    if (!Fdo || !Fdo->DeviceExtension) {
        return HDACompleteOip(Oip, STATUS_INVALID_PARAMETER, 0);
    }

    DevExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;

    if (DevExt->StreamRunning) {
        HDAStopOutputStream(DevExt);
    }

    HDASetBufferedEvent(DevExt, NULL);

    if (DevExt->StreamBuffer && DevExt->StreamBufferSize > 0) {
        RtlZeroMemory(DevExt->StreamBuffer, DevExt->StreamBufferSize);
    }

    DevExt->UserModeActive = FALSE;

    return HDACompleteOip(Oip, STATUS_SUCCESS, 0);
}

VEASTATUS
VEAPI
HDAStartDevice(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PHDA_DEVICE_EXTENSION DevExt;
    POIP ResourceOip = NULL;
    POIP RequiredOip = NULL;
    POIP_STACK NextStack = NULL;
    POBIO_RESOURCE_LIST ResourceList = NULL;
    POBIO_REQUIRED_RESOURCES_LIST_EX RequiredList = NULL;
    POBIO_RESOURCE_DESCRIPTOR Desc = NULL;
    POBJECT_HEADER ObjectHeader;
    VEASTATUS Status;
    ULONG i, Timeout, Gctl;
    ULONG BusNumber, SlotNumber, DeviceNumber, FunctionNumber;
    ULONG ConfigAddress, Cmd;
    PDEVICE_OBJECT CodecPdo = NULL;
    PHDA_PDO_EXTENSION PdoExt = NULL;

    if (!Fdo || !Fdo->DeviceExtension) {
        return HDACompleteOip(Oip, STATUS_INVALID_PARAMETER, 0);
    }

    DevExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;

    ResourceOip = ObioAllocateOip(1);
    if (!ResourceOip) {
        DPRINT("HDA: Failed to allocate Resource OIP\n");
        return HDACompleteOip(Oip, STATUS_INSUFFICIENT_RESOURCES, 0);
    }

    NextStack = ResourceOip->CurrentStackLocation - 1;
    NextStack->MajorFunction = OIP_MJ_PNP;
    NextStack->MinorFunction = OIP_MN_QUERY_RESOURCES;

    Status = ObioGoInterruptObject(DevExt->LowerDeviceObject, ResourceOip);

    if (!VEA_SUCCESS(Status) || !VEA_SUCCESS(ResourceOip->StatusInformation.Status)) {
        DPRINT("HDA: Lower device failed OIP_MN_QUERY_RESOURCE (Status: 0x%X)\n", Status);
        UlFreePoolWithTag(ResourceOip, TAG_OB_OIP);
        
        return HDACompleteOip(Oip, STATUS_UNSUCCESSFUL, 0);
    }

    ResourceList = (POBIO_RESOURCE_LIST)ResourceOip->StatusInformation.Information;
    if (!ResourceList) {
        DPRINT("HDA: Bus driver returned NULL resource list!\n");
        UlFreePoolWithTag(ResourceOip, OB_OIP_TAG);

        return HDACompleteOip(Oip, STATUS_UNSUCCESSFUL, 0);
    }

    DPRINT("HDA: Resource list %p, count %u\n", ResourceList, ResourceList->Count);
    for (i = 0; i < ResourceList->Count; i++)
    {
        Desc = &ResourceList->Descriptors[i];

        DPRINT("HDA: Resource[%u] type=%u raw length=%08X\n",
               i, Desc->Type, Desc->Memory.Length);
        if (Desc->Type == OBIO_RESOURCE_TYPE_MEMORY) // MMIO / BAR
        {
            PHYSICAL_ADDRESS Bar0Phy = Desc->Memory.Base;
            ULONG Bar0Length = Desc->Memory.Length;

            if (Bar0Length == 0)
            {
                DPRINT("HDA: Rejecting zero-length memory resource\n");
                continue;
            }

                 DPRINT("HDA: BAR0 Physical Base: 0x%08X, Length: 0x%08X\n",
                     Bar0Phy.LowPart, Bar0Length);

            // Map physical BAR0 ke Virtual Memory Kernel (Wajib NonCached!)
            DevExt->HdaMMIOBase = (PUCHAR)MmMapIoSpace(
                (ULONG)Bar0Phy.QuadPart,
                Bar0Length,
                MmNonCached
            );

            if (!DevExt->HdaMMIOBase) {
                DPRINT("HDA: Failed to map MMIO space for BAR0!\n");
                break;
            }

            DevExt->HdaMmioLength = Bar0Length;
        }
        else if (Desc->Type == OBIO_RESOURCE_TYPE_INTERRUPT)
        {
            DevExt->InterruptVector = Desc->Interrupt.Vector;
            DPRINT("HDA: Assigned Interrupt Vector: %u\n", DevExt->InterruptVector);
        }
    }

    UlFreePoolWithTag(ResourceList, TAG_OBIO);
    UlFreePoolWithTag(ResourceOip, OB_OIP_TAG);

    if (!DevExt->HdaMMIOBase) {
        DPRINT("HDA: BAR0 MMIO was not mapped properly!\n");
        return HDACompleteOip(Oip, STATUS_UNSUCCESSFUL, 0);
    }

    DPRINT("HDA: Resources Acquired\n");

    ObjectHeader = OBJECT_TO_OBJECT_HEADER(Fdo);
    RequiredOip = ObioAllocateOip(ObjectHeader->StackDepth);
    if (!RequiredOip) {
        DPRINT("HDA: Failed to allocate resource requirements OIP\n");
        return HDACompleteOip(Oip, STATUS_INSUFFICIENT_RESOURCES, 0);
    }

    NextStack = ObioGetNextOipStackLocation(RequiredOip);
    NextStack->MajorFunction = OIP_MJ_PNP;
    NextStack->MinorFunction = OIP_MN_QUERY_RESOURCE_REQUIREMENTS;

    Status = ObioGoInterruptObject(DevExt->LowerDeviceObject, RequiredOip);
    if (!VEA_SUCCESS(Status) ||
        !VEA_SUCCESS(RequiredOip->StatusInformation.Status)) {
        DPRINT("HDA: Lower device failed resource requirements query (0x%X)\n", Status);
        UlFreePoolWithTag(RequiredOip, OB_OIP_TAG);
        return HDACompleteOip(Oip, STATUS_UNSUCCESSFUL, 0);
    }

    RequiredList = (POBIO_REQUIRED_RESOURCES_LIST_EX)
        RequiredOip->StatusInformation.Information;
    if (!RequiredList || !RequiredList->AlternativeLists) {
        DPRINT("HDA: HCT returned no PCI location requirements\n");
        if (RequiredList) UlFreePoolWithTag(RequiredList, TAG_OBIO);
        UlFreePoolWithTag(RequiredOip, OB_OIP_TAG);
        return HDACompleteOip(Oip, STATUS_NOT_FOUND, 0);
    }

    BusNumber = RequiredList->BusNumber;
    SlotNumber = RequiredList->SlotNumber;
    UlFreePoolWithTag(RequiredList, TAG_OBIO);
    UlFreePoolWithTag(RequiredOip, OB_OIP_TAG);

    DeviceNumber = SlotNumber & 0x1F;
    FunctionNumber = (SlotNumber >> 5) & 0x07;
    if (BusNumber > 0xFF || DeviceNumber >= 32 || FunctionNumber >= 8) {
        DPRINT("HDA: HCT returned invalid PCI location %u:%u.%u\n",
               BusNumber, DeviceNumber, FunctionNumber);
        return HDACompleteOip(Oip, STATUS_INVALID_PARAMETER, 0);
    }

    ConfigAddress = 0x80000000UL | (BusNumber << 16) |
                    (DeviceNumber << 11) | (FunctionNumber << 8) | 0x04;

    WRITE_PORT_ULONG((PULONG)0xCF8, ConfigAddress);
    Cmd = READ_PORT_ULONG((PULONG)0xCFC);
    Cmd = (Cmd & 0x0000FFFF) | 0x0006;      /* Memory Space + Bus Master; jangan tulis balik bit Status */
    WRITE_PORT_ULONG((PULONG)0xCF8, ConfigAddress);
    WRITE_PORT_ULONG((PULONG)0xCFC, Cmd);

    WRITE_PORT_ULONG((PULONG)0xCF8, ConfigAddress);
    DPRINT("HDA: PCI CMD readback = %04X\n", READ_PORT_ULONG((PULONG)0xCFC) & 0xFFFF);

    if (DevExt->InterruptVector == 0) {
        ULONG Reg;
        WRITE_PORT_ULONG((PULONG)0xCF8,
                         (ConfigAddress & ~0xFCUL) | 0x3CUL);
        Reg = READ_PORT_ULONG((PULONG)0xCFC);
        DPRINT("HDA: PCI IntLine=%u IntPin=%u\n", Reg & 0xFF, (Reg >> 8) & 0xFF);
        if (((Reg >> 8) & 0xFF) != 0 && (Reg & 0xFF) != 0xFF) {
            DevExt->InterruptVector = Reg & 0xFF;
        }
    }

    Status = HDAResetController(DevExt);
    if (!VEA_SUCCESS(Status)) {
        DPRINT("HDA: Failed to reset HDA controller!\n");
        return HDACompleteOip(Oip, Status, 0);
    }

    Status = HDAInitCorbRirb(DevExt);
    if (!VEA_SUCCESS(Status)) {
        DPRINT("HDA: Failed to initialize CORB/RIRB!\n");
        return HDACompleteOip(Oip, Status, 0);
    }

    Status = HDAProbeCodecs(DevExt);
    if (!VEA_SUCCESS(Status)) {
        DPRINT("HDA: Codec probing failed!\n");
        return HDACompleteOip(Oip, Status, 0);
    }

    Status = HDASetupOutputStream(DevExt);
    if (!VEA_SUCCESS(Status)) {
        return HDACompleteOip(Oip, Status, 0);
    }

    Status = HDAConnectInterrupt(DevExt);
    if (VEA_SUCCESS(Status)) {
        HDAEnableInterrupts(DevExt);
    } else {
        DPRINT("HDA: Interrupt not connected (0x%X), polling only\n", Status);
    }

    Status = ObioCreateNewDevice(
        Fdo->DriverObject,
        sizeof(HDA_PDO_EXTENSION),
        NULL,
        FILE_DEVICE_SOUND,
        &CodecPdo
    );
    if (VEA_SUCCESS(Status) && CodecPdo) {
        PdoExt = (PHDA_PDO_EXTENSION)CodecPdo->DeviceExtension;
        RtlZeroMemory(PdoExt, sizeof(HDA_PDO_EXTENSION));
        PdoExt->IsChildPdo   = TRUE;
        PdoExt->ParentFdo    = Fdo;
        PdoExt->CodecAddress = DevExt->PrimaryCodecAddress;
        PdoExt->AfgNid       = DevExt->AfgNid;
        PdoExt->VendorId     = DevExt->VendorId;
        PdoExt->DeviceId     = DevExt->DeviceId;

        CodecPdo->Flags &= ~DO_DEVICE_INITIALIZING;
        DevExt->CodecPdo = CodecPdo;

        ObioInvalidateDeviceRelations(DevExt->PhysicalDeviceObject, BusRelations);
    }

    DevExt->IsStarted = TRUE;
    return HDACompleteOip(Oip, STATUS_SUCCESS, 0);
}

VEASTATUS
VEAPI
HDAOipMjPnp(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PHDA_DEVICE_EXTENSION DevExt = ((PDEVICE_OBJECT)Object)->DeviceExtension;

    switch (OipStack->MinorFunction)
    {
        case OIP_MN_START_DEVICE:
        {
            return HDAStartDevice(
                Object,
                Oip,
                OipStack
            );
        }

        case OIP_MN_QUERY_DEVICE_RELATIONS:
        {
            if (OipStack->Parameters.QueryDeviceRelation.Type == BusRelations && DevExt->CodecPdo)
            {
                PDEVICE_RELATIONS Rel = (PDEVICE_RELATIONS)UlAllocatePoolWithTag(
                    NonPagedPool,
                    sizeof(DEVICE_RELATIONS),
                    TAG_OBIO
                );
                if (!Rel) {
                    return HDACompleteOip(Oip, STATUS_INSUFFICIENT_RESOURCES, 0);
                }

                Rel->Count = 1;
                Rel->Objects[0] = DevExt->CodecPdo;
                ObReferenceObject(DevExt->CodecPdo);

                return HDACompleteOip(Oip, STATUS_SUCCESS, (ULONG_PTR)Rel);
            }
            break;
        }
    }
    
    ObioSkipCurrentOipStackLocation(Oip);
    return ObioCallObject(DevExt->LowerDeviceObject, Oip);
}

VEASTATUS
VEAPI
HDAOipMjWrite(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    return HDACompleteOip(Oip, STATUS_SUCCESS, 0);
}

VEASTATUS
VEAPI
HDAOipMjIOCTL(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PHDA_DEVICE_EXTENSION DevExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;
    ULONG IoControlCode = OipStack->Parameters.DeviceControl.IoControlCode;
    ULONG OutputLength = OipStack->Parameters.DeviceControl.OutputBufferLength;
    PVOID SystemBuffer = Oip->AssociatedOip.SystemBuffer;

    if (!DevExt->IsStarted) {
        return HDACompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
    }

    switch (IoControlCode)
    {
        case IOCTL_AUDMP_GET_CAPS:
        {
            PAUD_MINIPORT_CAPS Caps;

            if (OutputLength < sizeof(AUD_MINIPORT_CAPS) || !SystemBuffer) {
                return HDACompleteOip(Oip, STATUS_BUFFER_TOO_SMALL, 0);
            }

            Caps = (PAUD_MINIPORT_CAPS)SystemBuffer;
            RtlZeroMemory(Caps, sizeof(*Caps));
            Caps->BufferSize = DevExt->StreamBufferSize;
            Caps->ChunkSize = HDA_BDL_CHUNK;
            Caps->MinSampleRate = 8000;
            Caps->MaxSampleRate = 192000;
            Caps->MaxChannels = 2;
            Caps->SupportedBitsMask = AUD_FMT_BIT_8 | AUD_FMT_BIT_16 |
                                      AUD_FMT_BIT_20 | AUD_FMT_BIT_24 |
                                      AUD_FMT_BIT_32;
            RtlCopyMemory(Caps->HardwareName, "Intel HDA", sizeof("Intel HDA"));

            return HDACompleteOip(Oip, STATUS_SUCCESS, sizeof(*Caps));
        }

        case IOCTL_AUDMP_GET_POSITION:
        {
            PAUD_MINIPORT_POSITION Position;
            PUCHAR Sd;
            ULONG PlayOffset;

            if (OutputLength < sizeof(AUD_MINIPORT_POSITION) || !SystemBuffer) {
                DPRINT("HDA miniport GET_POSITION buffer too small: OutLen=%u Required=%u SystemBuffer=%p\n",
                       OutputLength, (ULONG)sizeof(AUD_MINIPORT_POSITION), SystemBuffer);
                return HDACompleteOip(Oip, STATUS_BUFFER_TOO_SMALL, 0);
            }

            Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;
            PlayOffset = READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_LPIB));
            if (DevExt->StreamBufferSize > 0) {
                PlayOffset %= DevExt->StreamBufferSize;
            }

            Position = (PAUD_MINIPORT_POSITION)SystemBuffer;
            Position->PlayOffset = PlayOffset;
            Position->BufferSize = DevExt->StreamBufferSize;
            Position->ChunkSize = HDA_BDL_CHUNK;
            Position->CompletedChunks = DevExt->IrqCount;
            Position->IsRunning = DevExt->StreamRunning;

            return HDACompleteOip(Oip, STATUS_SUCCESS, sizeof(*Position));
        }

        case IOCTL_AUDMP_SET_VOLUME:
            return HDACompleteOip(Oip, STATUS_NOT_SUPPORTED, 0);

        default:
            return HDAOipMjDevCtl(Object, Oip, OipStack);
    }
}

VEASTATUS
VEAPI
HDAOipMjDevCtl(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    PDEVICE_OBJECT Fdo = (PDEVICE_OBJECT)Object;
    PHDA_DEVICE_EXTENSION DevExt = (PHDA_DEVICE_EXTENSION)Fdo->DeviceExtension;
    ULONG IoControlCode = OipStack->Parameters.DeviceControl.IoControlCode;
    VEASTATUS Status = STATUS_SUCCESS;
    ULONG Information = 0;

    if (!DevExt->IsStarted)
    {
        return HDACompleteOip(Oip, STATUS_DEVICE_NOT_READY, 0);
    }

    switch (IoControlCode)
    {
        case IOCTL_HDA_START_STREAM:
        {
            if (!DevExt->StreamRunning)
            {
                Status = HDAStartOutputStream(DevExt);
            }
            break;
        }

        case IOCTL_HDA_STOP_STREAM:
        {
            if (DevExt->StreamRunning) {
                HDAStopOutputStream(DevExt);
            }
            break;
        }

        case IOCTL_HDA_GET_BUFFER:
        {
            if (OipStack->Parameters.DeviceControl.OutputBufferLength >= sizeof(PVOID))
            {
                PVOID *OutBuffer = (PVOID*)Oip->AssociatedOip.SystemBuffer;
                if (OutBuffer)
                {
                    *OutBuffer = DevExt->StreamBuffer;
                    Information = sizeof(PVOID);
                }
            }
            else 
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            break;
        }

        case IOCTL_HDA_REGISTER_EVENT:
        {
            HANDLE EventHandle;
            PKEVENT EventObject;

            if (OipStack->Parameters.DeviceControl.InputBufferLength >= sizeof(HANDLE))
            {
                EventHandle = *(PHANDLE)Oip->AssociatedOip.SystemBuffer;

                Status = ObReferenceObjectByHandle(
                    EventHandle,
                    EVENT_ALL_ACCESS,
                    NULL,
                    UserMode,
                    (PVOID*)&EventObject
                );

                if (VEA_SUCCESS(Status))
                {
                    HDASetBufferedEvent(DevExt, EventObject);
                    Information = 0;
                }
            }
            else
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }

            break;
        }

        case IOCTL_HDA_GET_POSITION:
        {
            if (OipStack->MajorFunction == OIP_MJ_INTERNAL_DEVICE_CTL)
            {
                if (OipStack->Parameters.DeviceControl.OutputBufferLength <
                    sizeof(AUD_MINIPORT_POSITION) ||
                    !Oip->AssociatedOip.SystemBuffer)
                {
                    DPRINT("HDA internal GET_POSITION buffer too small: OutLen=%u Required=%u SystemBuffer=%p\n",
                           OipStack->Parameters.DeviceControl.OutputBufferLength,
                           (ULONG)sizeof(AUD_MINIPORT_POSITION),
                           Oip->AssociatedOip.SystemBuffer);
                    Status = STATUS_BUFFER_TOO_SMALL;
                    break;
                }

                PAUD_MINIPORT_POSITION Pos =
                    (PAUD_MINIPORT_POSITION)Oip->AssociatedOip.SystemBuffer;
                PUCHAR Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;
                ULONG Lpib = READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_LPIB));

                if (DevExt->StreamBufferSize > 0) {
                    Lpib %= DevExt->StreamBufferSize;
                }

                Pos->PlayOffset = Lpib;
                Pos->BufferSize = DevExt->StreamBufferSize;
                Pos->ChunkSize = HDA_BDL_CHUNK;
                Pos->CompletedChunks = DevExt->IrqCount;
                Pos->IsRunning = DevExt->StreamRunning;
                Information = sizeof(*Pos);
                break;
            }

            if (OipStack->Parameters.DeviceControl.OutputBufferLength >= sizeof(HDA_STREAM_POSITION))
            {
                PHDA_STREAM_POSITION Pos = (PHDA_STREAM_POSITION)Oip->AssociatedOip.SystemBuffer;
                PUCHAR Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;

                if (Pos)
                {
                    ULONG Lpib = READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_LPIB));

                    /* Pastikan PlayOffset selalu berada di dalam batas buffer */
                    if (DevExt->StreamBufferSize > 0) {
                        Lpib %= DevExt->StreamBufferSize;
                    }

                    Pos->PlayOffset      = Lpib;
                    Pos->BufferSize      = DevExt->StreamBufferSize;
                    Pos->ChunkSize       = HDA_BDL_CHUNK;
                    Pos->CurrentChunk    = Lpib / HDA_BDL_CHUNK;
                    Pos->CompletedChunks = DevExt->IrqCount;
                    Pos->IsRunning       = DevExt->StreamRunning;

                    Information = sizeof(HDA_STREAM_POSITION);
                }
            }
            else
            {
                DPRINT("HDA GET_POSITION buffer too small: OutLen=%u Required=%u\n",
                       OipStack->Parameters.DeviceControl.OutputBufferLength,
                       (ULONG)sizeof(HDA_STREAM_POSITION));
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            break;
        }

        case IOCTL_HDA_WRITE_BUFFER:
        {
            ULONG InLen = OipStack->Parameters.DeviceControl.InputBufferLength;

            if (InLen < FIELD_OFFSET(HDA_WRITE_PACKET, Data))
            {
                Status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            PHDA_WRITE_PACKET Pkt = (PHDA_WRITE_PACKET)Oip->AssociatedOip.SystemBuffer;
            if (!Pkt || !DevExt->StreamBuffer)
            {
                Status = STATUS_INVALID_PARAMETER;
                break;
            }

            if (Pkt->Length > (InLen - FIELD_OFFSET(HDA_WRITE_PACKET, Data)) ||
                Pkt->Offset > DevExt->StreamBufferSize ||
                Pkt->Length > (DevExt->StreamBufferSize - Pkt->Offset))
            {
                Status = STATUS_INVALID_PARAMETER;
                break;
            }

            RtlCopyMemory((PUCHAR)DevExt->StreamBuffer + Pkt->Offset, Pkt->Data, Pkt->Length);
            Information = Pkt->Length;
            break;
        }

        case IOCTL_HDA_SET_FORMAT:
        {
            if (OipStack->Parameters.DeviceControl.InputBufferLength >= sizeof(HDA_STREAM_FORMAT_PARAMS))
            {
                PHDA_STREAM_FORMAT_PARAMS FmtParams =
                    (PHDA_STREAM_FORMAT_PARAMS)Oip->AssociatedOip.SystemBuffer;

                if (FmtParams)
                {
                    USHORT EncodedFmt = 0;

                    Status = HDASetOutputFormat(
                        DevExt,
                        FmtParams->SampleRate,
                        FmtParams->BitsPerSample,
                        FmtParams->Channels,
                        &EncodedFmt
                    );

                    if (VEA_SUCCESS(Status) &&
                        OipStack->Parameters.DeviceControl.OutputBufferLength >= sizeof(USHORT))
                    {
                        *(PUSHORT)Oip->AssociatedOip.SystemBuffer = EncodedFmt;
                        Information = sizeof(USHORT);
                    }
                }
                else
                {
                    Status = STATUS_INVALID_PARAMETER;
                }
            }
            else
            {
                Status = STATUS_BUFFER_TOO_SMALL;
            }
            break;
        }

        default:
        {
            DPRINT("HDA: Unknown IOCTL code 0x%08X\n", IoControlCode);
            Status = STATUS_INVALID_DEVICE_REQUEST;
            break;
        }
    }

    return HDACompleteOip(Oip, Status, Information);
}

VEASTATUS
VEAPI
HDAOipMjPower(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
)
{
    return HDACompleteOip(Oip, STATUS_SUCCESS, 0);
}