/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : hdaengine.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : HDA Engine
 ----- Effective since 10-2026 til FOREVER ------------------------------- */

#include <veaddk.h>
#include "hdaheader.h"

/* Revision History ------------------------------------------------------
 * DATE       : 02-10-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file hdaengine.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static BOOLEAN
HDAEncodeStreamFormat(
    IN ULONG SampleRate,
    IN USHORT BitsPerSample,
    IN USHORT Channels,
    OUT PUSHORT OutFormat
)
{
    USHORT RateBits;
    USHORT SizeBits;
    USHORT ChanBits;

    if (Channels == 0 || Channels > 16) {
        return FALSE;
    }
    ChanBits = (USHORT)(Channels - 1);

    switch (BitsPerSample) {
        case 8:  SizeBits = (0x0 << 4); break;
        case 16: SizeBits = (0x1 << 4); break;
        case 20: SizeBits = (0x2 << 4); break;
        case 24: SizeBits = (0x3 << 4); break;
        case 32: SizeBits = (0x4 << 4); break;
        default: return FALSE;
    }

    switch (SampleRate) {
        case 8000:   RateBits = (0 << 14) | (0 << 11) | (5 << 8); break; /* 48k / 6 */
        case 11025:  RateBits = (1 << 14) | (0 << 11) | (3 << 8); break; /* 44.1k / 4 */
        case 16000:  RateBits = (0 << 14) | (0 << 11) | (2 << 8); break; /* 48k / 3 */
        case 22050:  RateBits = (1 << 14) | (0 << 11) | (1 << 8); break; /* 44.1k / 2 */
        case 32000:  RateBits = (0 << 14) | (1 << 11) | (2 << 8); break; /* 48k * 2 / 3 */
        case 44100:  RateBits = (1 << 14) | (0 << 11) | (0 << 8); break; /* 44.1k */
        case 48000:  RateBits = (0 << 14) | (0 << 11) | (0 << 8); break; /* 48k */
        case 88200:  RateBits = (1 << 14) | (1 << 11) | (0 << 8); break; /* 44.1k * 2 */
        case 96000:  RateBits = (0 << 14) | (1 << 11) | (0 << 8); break; /* 48k * 2 */
        case 192000: RateBits = (0 << 14) | (3 << 11) | (0 << 8); break; /* 48k * 4 */
        default:     return FALSE;
    }

    *OutFormat = RateBits | SizeBits | ChanBits;
    return TRUE;
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
HDAResetController(
    IN PHDA_DEVICE_EXTENSION DevExt
)
{
    ULONG Gctl;
    USHORT StateSts;
    ULONG Timeout;
    USHORT Gcap;

    DPRINT("HDA: Starting Controller Reset sequence...\n");

    // 1. Read Global Control Register (GCTL - Offset 0x08)
    Gctl = READ_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x08));

    // Clear Bit 0 (CRST = 0) -> Force Controller to Reset
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x08), Gctl & ~(1 << 0));

    // Wait loop sampai Hardware mengonfirmasi bit CRST berubah jadi 0
    Timeout = 10000;
    while ((READ_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x08)) & (1 << 0)) != 0)
    {
        if (--Timeout == 0) {
            DPRINT("HDA: ERR - Timeout entering reset state!\n");
            return STATUS_UNSUCCESSFUL;
        }
    }

    // Delay sebentar (biasanya ~50us) biar hardware bener-bener reset state
    KsStallExecutionProcessor(50);

    // Set Bit 0 (CRST = 1) -> Bring Controller OUT of Reset
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x08), Gctl | (1 << 0));

    // Wait loop sampai Hardware CRST aktif (Bit 0 == 1)
    Timeout = 10000;
    while ((READ_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x08)) & (1 << 0)) == 0)
    {
        if (--Timeout == 0) {
            DPRINT("HDA: ERR - Timeout exiting reset state!\n");
            return STATUS_UNSUCCESSFUL;
        }
    }

    // Delay ~521us untuk nunggu Codec wake-up & kirim State Change Status
    KsStallExecutionProcessor(1000);

    // 2. Baca State Change Status (STATESTS - Offset 0x0E)
    StateSts = READ_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x0E));
    DevExt->CodecMask = StateSts & 0x7FFF; // Bit 0..14 menandakan Codec ID 0..14 yang terdeteksi

    DPRINT("HDA: Controller Reset complete. Codec Mask detected: 0x%04X\n", DevExt->CodecMask);

    if (DevExt->CodecMask == 0) {
        DPRINT("HDA: WARNING - No codecs detected on SDIN lines!\n");
    }

    Gcap = READ_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + HDA_REG_GCAP));

    DevExt->NumInputStreams  = (UCHAR)HDA_GCAP_ISS(Gcap);
    DevExt->NumOutputStreams = (UCHAR)HDA_GCAP_OSS(Gcap);
    DevExt->NumBidirStreams  = (UCHAR)HDA_GCAP_BSS(Gcap);

    DevExt->StreamDescriptorOffset = 0x80 + (DevExt->NumInputStreams * 0x20);

    DPRINT("HDA: GCAP=%04X ISS=%u OSS=%u BSS=%u OutStreamOffset=0x%X\n",
               Gcap, DevExt->NumInputStreams, DevExt->NumOutputStreams,
               DevExt->NumBidirStreams, DevExt->StreamDescriptorOffset);

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
HDAInitCorbRirb(
    IN PHDA_DEVICE_EXTENSION DevExt
)
{
    PHYSICAL_ADDRESS PhysAddr;
    ULONG Timeout;

    // Setup CORB
    DPRINT("Setup CORB for HDA\n");
    DevExt->CorbBuffer = MmAllocateContiguousMemory(1024, (PHYSICAL_ADDRESS){.QuadPart = 0xFFFFFFFF});
    if (!DevExt->CorbBuffer) {
        DPRINT("HDA: Failed to allocate DMA buffer for CORB\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    DPRINT("Setup CORB for HDA done\n");
    RtlZeroMemory(DevExt->CorbBuffer, 1024);

    PhysAddr = MmGetPhysicalAddress(DevExt->CorbBuffer);
    DevExt->CorbPhysicalAddress = PhysAddr;

    // Stop CORB DMA Engine dulu sebelum diset (CORBCTL @ 0x4C)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x4C, 0);

    // Program CORB Base Address (Lower & Upper 32-bit @ 0x40 & 0x44)
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x40), PhysAddr.LowPart);
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x44), PhysAddr.HighPart);

    // Set CORB Size ke 256 entries (CORBSIZE @ 0x4E: Bit 0..1 = 10b / 0x02)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x4E, 0x02);

    // Reset CORB Read Pointer (CORBRP @ 0x4A: Set Bit 15)
    WRITE_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x4A), 0x8000);
    for (Timeout = 1000; Timeout; Timeout--) {
        if (READ_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x4A)) & 0x8000) break;
        KsStallExecutionProcessor(10);
    }

    WRITE_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x4A), 0);
    for (Timeout = 1000; Timeout; Timeout--) {
        if (!(READ_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x4A)) & 0x8000)) break;
        KsStallExecutionProcessor(10);
    }

    // Reset CORB Write Pointer (CORBWP @ 0x48)
    WRITE_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x48), 0);

    // Enable CORB DMA Engine (CORBCTL @ 0x4C: Set Bit 1 = RUN)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x4C, (1 << 1));


    // Setup RIRB
    DPRINT("Setup RIRB for HDA\n");
    DevExt->RirbBuffer = MmAllocateContiguousMemory(2048, (PHYSICAL_ADDRESS){.QuadPart = 0xFFFFFFFF});
    if (!DevExt->RirbBuffer) {
        DPRINT("HDA: Failed to allocate DMA buffer for RIRB\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    DPRINT("Setup RIRB for HDA done\n");
    RtlZeroMemory(DevExt->RirbBuffer, 2048);

    PhysAddr = MmGetPhysicalAddress(DevExt->RirbBuffer);
    DevExt->RirbPhysicalAddress = PhysAddr;

    // Stop RIRB DMA Engine dulu (RIRBCTL @ 0x5C)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x5C, 0);

    // Program RIRB Base Address (Lower & Upper 32-bit @ 0x50 & 0x54)
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x50), PhysAddr.LowPart);
    WRITE_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + 0x54), PhysAddr.HighPart);

    // Set RIRB Size ke 256 entries (RIRBSIZE @ 0x5E: Bit 0..1 = 10b / 0x02)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x5E, 0x02);

    // Reset RIRB Write Pointer (RIRBWP @ 0x58: Set Bit 15)
    WRITE_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x58), (1 << 15));

    /* Response interrupt count = 1 (RINTCNT @ 0x5A) */
    WRITE_REGISTER_USHORT((PUSHORT)(DevExt->HdaMMIOBase + 0x5A), 1);

    // Enable RIRB DMA Engine & Response Interrupt (RIRBCTL @ 0x5C: Bit 1 = RUN, Bit 0 = INTCTL)
    WRITE_REGISTER_UCHAR(DevExt->HdaMMIOBase + 0x5C, (1 << 1) | (1 << 0));

    DPRINT("HDA: CORB/RIRB Ring Buffers initialized successfully!\n");
    DPRINT("HDA: CORB virt=%p phys=%08X, RIRB virt=%p phys=%08X\n",
        DevExt->CorbBuffer, DevExt->CorbPhysicalAddress.LowPart,
        DevExt->RirbBuffer, DevExt->RirbPhysicalAddress.LowPart);
    return STATUS_SUCCESS;
}

ULONG
VEAPI
HDASendCommand(
    IN PHDA_DEVICE_EXTENSION DeviceExtension,
    IN ULONG Command
)
{
    USHORT CorbWp;
    USHORT RirbWp;
    ULONG Timeout;
    PHDA_RIRB_ENTRY RirbEntry;
    ULONG Response; 

    /* Ring buffer */
    CorbWp = READ_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x48)) & 0xFF;
    CorbWp = (CorbWp + 1) % 256;

    DeviceExtension->CorbBuffer[CorbWp] = Command;

    WRITE_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x48), CorbWp);

    Timeout = 10000;
    while (TRUE)
    {
        RirbWp = READ_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x58)) & 0xFF;
        if (RirbWp != DeviceExtension->RirbReadPtr) {
            DeviceExtension->RirbReadPtr = RirbWp;
            break;
        }

        if (--Timeout == 0) {
            DPRINT("HDA: ERR - Timeout waiting for RIRB Response (CAD:%u NID:0x%02X)!\n", (Command >> 28) & 0x0F, (Command >> 20) & 0xFF);
            DPRINT("HDA: CORBWP=%04X CORBRP=%04X CORBCTL=%02X CORBSTS=%02X RIRBWP=%04X RIRBCTL=%02X RIRBSTS=%02X\n",
                READ_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x48)),
                READ_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x4A)),
                READ_REGISTER_UCHAR(DeviceExtension->HdaMMIOBase + 0x4C),
                READ_REGISTER_UCHAR(DeviceExtension->HdaMMIOBase + 0x4D),
                READ_REGISTER_USHORT((PUSHORT)(DeviceExtension->HdaMMIOBase + 0x58)),
                READ_REGISTER_UCHAR(DeviceExtension->HdaMMIOBase + 0x5C),
                READ_REGISTER_UCHAR(DeviceExtension->HdaMMIOBase + 0x5D));
            return 0xFFFFFFFF; // Error response
        }
        
        KsStallExecutionProcessor(10);
    }

    RirbEntry = (PHDA_RIRB_ENTRY)DeviceExtension->RirbBuffer;
    Response = RirbEntry[DeviceExtension->RirbReadPtr].Response;
    WRITE_REGISTER_UCHAR(DeviceExtension->HdaMMIOBase + 0x5D, 0x05);

    return Response;
}

ULONG
VEAPI
HDASendVerb(
    IN PHDA_DEVICE_EXTENSION DeviceExtension,
    IN UCHAR Cad,
    IN UCHAR Nid,
    IN ULONG Verb12,
    IN ULONG Parameter
)
{
    return HDASendCommand(DeviceExtension,
                          COMMAND_HDA_MAKE12(Cad, Nid, Verb12, Parameter));
}

VEASTATUS
VEAPI
HDAProbeCodecs(IN PHDA_DEVICE_EXTENSION DevExt)
{
    ULONG VendorResponse;
    ULONG NodeCount;
    ULONG GroupType;
    UCHAR Cad;
    UCHAR StartNid;
    UCHAR Count;
    UCHAR Nid;
    UCHAR AfgNid;

    DPRINT("HDA: Probing Codecs...\n");

    for (Cad = 0; Cad < 15; Cad++)
    {
        if (!(DevExt->CodecMask & (1 << Cad))) {
            continue;
        }

        /* Vendor ID & Device ID dari Root Node (NID 0) */
        VendorResponse = HDASendVerb(DevExt, Cad, 0x00,
                                     COMMAND_HDA_VERB_GET_PARAMETER,
                                     COMMAND_HDA_PARAM_VENDOR_ID);
        if (VendorResponse == 0xFFFFFFFF || VendorResponse == 0) {
            DPRINT("HDA: Codec CAD %u failed to respond to Vendor ID probe!\n", Cad);
            continue;
        }

        DevExt->PrimaryCodecAddress = Cad;
        DevExt->VendorId = (USHORT)(VendorResponse >> 16);
        DevExt->DeviceId = (USHORT)(VendorResponse & 0xFFFF);

        DPRINT("HDA: Found Codec CAD %u -> Vendor ID: 0x%04X, Device ID: 0x%04X\n",
               Cad, DevExt->VendorId, DevExt->DeviceId);

        /* Cari Audio Function Group (AFG) di bawah root */
        NodeCount = HDASendVerb(DevExt, Cad, 0x00,
                                COMMAND_HDA_VERB_GET_PARAMETER,
                                COMMAND_HDA_PARAM_SUB_NODE_COUNT);
        StartNid = (UCHAR)((NodeCount >> 16) & 0xFF);
        Count    = (UCHAR)(NodeCount & 0xFF);
        AfgNid   = 0x01;    /* fallback kalau tidak ketemu */

        for (Nid = StartNid; Nid < (UCHAR)(StartNid + Count); Nid++)
        {
            GroupType = HDASendVerb(DevExt, Cad, Nid,
                                    COMMAND_HDA_VERB_GET_PARAMETER,
                                    COMMAND_HDA_PARAM_FUNC_GROUP_TYPE);
            if ((GroupType & 0xFF) == 0x01) {   /* 0x01 = Audio Function Group */
                AfgNid = Nid;
                break;
            }
        }

        DPRINT("HDA: AFG NID = 0x%02X\n", AfgNid);

        DevExt->AfgNid = AfgNid;

        /* Power state D0 dikirim ke AFG, bukan root node */
        HDASendVerb(DevExt, Cad, AfgNid,
                    COMMAND_HDA_VERB_SET_POWER_STATE, 0x00 /* D0 */);

        /* MVP: cukup codec pertama yang menjawab */
        break;
    }

    return (DevExt->VendorId != 0) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
}


static VEASTATUS
HDAResetStream(IN PUCHAR Sd)
{
    ULONG Timeout;

    /* Stop DMA */
    WRITE_REGISTER_UCHAR(Sd + HDA_SD_CTL, 0);
    for (Timeout = 1000; Timeout; Timeout--) {
        if (!(READ_REGISTER_UCHAR(Sd + HDA_SD_CTL) & HDA_SD_CTL_RUN)) break;
        KsStallExecutionProcessor(10);
    }

    /* Masuk reset: tulis SRST, tunggu terbaca 1 */
    WRITE_REGISTER_UCHAR(Sd + HDA_SD_CTL, HDA_SD_CTL_SRST);
    for (Timeout = 1000; Timeout; Timeout--) {
        if (READ_REGISTER_UCHAR(Sd + HDA_SD_CTL) & HDA_SD_CTL_SRST) break;
        KsStallExecutionProcessor(10);
    }
    if (!Timeout) return STATUS_UNSUCCESSFUL;

    /* Keluar reset: tulis 0, tunggu terbaca 0 */
    WRITE_REGISTER_UCHAR(Sd + HDA_SD_CTL, 0);
    for (Timeout = 1000; Timeout; Timeout--) {
        if (!(READ_REGISTER_UCHAR(Sd + HDA_SD_CTL) & HDA_SD_CTL_SRST)) break;
        KsStallExecutionProcessor(10);
    }
    if (!Timeout) return STATUS_UNSUCCESSFUL;

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
HDASetupOutputStream(IN PHDA_DEVICE_EXTENSION DevExt)
{
    UCHAR Cad = DevExt->PrimaryCodecAddress;
    PUCHAR Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;  /* output stream #0 */
    PHDA_BDL_ENTRY Bdl;
    ULONG Chunk = HDA_STREAM_BUF_SIZE / HDA_BDL_ENTRIES;
    ULONG i, Ctl, Rates;
    VEASTATUS Status;

    if (DevExt->NumOutputStreams == 0) {
        DPRINT("HDA: Controller has no output stream!\n");
        return STATUS_UNSUCCESSFUL;
    }

    DevExt->StreamTag        = 1;
    DevExt->StreamFormat     = HDA_FMT_48K_16BIT_STEREO;
    DevExt->StreamBufferSize = HDA_STREAM_BUF_SIZE;

    /* Cek DAC mendukung 48 kHz / 16-bit (rates bit 6 = 48 kHz, bit 17 = 16-bit) */
    Rates = HDASendVerb(DevExt, Cad, DevExt->AfgNid,
                        COMMAND_HDA_VERB_GET_PARAMETER,
                        COMMAND_HDA_PARAM_PCM_SIZE_RATE);
    DPRINT("HDA: DAC PCM size/rate = %08X (bit6 = 48kHz, bit17 = 16-bit)\n", Rates);

    /* Buffer audio */
    DevExt->StreamBuffer = MmAllocateContiguousMemory(HDA_STREAM_BUF_SIZE,
                               (PHYSICAL_ADDRESS){.QuadPart = 0xFFFFFFFF});
    if (!DevExt->StreamBuffer) {
        DPRINT("HDA: Failed to allocate stream buffer\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlZeroMemory(DevExt->StreamBuffer, HDA_STREAM_BUF_SIZE);
    DevExt->StreamBufferPhysical = MmGetPhysicalAddress(DevExt->StreamBuffer);

    /* BDL (harus 128-byte aligned) */
    DevExt->BdlBuffer = MmAllocateContiguousMemory(HDA_BDL_ENTRIES * sizeof(HDA_BDL_ENTRY),
                            (PHYSICAL_ADDRESS){.QuadPart = 0xFFFFFFFF});
    if (!DevExt->BdlBuffer) {
        DPRINT("HDA: Failed to allocate BDL\n");
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlZeroMemory(DevExt->BdlBuffer, HDA_BDL_ENTRIES * sizeof(HDA_BDL_ENTRY));
    DevExt->BdlPhysical = MmGetPhysicalAddress(DevExt->BdlBuffer);

    DPRINT("HDA: Stream buf virt=%p phys=%08X, BDL virt=%p phys=%08X\n",
           DevExt->StreamBuffer, DevExt->StreamBufferPhysical.LowPart,
           DevExt->BdlBuffer, DevExt->BdlPhysical.LowPart);

    if (DevExt->BdlPhysical.LowPart & 0x7F) {
        DPRINT("HDA: BDL not 128-byte aligned!\n");
        return STATUS_UNSUCCESSFUL;
    }

    /* Isi BDL: 4 entry x 4 KB */
    Bdl = (PHDA_BDL_ENTRY)DevExt->BdlBuffer;
    for (i = 0; i < HDA_BDL_ENTRIES; i++) {
        Bdl[i].AddrLow  = DevExt->StreamBufferPhysical.LowPart + (i * Chunk);
        Bdl[i].AddrHigh = DevExt->StreamBufferPhysical.HighPart;
        Bdl[i].Length   = Chunk;
        Bdl[i].Flags    = HDA_BDL_IOC;
    }

    /* Reset stream descriptor */
    Status = HDAResetStream(Sd);
    if (!VEA_SUCCESS(Status)) {
        DPRINT("HDA: Stream reset timeout!\n");
        return Status;
    }
    WRITE_REGISTER_UCHAR(Sd + HDA_SD_STS, 0x1C);    /* clear BCIS | FIFOE | DESE */

    /* Stream tag di SDnCTL bit 23:20 (status byte 31:24 dimasker supaya tidak ikut ter-clear) */
    Ctl = READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_CTL));
    Ctl = (Ctl & 0x000FFFFF) | ((ULONG)DevExt->StreamTag << 20);
    WRITE_REGISTER_ULONG((PULONG)(Sd + HDA_SD_CTL), Ctl);

    WRITE_REGISTER_ULONG ((PULONG) (Sd + HDA_SD_CBL),  HDA_STREAM_BUF_SIZE);
    WRITE_REGISTER_USHORT((PUSHORT)(Sd + HDA_SD_LVI),  HDA_BDL_ENTRIES - 1);
    WRITE_REGISTER_USHORT((PUSHORT)(Sd + HDA_SD_FMT),  DevExt->StreamFormat);
    WRITE_REGISTER_ULONG ((PULONG) (Sd + HDA_SD_BDPL), DevExt->BdlPhysical.LowPart);
    WRITE_REGISTER_ULONG ((PULONG) (Sd + HDA_SD_BDPU), DevExt->BdlPhysical.HighPart);

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
HDAStartOutputStream(IN PHDA_DEVICE_EXTENSION DevExt)
{
    PUCHAR Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;
    UCHAR Ctl;

    WRITE_REGISTER_UCHAR(Sd + HDA_SD_CTL,
        (UCHAR)(READ_REGISTER_UCHAR(Sd + HDA_SD_CTL) | HDA_SD_CTL_RUN | HDA_SD_CTL_IOCE));

    DPRINT("HDA: Stream started! SDnCTL=0x%06X SDnSTS=0x%02X SDnFMT=0x%04X LPIB=%u INTCTL=0x%08X\n",
       READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_CTL)) & 0x00FFFFFF,
       READ_REGISTER_UCHAR(Sd + HDA_SD_STS),
       READ_REGISTER_USHORT((PUSHORT)(Sd + HDA_SD_FMT)),
       READ_REGISTER_ULONG((PULONG)(Sd + HDA_SD_LPIB)),
       READ_REGISTER_ULONG((PULONG)(DevExt->HdaMMIOBase + HDA_REG_INTCTL)));
    
    DevExt->StreamRunning = TRUE;
    return STATUS_SUCCESS;
}

VOID
VEAPI
HDAStopOutputStream(IN PHDA_DEVICE_EXTENSION DevExt)
{
    PUCHAR Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;
    UCHAR Ctl;

    Ctl = READ_REGISTER_UCHAR(Sd + HDA_SD_CTL);
    Ctl &= ~(HDA_SD_CTL_RUN | HDA_SD_CTL_IOCE);
    WRITE_REGISTER_UCHAR(Sd + HDA_SD_CTL, Ctl);
    DevExt->StreamRunning = FALSE;
}

VEASTATUS
VEAPI
HDASetOutputFormat(
    IN PHDA_DEVICE_EXTENSION DevExt,
    IN ULONG SampleRate,
    IN USHORT BitsPerSample,
    IN USHORT Channels,
    OUT PUSHORT OutEncodedFmt OPTIONAL
)
{
    PUCHAR Sd;
    USHORT Fmt;

    if (!DevExt || !DevExt->HdaMMIOBase) {
        return STATUS_INVALID_PARAMETER;
    }

    if (DevExt->StreamRunning) {
        DPRINT("[SOUNDHDA] STREAM CURRENTLY RUNNING\n");
        return STATUS_DEVICE_BUSY;
    }

    if (!HDAEncodeStreamFormat(SampleRate, BitsPerSample, Channels, &Fmt)) {
        DPRINT("HDA: Unsupported PCM format (%u Hz, %u-bit, %u ch)\n",
               SampleRate, BitsPerSample, Channels);
        return STATUS_NOT_SUPPORTED;
    }

    Sd = DevExt->HdaMMIOBase + DevExt->StreamDescriptorOffset;

    WRITE_REGISTER_USHORT((PUSHORT)(Sd + HDA_SD_FMT), Fmt);

    DevExt->StreamFormat = Fmt;
    if (OutEncodedFmt) {
        *OutEncodedFmt = Fmt;
    }

    DPRINT("HDA: Output format updated to %u Hz / %u-bit / %u ch (FMT=0x%04X)\n",
           SampleRate, BitsPerSample, Channels, Fmt);
    return STATUS_SUCCESS;
}

/* EOF */