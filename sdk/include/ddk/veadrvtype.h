#ifndef _VEADRVTYPE_H_
#define _VEADRVTYPE_H_

#include <procbind.h>
#include <ndk/obtype.h>
#include <ndk/veaguid.h>
#include <ndk/irqtypes.h>
#include <psdk/veaioctl.h>
#include <psdk/veaseh.h>
#include <psdk/video.h>
#include <ddk/keyboard.h>
#include <../lib/gcc/gcc_intrin.h>
#include <tag.h>
#include "winuser.h"

struct _MDL;
typedef struct _MDL *PMDL;

typedef UCHAR KIRQL, *PKIRQL;
typedef ULONG_PTR KSPIN_LOCK, *PKSPIN_LOCK;

struct _KINTERRUPT;
typedef struct _KINTERRUPT KINTERRUPT, *PKINTERRUPT;
typedef BOOLEAN (VEAPI KSERVICE_ROUTINE)(
    struct _KINTERRUPT *Interrupt,
    PVOID ServiceContext
);
typedef KSERVICE_ROUTINE *PKSERVICE_ROUTINE;

typedef VEASTATUS (VEAPI *POBIO_INTERRUPT_HANDLER)(
    PVOID TargetObject, // DEVICE_OBJECT atau DRIVER_OBJECT
    POIP Oip            // Paket OIP yang sedang diproses
);

#define DPRINT(fmt, ...) \
    do { \
        KdPrintf("[%s:%d] ", __FILE__, __LINE__); \
        KdPrintf(fmt, ##__VA_ARGS__); \
    } while (0)

// IRQL LEVEL
#define PASSIVE_LEVEL       0   // Normal user/kernel execution
#define APC_LEVEL           1   // Asynchronous Procedure Calls
#define DISPATCH_LEVEL      2   // Thread Scheduler & DPCs
#define SYNCH_LEVEL         DISPATCH_LEVEL

// DIRQL (Device IRQLs) berada di rentang 3 - 11
#define DIRQL_MIN           3
#define DIRQL_MAX           11

#define PROFILE_LEVEL       12  // Profiling timer
#define CLOCK_LEVEL         13  // System Clock/Timer Interrupt
#define IPI_LEVEL           14  // Inter-Processor Interrupt (SMP)
#define HIGH_LEVEL          15  // Interrupts disabled / Critical

#define OIP_IOCTL_CODE(DeviceType, Function, Method, Access) \
    (((ULONG)(DeviceType) << 16) | ((ULONG)(Access) << 14) | \
     ((ULONG)(Function) << 2) | ((ULONG)(Method)))

//
// File Device Type
//
#define FILE_DEVICE_BEEP                  0x00000001
#define FILE_DEVICE_CD_ROM                0x00000002
#define FILE_DEVICE_CD_ROM_FILE_SYSTEM    0x00000003
#define FILE_DEVICE_CONTROLLER            0x00000004
#define FILE_DEVICE_DATALINK              0x00000005
#define FILE_DEVICE_DFS                   0x00000006
#define FILE_DEVICE_DISK                  0x00000007
#define FILE_DEVICE_DISK_FILE_SYSTEM      0x00000008
#define FILE_DEVICE_FILE_SYSTEM           0x00000009
#define FILE_DEVICE_INPORT_PORT           0x0000000a
#define FILE_DEVICE_KEYBOARD              0x0000000b
#define FILE_DEVICE_MAILSLOT              0x0000000c
#define FILE_DEVICE_MIDI_IN               0x0000000d
#define FILE_DEVICE_MIDI_OUT              0x0000000e
#define FILE_DEVICE_MOUSE                 0x0000000f
#define FILE_DEVICE_MULTI_UNC_PROVIDER    0x00000010
#define FILE_DEVICE_NAMED_PIPE            0x00000011
#define FILE_DEVICE_NETWORK               0x00000012
#define FILE_DEVICE_NETWORK_BROWSER       0x00000013
#define FILE_DEVICE_NETWORK_FILE_SYSTEM   0x00000014
#define FILE_DEVICE_NULL                  0x00000015
#define FILE_DEVICE_PARALLEL_PORT         0x00000016
#define FILE_DEVICE_PHYSICAL_NETCARD      0x00000017
#define FILE_DEVICE_PRINTER               0x00000018
#define FILE_DEVICE_SCANNER               0x00000019
#define FILE_DEVICE_SERIAL_MOUSE_PORT     0x0000001a
#define FILE_DEVICE_SERIAL_PORT           0x0000001b
#define FILE_DEVICE_SCREEN                0x0000001c
#define FILE_DEVICE_SOUND                 0x0000001d
#define FILE_DEVICE_STREAMS               0x0000001e
#define FILE_DEVICE_TAPE                  0x0000001f
#define FILE_DEVICE_TAPE_FILE_SYSTEM      0x00000020
#define FILE_DEVICE_TRANSPORT             0x00000021
#define FILE_DEVICE_UNKNOWN               0x00000022
#define FILE_DEVICE_VIDEO                 0x00000023
#define FILE_DEVICE_VIRTUAL_DISK          0x00000024
#define FILE_DEVICE_WAVE_IN               0x00000025
#define FILE_DEVICE_WAVE_OUT              0x00000026
#define FILE_DEVICE_8042_PORT             0x00000027
#define FILE_DEVICE_NETWORK_REDIRECTOR    0x00000028
#define FILE_DEVICE_BATTERY               0x00000029
#define FILE_DEVICE_BUS_EXTENDER          0x0000002a
#define FILE_DEVICE_MODEM                 0x0000002b
#define FILE_DEVICE_VDM                   0x0000002c
#define FILE_DEVICE_MASS_STORAGE          0x0000002d
#define FILE_DEVICE_SMB                   0x0000002e
#define FILE_DEVICE_KS                    0x0000002f
#define FILE_DEVICE_CHANGER               0x00000030
#define FILE_DEVICE_SMARTCARD             0x00000031
#define FILE_DEVICE_ACPI                  0x00000032
#define FILE_DEVICE_DVD                   0x00000033
#define FILE_DEVICE_FULLSCREEN_VIDEO      0x00000034
#define FILE_DEVICE_DFS_FILE_SYSTEM       0x00000035
#define FILE_DEVICE_DFS_VOLUME            0x00000036
#define FILE_DEVICE_SERENUM               0x00000037
#define FILE_DEVICE_TERMSRV               0x00000038
#define FILE_DEVICE_KSEC                  0x00000039
#define FILE_DEVICE_FIPS                  0x0000003a
#define FILE_DEVICE_INFINIBAND            0x0000003b
#define FILE_DEVICE_VMBUS                 0x0000003e
#define FILE_DEVICE_CRYPT_PROVIDER        0x0000003f
#define FILE_DEVICE_WPD                   0x00000040
#define FILE_DEVICE_BLUETOOTH             0x00000041
#define FILE_DEVICE_MT_COMPOSITE          0x00000042
#define FILE_DEVICE_MT_TRANSPORT          0x00000043
#define FILE_DEVICE_BIOMETRIC             0x00000044
#define FILE_DEVICE_PMI                   0x00000045
#define FILE_DEVICE_EHSTOR                0x00000046
#define FILE_DEVICE_DEVAPI                0x00000047
#define FILE_DEVICE_GPIO                  0x00000048
#define FILE_DEVICE_USBEX                 0x00000049
#define FILE_DEVICE_CONSOLE               0x00000050
#define FILE_DEVICE_NFP                   0x00000051
#define FILE_DEVICE_SYSENV                0x00000052
#define FILE_DEVICE_VIRTUAL_BLOCK         0x00000053
#define FILE_DEVICE_POINT_OF_SERVICE      0x00000054
#define FILE_DEVICE_STORAGE_REPLICATION   0x00000055
#define FILE_DEVICE_TRUST_ENV             0x00000056
#define FILE_DEVICE_UCM                   0x00000057
#define FILE_DEVICE_UCMTCPCI              0x00000058
#define FILE_DEVICE_PERSISTENT_MEMORY     0x00000059
#define FILE_DEVICE_NVDIMM                0x0000005a
#define FILE_DEVICE_HOLOGRAPHIC           0x0000005b
#define FILE_DEVICE_SDFXHCI               0x0000005c
#define FILE_DEVICE_UCMUCSI               0x0000005d

typedef VOID
(VEAPI KSTART_ROUTINE)(
  _In_ PVOID StartContext);
typedef KSTART_ROUTINE *PKSTART_ROUTINE;

struct _VEAPI_CALLOUTS_FPNS;
typedef struct _VEAPI_CALLOUTS_FPNS *PVEAPI_CALLOUTS_FPNS;

typedef struct _VEAGDI_SURFACE {
    ULONG   Width;              /* Lebar dalam pixel (misal: 800) */
    ULONG   Height;             /* Tinggi dalam pixel (misal: 600) */
    ULONG   Pitch;              /* Bytes per scanline (misal: 3200) */
    ULONG   BitsPerPixel;       /* 32 bpp */
    ULONG   BytesPerPixel;      /* 4 byte (BitsPerPixel / 8) */
    PVOID   Scan0;              /* Pointer ke baris pixel pertama (LFB / RAM buffer) */
    SIZE_T  BufferSize;         /* Total ukuran buffer dalam byte */
    BOOLEAN IsPrimary;          /* TRUE kalau nunjuk langsung ke VRAM/LFB */

    /* Mask warna dari VIDEO_MODE_INFORMATION */
    ULONG   RedMask;
    ULONG   GreenMask;
    ULONG   BlueMask;
} VEAGDI_SURFACE, *PVEAGDI_SURFACE;

typedef struct _VEAGDI_DRIVER_FUNCTIONS {
    PVOID   DriverContext;
    DHPDEV  (VEAPI *DrvEnablePDEV)(PVOID DriverContext,
                                   PVIDEO_MODE_INFORMATION ModeInfo,
                                   HDEV hdev);
    VOID    (VEAPI *DrvCompletePDEV)(DHPDEV dhpdev, HDEV hdev);
    VOID    (VEAPI *DrvDisablePDEV)(DHPDEV dhpdev);
    BOOLEAN (VEAPI *DrvEnableSurface)(DHPDEV dhpdev, PVEAGDI_SURFACE OutSurface);
    VOID    (VEAPI *DrvDisableSurface)(DHPDEV dhpdev);
    BOOLEAN (VEAPI *DrvBitBlt)(PVEAGDI_SURFACE Dst, PVEAGDI_SURFACE Src,
                               LONG DstX, LONG DstY, ULONG W, ULONG H, LONG SrcX, LONG SrcY);
    BOOLEAN (VEAPI *DrvFillRect)(PVEAGDI_SURFACE Dst, LONG X, LONG Y,
                                 ULONG W, ULONG H, ULONG ColorARGB);
    VOID    (VEAPI *DrvPresentRect)(DHPDEV dhpdev, LONG X, LONG Y, ULONG W, ULONG H);
    VOID    (VEAPI *DrvMovePointer)(DHPDEV dhpdev, LONG X, LONG Y);
} VEAGDI_DRIVER_FUNCTIONS, *PVEAGDI_DRIVER_FUNCTIONS;

#endif