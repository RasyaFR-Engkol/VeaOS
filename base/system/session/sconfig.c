/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sconfig.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Session Config
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "session.h"

/* Revision History ------------------------------------------------------
 * DATE       : 16-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sconfig.c
 * --------------------------------------------------------------------- */

BOOLEAN SmpUseWinTerminal = FALSE;
BOOLEAN SmpMiniVeaMode = FALSE;
CHAR SmpSubSystemPath[260] = "/D1P1:/VeaOS/SystemReserved/csrss.elf";
CHAR SmpSessionUiPath[260] = "/D1P1:/VeaOS/SystemReserved/VeaLogon.elf";
CHAR SmpVeapiPath[260]     = "/D1P1:/VeaOS/SystemReserved/veapi.ko";
PCHAR SmpDefaultEnvironment = NULL;

BOOLEAN
SmpStrEqualI(
    IN PCHAR Str1,
    IN PCHAR Str2
)
{
    if (!Str1 || !Str2) return FALSE;

    while (*Str1 && *Str2)
    {
        CHAR c1 = *Str1;
        CHAR c2 = *Str2;
        if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
        if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
        if (c1 != c2) return FALSE;
        Str1++;
        Str2++;
    }

    return (*Str1 == '\0' && *Str2 == '\0');
}

static
VOID
SmpCopyStringSafe(
    OUT PCHAR Dest,
    IN ULONG DestSize,
    IN PCHAR Src,
    IN ULONG SrcLen
)
{
    ULONG CopyLen = SrcLen;
    if (CopyLen >= DestSize)
    {
        CopyLen = DestSize - 1;
    }
    RtlCopyMemory(Dest, Src, CopyLen);
    Dest[CopyLen] = '\0';
}

static
PCHAR
SmpFindEnvVarInBlock(
    IN PCHAR EnvBlock,
    IN PCHAR VarName
)
{
    PCHAR Cursor = EnvBlock;
    ULONG NameLen = 0;

    if (!EnvBlock || !VarName) return NULL;
    while (VarName[NameLen]) NameLen++;

    while (*Cursor != '\0')
    {
        ULONG EntryLen = 0;
        while (Cursor[EntryLen] != '\0') EntryLen++;

        if (EntryLen > NameLen && Cursor[NameLen] == '=')
        {
            BOOLEAN Match = TRUE;
            for (ULONG i = 0; i < NameLen; i++)
            {
                CHAR c1 = Cursor[i];
                CHAR c2 = VarName[i];
                if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
                if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
                if (c1 != c2) { Match = FALSE; break; }
            }
            if (Match)
            {
                return Cursor + NameLen + 1; /* Return pointer tepat setelah '=' */
            }
        }
        Cursor += (EntryLen + 1);
    }

    return NULL;
}

static
VOID
SmpExpandEnvString(
    IN PCHAR EnvBlock,
    IN PCHAR Src,
    OUT PCHAR Dst,
    IN ULONG DstSize
)
{
    ULONG OutPos = 0;

    while (*Src && OutPos < DstSize - 1)
    {
        if (*Src == '%')
        {
            PCHAR EndPct = Src + 1;
            while (*EndPct && *EndPct != '%') EndPct++;

            if (*EndPct == '%' && (EndPct > Src + 1))
            {
                CHAR TokenName[64];
                ULONG TokenLen = (ULONG)(EndPct - (Src + 1));
                if (TokenLen >= sizeof(TokenName)) TokenLen = sizeof(TokenName) - 1;

                RtlCopyMemory(TokenName, Src + 1, TokenLen);
                TokenName[TokenLen] = '\0';

                PCHAR Resolved = SmpFindEnvVarInBlock(EnvBlock, TokenName);
                if (Resolved)
                {
                    while (*Resolved && OutPos < DstSize - 1)
                    {
                        Dst[OutPos++] = *Resolved++;
                    }
                    Src = EndPct + 1;
                    continue;
                }
            }
        }

        Dst[OutPos++] = *Src++;
    }

    Dst[OutPos] = '\0';
}

static
VOID
SmpAppendEnvEntry(
    IN OUT PCHAR EnvBlock,
    IN ULONG MaxBlockSize,
    IN PCHAR Name,
    IN PCHAR Value
)
{
    PCHAR Cursor = EnvBlock;
    ULONG UsedBytes = 0;

    /* Geser ke akhir blok (tepat di null-terminator kedua) */
    while (*Cursor != '\0')
    {
        while (*Cursor++ != '\0');
    }

    UsedBytes = (ULONG)((ULONG_PTR)Cursor - (ULONG_PTR)EnvBlock);

    ULONG NameLen = 0, ValLen = 0;
    while (Name[NameLen]) NameLen++;
    while (Value[ValLen]) ValLen++;

    if (UsedBytes + NameLen + 1 + ValLen + 2 >= MaxBlockSize)
    {
        KdPrintf("[SMSS/Env] Buffer environment penuh, skip %s\n", Name);
        return;
    }

    RtlCopyMemory(Cursor, Name, NameLen);
    Cursor += NameLen;
    *Cursor++ = '=';
    RtlCopyMemory(Cursor, Value, ValLen);
    Cursor += ValLen;
    *Cursor++ = '\0';
    *Cursor   = '\0'; /* Double-null terminator wajib buat RtlpInitEnvironment */
}

VOID
VEAPI
SmpInspectEnvironment(
    IN PCHAR EnvBlock
)
{
    PCHAR Cursor = EnvBlock;

    if (!Cursor)
    {
        KdPrintf("[SMSS] Warning: envp NULL!\n");
        return;
    }

    KdPrintf("[SMSS] Environment Block:\n");
    while (*Cursor != '\0')
    {
        ULONG Len = 0;
        KdPrintf("  -> %s\n", Cursor);
        while (Cursor[Len] != '\0') Len++;
        Cursor += (Len + 1);
    }
}

VEASTATUS
VEAPI
SmpBuildSystemEnvironment(
    IN PCHAR BootEnvp OPTIONAL
)
{
    PVOID EnvBuffer = NULL;
    SIZE_T EnvMaxSize = 4096;
    OBJECT_ATTRIBUTES KeyAttr;
    ANSI_STRING KeyPath;
    HANDLE EnvKeyHandle = NULL;
    VEASTATUS Status;

    Status = VzAllocateVirtualMemory(
        NtCurrentProcess(),
        &EnvBuffer,
        0,
        &EnvMaxSize,
        MEM_RESERVE | MEM_COMMIT,
        PAGE_READWRITE
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[SMSS/Env] Gagal alokasi EnvBlock: 0x%08X\n", Status);
        return Status;
    }

    RtlZeroMemory(EnvBuffer, EnvMaxSize);
    SmpDefaultEnvironment = (PCHAR)EnvBuffer;

    /* 1. Warisi envp dari bootloader/kernel jika ada */
    if (BootEnvp)
    {
        PCHAR Cursor = BootEnvp;
        while (*Cursor != '\0')
        {
            ULONG Len = 0;
            while (Cursor[Len] != '\0') Len++;

            BOOLEAN IsPathKey = (Len >= 5 &&
                                (Cursor[0] == 'P' || Cursor[0] == 'p') &&
                                (Cursor[1] == 'A' || Cursor[1] == 'a') &&
                                (Cursor[2] == 'T' || Cursor[2] == 't') &&
                                (Cursor[3] == 'H' || Cursor[3] == 'h') &&
                                Cursor[4] == '=');

            if (!IsPathKey)
            {
                PCHAR DstCursor = SmpDefaultEnvironment;
                while (*DstCursor != '\0') { while (*DstCursor++ != '\0'); }
                RtlCopyMemory(DstCursor, Cursor, Len + 1);
                DstCursor[Len + 1] = '\0';
            }

            Cursor += (Len + 1);
        }
    }

    /* 2. Pastikan SYSTEMROOT tersedia sebelum ekspansi %SYSTEMROOT% */
    if (!SmpFindEnvVarInBlock(SmpDefaultEnvironment, "SYSTEMROOT"))
    {
        SmpAppendEnvEntry(SmpDefaultEnvironment, (ULONG)EnvMaxSize, "SYSTEMROOT", "/SystemRoot");
    }

    /* 3. Baca semua value di VeaKey SessionManager/Environment */
    RtlInitAnsiString(&KeyPath, "/REGISTRY/MACHINE/SYSTEM/CurrentControlSet/Control/SessionManager/Environment");
    InitializeObjectAttributes(&KeyAttr, &KeyPath, 0, NULL, NULL);

    Status = VzOpenVeaKey(&EnvKeyHandle, KEY_READ, &KeyAttr);
    if (VEA_SUCCESS(Status))
    {
        for (ULONG Index = 0; ; Index++)
        {
            CHAR ValName[64];
            CHAR RawData[260];
            CHAR ExpandedData[512];
            ULONG NameLen = sizeof(ValName) - 1;
            ULONG DataLen = sizeof(RawData) - 1;
            ULONG ValueType = 0;

            RtlZeroMemory(ValName, sizeof(ValName));
            RtlZeroMemory(RawData, sizeof(RawData));

            Status = VzEnumerateValueKey(
                EnvKeyHandle,
                Index,
                ValName,
                sizeof(ValName),
                &NameLen,
                &ValueType,
                RawData,
                sizeof(RawData) - 1,
                &DataLen
            );

            if (!VEA_SUCCESS(Status))
            {
                break; /* STATUS_NO_MORE_ENTRIES */
            }

            ValName[NameLen] = '\0';
            RawData[DataLen] = '\0';

            if (ValueType == FILE_KEY_STRING && DataLen > 0)
            {
                SmpExpandEnvString(SmpDefaultEnvironment, RawData, ExpandedData, sizeof(ExpandedData));
                SmpAppendEnvEntry(SmpDefaultEnvironment, (ULONG)EnvMaxSize, ValName, ExpandedData);
            }
        }

        VzClose(EnvKeyHandle);
    }
    else
    {
        KdPrintf("[SMSS/Env] Key Environment belum ada di VeaKey (0x%08X), pakai fallback.\n", Status);
        SmpAppendEnvEntry(SmpDefaultEnvironment, (ULONG)EnvMaxSize, "Path", "D1P1:/;/SystemRoot;/SystemRoot/drivers");
    }

    /* Debug print hasil akhir untuk memastikan %SYSTEMROOT% sudah ter-expand */
    SmpInspectEnvironment(SmpDefaultEnvironment);
    return STATUS_SUCCESS;
}

VOID
VEAPI
SmpParseCommandLine(
    IN int argc,
    IN char *argv[]
)
{
    for (int i = 1; i < argc; i++)
    {
        if (!argv[i]) continue;

        if (SmpStrEqualI(argv[i], "/WinTerminal"))
        {
            SmpUseWinTerminal = TRUE;
        }
        else if (SmpStrEqualI(argv[i], "/MiniVea"))
        {
            SmpMiniVeaMode = TRUE;
        }
    }
}

static
BOOLEAN
SmpQueryRegistryString(
    IN HANDLE KeyHandle,
    IN PCHAR ValueNameStr,
    OUT PCHAR OutBuffer,
    IN ULONG OutBufferSize
)
{
    ANSI_STRING ValueName;
    CHAR DataBuffer[260];
    ULONG ValueType = 0;
    ULONG ResultLength = 0;
    VEASTATUS Status;

    RtlInitAnsiString(&ValueName, ValueNameStr);
    RtlZeroMemory(DataBuffer, sizeof(DataBuffer));

    Status = VzQueryValueKey(
        KeyHandle,
        &ValueName,
        &ValueType,
        DataBuffer,
        sizeof(DataBuffer),
        &ResultLength
    );

    /* Sesuaikan VKEY_SZ / REG_SZ (nilai 1) sesuai enum tipe di header vk.h */
    if (!VEA_SUCCESS(Status) || ValueType != FILE_KEY_STRING || ResultLength == 0)
    {
        return FALSE;
    }

    SmpCopyStringSafe(OutBuffer, OutBufferSize, DataBuffer, ResultLength);
    return TRUE;
}

VEASTATUS
VEAPI
SmpLoadConfiguration(
    IN int argc,
    IN char *argv[],
    IN PCHAR envp
)
{
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING KeyPath;
    HANDLE SmssKeyHandle = NULL;
    VEASTATUS Status;

    SmpInspectEnvironment(envp);
    SmpParseCommandLine(argc, argv);

    /* Coba buka key Session Manager di Registry */
    RtlInitAnsiString(&KeyPath, "/Registry/Machine/System/CurrentControlSet/Control/SessionManager");
    InitializeObjectAttributes(&ObjAttr, &KeyPath, 0, NULL, NULL);

    Status = VzOpenVeaKey(&SmssKeyHandle, KEY_READ, &ObjAttr);
    if (VEA_SUCCESS(Status))
    {
        SmpQueryRegistryString(SmssKeyHandle, "SubSystem", SmpSubSystemPath, sizeof(SmpSubSystemPath));
        SmpQueryRegistryString(SmssKeyHandle, "InitialCommand", SmpSessionUiPath, sizeof(SmpSessionUiPath));
        VzClose(SmssKeyHandle);
    }
    else
    {
        KdPrintf("[SMSS] Key registry isn't exist or failed (0x%08X), use default config.\n", Status);
    }

    /* Boot flag /CLIMODE (/WinTerminal) menimpa target UI default */
    if (SmpUseWinTerminal)
    {
        SmpCopyStringSafe(
            SmpSessionUiPath,
            sizeof(SmpSessionUiPath),
            "/D1P1:/VeaOS/SystemReserved/winterm.elf",
            39
        );
    }

    return STATUS_SUCCESS;
}

/* EOF */
