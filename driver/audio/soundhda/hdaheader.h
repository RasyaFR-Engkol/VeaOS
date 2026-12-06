#pragma once

#include <veaddk.h>
#include <ddk/hda.h>

VEASTATUS
VEAPI
HDACompleteOip(
    IN POIP Oip,
    IN VEASTATUS Status,
    IN ULONG_PTR Information
);

//
// Dispacther Function
//
VEASTATUS
VEAPI
HDAOipMjPnp(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDAOipMjWrite(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDAOipMjIOCTL(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDAOipMjPower(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

typedef struct _HDA_BDL_ENTRY {
    ULONG AddrLow;
    ULONG AddrHigh;
    ULONG Length;
    ULONG Flags;            /* bit 0 = IOC (interrupt on completion) */
} HDA_BDL_ENTRY, *PHDA_BDL_ENTRY;

typedef struct _HDA_COMMON_EXTENSION {
    BOOLEAN IsChildPdo;
} HDA_COMMON_EXTENSION, *PHDA_COMMON_EXTENSION;

typedef struct _HDA_PDO_EXTENSION {
    BOOLEAN         IsChildPdo;        
    PDEVICE_OBJECT  ParentFdo;       
    UCHAR           CodecAddress;
    UCHAR           AfgNid;
    USHORT          VendorId;
    USHORT          DeviceId;
} HDA_PDO_EXTENSION, *PHDA_PDO_EXTENSION;

typedef struct _HDA_DEVICE_EXTENSION {
    BOOLEAN             IsChildPdo;

    // =========================================================
    // 1. PnP & Device Object Context
    // =========================================================
    PDEVICE_OBJECT      PhysicalDeviceObject;   // PDO dari PCI Bus
    PDEVICE_OBJECT      LowerDeviceObject;      // Target kirim OIP ke bawah
    PDEVICE_OBJECT      CodecPdo;
    BOOLEAN             IsStarted;
    ANSI_STRING         SymbolicLinkName;

    // =========================================================
    // 2. Hardware Resources (MMIO & Interrupt)
    // =========================================================
    PUCHAR              HdaMMIOBase;            // Virtual MMIO Address (BAR0)
    ULONG               HdaMmioLength;          // Panjang MMIO BAR0
    ULONG               InterruptVector;        // Assigned Vector Interrupt
    PKINTERRUPT         InterruptObject;        // Ref ke Object Interrupt
    KSPIN_LOCK          ControllerLock;         // Lock buat proteksi sync register / CORB-RIRB
    KSPIN_LOCK          EventLock;
    KDPC                EventDpc;
    KIRQL               InterruptIrql;          // isi sama seperti driver PS/2
    volatile ULONG      IrqCount;               // debug
    volatile ULONG      IrqTotal;
    volatile ULONG      IrqSpurious;
    volatile ULONG      IrqStuck;
    volatile ULONG      LastIntSts;

    // =========================================================
    // 3. CORB (Command Outbound Ring Buffer - DMA)
    // =========================================================
    PULONG              CorbBuffer;             // Virtual Base Address (256 entries x 4 bytes = 1 KB)
    PHYSICAL_ADDRESS    CorbPhysicalAddress;    // Physical Base Address buat Reg 0x40/0x44
    USHORT              CorbEntries;            // Ukuran buffer (256)

    // =========================================================
    // 4. RIRB (Response Inbound Ring Buffer - DMA)
    // =========================================================
    PVOID               RirbBuffer;             // Virtual Base Address (256 entries x 8 bytes = 2 KB)
    PHYSICAL_ADDRESS    RirbPhysicalAddress;    // Physical Base Address buat Reg 0x50/0x54
    USHORT              RirbEntries;            // Ukuran buffer (256)
    USHORT              RirbReadPtr;            // Software tracking index RIRB yang udah dibaca

    // =========================================================
    // 5. Codec Detection & Audio Routing Nodes
    // =========================================================
    USHORT              CodecMask;              // Bitmask codec yang aktif di SDIN (STATESTS 0x0E)
    UCHAR               PrimaryCodecAddress;    // CAD / Codec Address utama (biasanya 0)
    USHORT              VendorId;               // Codec Vendor ID (misal: 0x10EC = Realtek)
    USHORT              DeviceId;               // Codec Device ID (misal: 0x0269 = ALC269)

    // =========================================================
    // 6. Stream Engine Capabilities (Global Capabilities Register / GCAP)
    // =========================================================
    UCHAR               NumInputStreams;        // Jumlah Input Stream Engine (ISS)
    UCHAR               NumOutputStreams;       // Jumlah Output Stream Engine (OSS)
    UCHAR               NumBidirStreams;        // Jumlah Bidirectional Stream Engine (BSS)
    ULONG               StreamDescriptorOffset; // Base MMIO offset ke Stream Descriptor

    // =========================================================
    // 7. Widget Tree & Output Path
    // =========================================================
    UCHAR       AfgNid;

    // =========================================================
    // 8. Output Stream (stream descriptor output #0)
    // =========================================================
    PVOID               BdlBuffer;              // BDL (virtual)
    PHYSICAL_ADDRESS    BdlPhysical;
    PVOID               StreamBuffer;           // Buffer audio DMA (virtual)
    PHYSICAL_ADDRESS    StreamBufferPhysical;
    ULONG               StreamBufferSize;
    UCHAR               StreamTag;              // 1..15, tidak boleh 0
    USHORT              StreamFormat;           // nilai SDnFMT / converter format
    BOOLEAN             StreamRunning;
    BOOLEAN             UserModeActive;
    PKEVENT             BufferedEvent;
} HDA_DEVICE_EXTENSION, *PHDA_DEVICE_EXTENSION;

#define HDA_BDL_CHUNK   (HDA_STREAM_BUF_SIZE / HDA_BDL_ENTRIES)
VOID
VEAPI
HDASetBufferedEvent(
    IN PHDA_DEVICE_EXTENSION DevExt,
    IN PKEVENT Event OPTIONAL
);
VOID 
VEAPI 
HDAGenerateAudio(IN PHDA_DEVICE_EXTENSION DevExt, IN ULONG ByteOffset, IN ULONG ByteLength);

// Offsets Register Intel HD Audio (MMIO)
#define HDA_REG_GCAP            0x00    // Global Capabilities
#define HDA_REG_VMIN            0x02    // Minor Version
#define HDA_REG_VMAJ            0x03    // Major Version
#define HDA_REG_GCTL            0x08    // Global Control
#define HDA_REG_WAKEEN          0x0C    // Wake Enable
#define HDA_REG_STATESTS        0x0E    // State Change Status

// Bit Mask Global Control (GCTL)
#define HDA_GCTL_CRST_MASK      (1 << 0) // Controller Reset (0 = Reset, 1 = Ready)

//
// GCAP
//
#define HDA_GCAP_ISS(g)   (((g) >> 8)  & 0x0F)
#define HDA_GCAP_OSS(g)   (((g) >> 12) & 0x0F)
#define HDA_GCAP_BSS(g)   (((g) >> 3)  & 0x1F)

//
// Stream Define Register
//
#define HDA_SD_CTL      0x00    /* 3 byte: bit0 SRST, bit1 RUN, bit2 IOCE, bit 23:20 stream tag */
#define HDA_SD_STS      0x03    /* bit2 BCIS, bit3 FIFOE, bit4 DESE, bit5 FIFORDY */
#define HDA_SD_LPIB     0x04    /* Link Position In Buffer */
#define HDA_SD_CBL      0x08    /* Cyclic Buffer Length */
#define HDA_SD_LVI      0x0C    /* Last Valid Index */
#define HDA_SD_FMT      0x12
#define HDA_SD_BDPL     0x18
#define HDA_SD_BDPU     0x1C

#define HDA_SD_CTL_SRST 0x01
#define HDA_SD_CTL_RUN  0x02
#define HDA_SD_CTL_IOCE 0x04

/* SDnFMT: 48 kHz, 16-bit, stereo */
#define HDA_FMT_48K_16BIT_STEREO   0x0011
#define HDA_STREAM_BUF_SIZE   16384
#define HDA_BDL_ENTRIES       8

//
// HDA Interrupt
//
#define HDA_REG_INTCTL   0x20
#define HDA_REG_INTSTS   0x24
#define HDA_INT_GIE      0x80000000UL   /* INTCTL: Global Interrupt Enable */
#define HDA_INT_CIE      0x40000000UL   /* INTCTL: Controller Interrupt Enable */
#define HDA_INT_GIS      0x80000000UL   /* INTSTS: Global Interrupt Status */
#define HDA_INT_CIS      0x40000000UL   /* INTSTS: Controller Interrupt Status */
#define HDA_SD_STS_BCIS  0x04           /* Buffer Completion Interrupt Status */
#define HDA_BDL_IOC      0x00000001     /* flag IOC di BDL entry */


BOOLEAN   
VEAPI 
HDAInterruptHandler(IN PKINTERRUPT Interrupt, IN PVOID ServiceContext);

VEASTATUS 
VEAPI 
HDAConnectInterrupt(IN PHDA_DEVICE_EXTENSION DevExt);

VOID      
VEAPI 
HDAEnableInterrupts(IN PHDA_DEVICE_EXTENSION DevExt);

VOID      
VEAPI 
HDADisableInterrupts(IN PHDA_DEVICE_EXTENSION DevExt);

VEASTATUS 
VEAPI 
HDASetupOutputStream(IN PHDA_DEVICE_EXTENSION DevExt);

VEASTATUS 
VEAPI 
HDAStartOutputStream(IN PHDA_DEVICE_EXTENSION DevExt);

VOID      
VEAPI 
HDAStopOutputStream(IN PHDA_DEVICE_EXTENSION DevExt);

ULONG     
VEAPI 
HDASendCommand(IN PHDA_DEVICE_EXTENSION DevExt, IN ULONG Command);

// Resource Type Constants
#define OBIO_RESOURCE_TYPE_MEMORY     3
#define OBIO_RESOURCE_TYPE_INTERRUPT  2

VEASTATUS
VEAPI
HDAInitCorbRirb(
    IN PHDA_DEVICE_EXTENSION DevExt
);

VEASTATUS
VEAPI
HDAResetController(
    IN PHDA_DEVICE_EXTENSION DevExt
);

// Struct Entry RIRB (8 Bytes)
typedef struct _HDA_RIRB_ENTRY {
    ULONG Response;             // 32-bit Response Data from Codec
    ULONG ResponseEx;           // Bit 0..3: Codec Address (CAD), Bit 4: Unsolicited flag
} HDA_RIRB_ENTRY, *PHDA_RIRB_ENTRY;

ULONG
VEAPI
HDASendVerb(
    IN PHDA_DEVICE_EXTENSION DeviceExtension,
    IN UCHAR Cad,
    IN UCHAR Nid,
    IN ULONG Verb12,
    IN ULONG Parameter
);

VEASTATUS
VEAPI
HDAProbeCodecs(
    IN PHDA_DEVICE_EXTENSION DevExt
);

VEASTATUS
VEAPI
HDAOipMjDevCtl(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDAOipMjCreate(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDAOipMjClose(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

VEASTATUS
VEAPI
HDASetOutputFormat(
    IN PHDA_DEVICE_EXTENSION DevExt,
    IN ULONG SampleRate,
    IN USHORT BitsPerSample,
    IN USHORT Channels,
    OUT PUSHORT OutEncodedFmt OPTIONAL
);

VEASTATUS
VEAPI
HDAPdoDispatch(
    IN PVOID Object,
    IN POIP Oip,
    IN POIP_STACK OipStack
);

/* EOF */