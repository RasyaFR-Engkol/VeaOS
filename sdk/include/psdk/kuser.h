#pragma once

typedef struct _KUSER_SHARED_DATA {
    ULONG         TickCountLowDeprecated;
    ULONG         TickCountMultiplier;

    volatile KSYSTEM_TIME InterruptTime;
    volatile KSYSTEM_TIME SystemTime;
    volatile KSYSTEM_TIME TimeZoneBias;

    USHORT        ImageNumberLow;
    USHORT        ImageNumberHigh;

    CHAR          NtSystemRoot[260];

    ULONG         MaxStackTraceDepth;
    ULONG         CryptoExponent;
    ULONG         TimeZoneId;
    ULONG         LargePageMinimum;
    ULONG         Reserved2[7];

    ULONG         NtProductType;
    BOOLEAN       ProductTypeIsValid;
    UCHAR         Reserved0[3];

    ULONG         NtMajorVersion;
    ULONG         NtMinorVersion;

    BOOLEAN       ProcessorFeatures[64];

    ULONG         Reserved1;
    ULONG         Reserved3;
    volatile ULONG TimeSlip;
    ULONG         AlternativeArchitecture;
    ULONG         AltArchitecturePad[1];

    LARGE_INTEGER SystemExpirationDate;
    ULONG         SuiteMask;
    BOOLEAN       KdDebuggerEnabled;
    UCHAR         MitigationPolicies;
    UCHAR         Reserved6[2];

    volatile ULONG ActiveConsoleId;
    volatile ULONG DismountCount;
    ULONG         ComPlusPackage;
    ULONG         LastSystemRITEventTickCount;
    ULONG         NumberOfPhysicalPages;
    BOOLEAN       SafeBootMode;
    UCHAR         Reserved12[3];

    ULONG         SharedDataFlags;
    ULONG         DataFlagsPad[1];

    ULONGLONG     TestRetInstruction;
    LONGLONG      QpcFrequency;
    ULONG         SystemCall;
    ULONG         SystemCallPad0;
    ULONGLONG     SystemCallPad[2];

    union {
        volatile KSYSTEM_TIME TickCount;
        volatile ULONG64      TickCountQuad;
    };
} KUSER_SHARED_DATA, *PKUSER_SHARED_DATA;