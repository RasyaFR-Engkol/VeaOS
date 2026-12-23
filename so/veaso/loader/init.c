/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : init.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 08-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file init.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define LDRP_DLL_DIR   "/D1P1:/VeaOS/SystemReserved/"

LONG LdrpProcessInitialized = 0;
PVOID VeaSoBase;
PEB_LDR_DATA LdrpPebLdr;
LDR_MODULE   LdrpExeModule;
LDR_MODULE   LdrpVeaSoModule;

/* PRIVATE ****************************************************************/

VEASTATUS LdrpLoadDependencies(IN PLDR_MODULE Mod);
VEASTATUS LdrpParseDynamic(IN PLDR_MODULE Mod);
VEASTATUS
VEAPI
LdrpMapModule(
    IN  PCSTR Name,
    IN  PCSTR FullPath,
    OUT PLDR_MODULE *OutModule
);
VOID LdrpRunInitRoutines(IN PVOID Context);
VOID VEAPI LdrpRunThreadInitRoutines(VOID);
VOID VEAPI LdrpRunThreadFiniRoutines(VOID);
VOID VEAPI LdrpRunFiniRoutines(IN PVOID Context);
VEASTATUS
VEAPI
LdrDisableThreadCalloutsForDll(IN PVOID BaseAddress);

VEASTATUS
VEAPI
LdrpMapKnownDll(
    IN  PCSTR Name,
    OUT PLDR_MODULE *OutModule
);

VOID
LdrpSetModuleName(PLDR_MODULE Mod, PCSTR Name)
{
    ULONG i;
    for (i = 0; i < sizeof(Mod->Name) - 1 && Name[i]; i++)
        Mod->Name[i] = Name[i];
    Mod->Name[i] = '\0';
}

VOID
LdrpInsertModule(PLDR_MODULE Mod)
{
    InsertTailList(&LdrpPebLdr.InLoadOrderModuleList, &Mod->InLoadOrderLinks);
}

PLDR_MODULE
VEAPI
LdrpFindModuleByName(IN PCSTR Name)
{
    PLIST_ENTRY Head = &LdrpPebLdr.InLoadOrderModuleList;
    PLIST_ENTRY E;

    for (E = Head->Flink; E != Head; E = E->Flink)
    {
        PLDR_MODULE M = CONTAINING_RECORD(E, LDR_MODULE, InLoadOrderLinks);
        if (RtlRawStringCompare(M->Name, Name) == 0)
            return M;
    }
    return NULL;
}

static VOID
LdrpInitializeLoaderData(IN PPEB Peb, IN PVOID VeaSo)
{
    RtlZeroMemory(&LdrpPebLdr, sizeof(LdrpPebLdr));
    LdrpPebLdr.Length = sizeof(PEB_LDR_DATA);
    InitializeListHead(&LdrpPebLdr.InLoadOrderModuleList);
    InitializeListHead(&LdrpPebLdr.InMemoryOrderModuleList);
    InitializeListHead(&LdrpPebLdr.InInitializationOrderModuleList);

    /* EXE utama */
    LdrpExeModule.Base      = Peb->ImageBaseAddress;
    LdrpExeModule.LoadCount = -1;
    LdrpExeModule.Flags     = LDRP_FLAG_EXE;
    LdrpSetModuleName(&LdrpExeModule, "<exe>");
    LdrpInsertModule(&LdrpExeModule);

    /* veaso.so (sudah direlokasi di awal LdrpInitializeProcessMinimal) */
    LdrpVeaSoModule.Base      = VeaSo;
    LdrpVeaSoModule.LoadCount = -1;
    LdrpVeaSoModule.Flags     = LDRP_FLAG_PROCESSED;
    LdrpSetModuleName(&LdrpVeaSoModule, "veaso.so");
    LdrpInsertModule(&LdrpVeaSoModule);

    LdrpPebLdr.Initialized = TRUE;
    Peb->Ldr = &LdrpPebLdr;
}

static ULONG_PTR
VEAPI
LdrpResolveGlobalSymbol(IN PCSTR SymbolName)
{
    PLIST_ENTRY Head = &LdrpPebLdr.InLoadOrderModuleList;
    PLIST_ENTRY E;

    for (E = Head->Flink; E != Head; E = E->Flink)
    {
        PLDR_MODULE M = CONTAINING_RECORD(E, LDR_MODULE, InLoadOrderLinks);
        ULONG_PTR Addr;

        if (M->Flags & LDRP_FLAG_EXE) continue;

        Addr = RtlGetElfSymbolAddress((PELF32_EHDR)M->Base, (ULONG_PTR)M->Base, SymbolName);
        if (Addr) return Addr;
    }

    KdPrintf("[LDR/SYM] unresolved '%s'\n", SymbolName);
    return 0;
}

VOID
VEAPI
LdrpReadVeaImageHeader(IN PPEB Peb)
{
    ULONG_PTR HdrAddr;
    PVEA_IMAGE_HEADER Hdr;

    if (!Peb || !Peb->ImageBaseAddress)
        return;

    /* Default fallback kalau binary lama belum punya VeaImageHeader */
    Peb->ImageSubsystem = VEA_SUBSYSTEM_WINDOWS_GUI;

    HdrAddr = RtlGetElfSymbolAddress(
        (PELF32_EHDR)Peb->ImageBaseAddress,
        (ULONG_PTR)Peb->ImageBaseAddress,
        "VeaImageHeader"
    );
    if (!HdrAddr)
        return;

    Hdr = (PVEA_IMAGE_HEADER)HdrAddr;
    if (Hdr->Magic != VEA_IMG_MAGIC)
        return;

    Peb->ImageSubsystem             = Hdr->Subsystem;
    Peb->ImageSubsystemMajorVersion = Hdr->MajorSubsystemVersion;
    Peb->ImageSubsystemMinorVersion = Hdr->MinorSubsystemVersion;
    Peb->HeapSegmentReserve         = Hdr->SizeOfHeapReserve;
    Peb->HeapSegmentCommit          = Hdr->SizeOfHeapCommit;
    Peb->MinimumStackCommit         = Hdr->SizeOfStackCommit;
}

VEASTATUS
VEAPI
LdrpInitializeProcessMinimal(
    IN PKTRAP_FRAME ContextFrame,
    IN PVOID SysArg1
)
{
    PPEB Peb;
    VEASTATUS Status;

    if (SysArg1)
    {
        Status = RtlApplyElfRelocations((PELF32_EHDR)SysArg1, (ULONG_PTR)SysArg1, NULL);
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    VeaSoBase = SysArg1;
    Peb = NtCurrentPeb();
    LdrpInitializeLoaderData(Peb, SysArg1);
    LdrpExeModule.EntryPoint = ContextFrame ? (PVOID)ContextFrame->Eax : NULL;

    LdrpReadVeaImageHeader(Peb);

    if (Peb && !Peb->ProcessHeap)
    {
        Peb->ProcessHeap = RtlCreateHeap(
            HEAP_GROWABLE,
            NULL,
            Peb->HeapSegmentReserve ? Peb->HeapSegmentReserve : 0x100000,
            Peb->HeapSegmentCommit  ? Peb->HeapSegmentCommit  : 0x10000,
            NULL,
            NULL
        );
        if (!Peb->ProcessHeap)
        {
            return STATUS_NO_MEMORY;
        }
    }

    Status = LdrpParseDynamic(&LdrpExeModule);
    if (VEA_SUCCESS(Status))
    {
        Status = LdrpLoadDependencies(&LdrpExeModule);
    }
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    {
        PLIST_ENTRY E;
        for (E = LdrpPebLdr.InInitializationOrderModuleList.Flink;
             E != &LdrpPebLdr.InInitializationOrderModuleList;
             E = E->Flink)
        {
            PLDR_MODULE M = CONTAINING_RECORD(E, LDR_MODULE, InInitializationOrderLinks);
            if (M->Flags & LDRP_FLAG_PROCESSED) continue;

            Status = RtlApplyElfRelocations((PELF32_EHDR)M->Base,
                                            (ULONG_PTR)M->Base,
                                            LdrpResolveGlobalSymbol);
            if (!VEA_SUCCESS(Status)) return Status;
            M->Flags |= LDRP_FLAG_PROCESSED;
        }

        if (LdrpExeModule.Base)
        {
            Status = RtlApplyElfRelocations((PELF32_EHDR)LdrpExeModule.Base,
                                            (ULONG_PTR)LdrpExeModule.Base,
                                            LdrpResolveGlobalSymbol);
            if (!VEA_SUCCESS(Status)) return Status;
        }
    }

    LdrpRunInitRoutines(ContextFrame);

    if (ContextFrame && ContextFrame->Eax != 0)
    {
        ContextFrame->Eip = ContextFrame->Eax;
    }

    return STATUS_SUCCESS;
}

VOID
VEAPI
LdrpInitializeThreadMinimal(
    IN PKTRAP_FRAME Context
)
{
    PTEB Teb = NtCurrentTeb();

    if (Teb)
    {
        Teb->LastStatusValue = STATUS_SUCCESS;
    }

    LdrpRunThreadInitRoutines();

    if (Context && Context->Eax != 0)
    {
        Context->Eip = Context->Eax;
    }
}

static
BOOLEAN
LdrpIsDriveOrRootPath(
    IN  PCSTR    Name,
    OUT PBOOLEAN NeedsLeadingSlash
)
{
    *NeedsLeadingSlash = FALSE;

    if (!Name || Name[0] == '\0')
    {
        return FALSE;
    }

    /* Sudah diawali '/' atau '\', misal "/D1P1:/..." atau "/SystemRoot/..." */
    if (Name[0] == '/' || Name[0] == '\\')
    {
        return TRUE;
    }

    /* Diawali volume/drive prefix (ada ':' sebelum '/' pertama), misal "D1P1:/..." */
    for (ULONG i = 0; Name[i] != '\0'; i++)
    {
        if (Name[i] == ':')
        {
            *NeedsLeadingSlash = TRUE;
            return TRUE;
        }
        if (Name[i] == '/' || Name[i] == '\\')
        {
            break;
        }
    }

    return FALSE;
}

static
PCSTR
LdrpGetBaseName(
    IN PCSTR Path
)
{
    PCSTR Base = Path;
    for (PCSTR P = Path; *P != '\0'; P++)
    {
        if (*P == '/' || *P == '\\' || *P == ':')
        {
            Base = P + 1;
        }
    }
    return Base;
}

VEASTATUS
VEAPI
LdrpLoadDependency(IN PCSTR Name, OUT PLDR_MODULE *OutMod)
{
    CHAR Path[255];
    PCSTR BaseName;
    PLDR_MODULE Mod;
    ULONG Dl = sizeof(LDRP_DLL_DIR) - 1, Nl = 0;
    BOOLEAN NeedsSlash = FALSE;
    VEASTATUS Status;

    if (!Name || !OutMod)
    {
        return STATUS_INVALID_PARAMETER;
    }

    BaseName = LdrpGetBaseName(Name);

    /* Sudah termuat? Kalau sedang LOADING berarti siklus: terima saja */
    Mod = LdrpFindModuleByName(BaseName);
    if (!Mod && BaseName != Name)
    {
        Mod = LdrpFindModuleByName(Name);
    }
    if (Mod)
    {
        if (Mod->LoadCount != -1) Mod->LoadCount++;
        *OutMod = Mod;
        return STATUS_SUCCESS;
    }

    Status = LdrpMapKnownDll(Name, &Mod);

    if (!VEA_SUCCESS(Status))
    {
        while (Name[Nl]) Nl++;

        if (LdrpIsDriveOrRootPath(Name, &NeedsSlash))
        {
            ULONG Extra = NeedsSlash ? 1 : 0;
            if (Extra + Nl + 1 > sizeof(Path)) return STATUS_NAME_TOO_LONG;

            if (NeedsSlash)
            {
                Path[0] = '/';
            }
            RtlCopyMemory(Path + Extra, (PSTR)Name, Nl + 1);
        }
        else
        {
            if (Dl + Nl + 1 > sizeof(Path)) return STATUS_NAME_TOO_LONG;
            RtlCopyMemory(Path, LDRP_DLL_DIR, Dl);
            RtlCopyMemory(Path + Dl, (PSTR)Name, Nl + 1);
        }

        Status = LdrpMapModule(BaseName, Path, &Mod);
        if (!VEA_SUCCESS(Status)) return Status;
    }

    Mod->Flags |= LDRP_FLAG_LOADING;

    Status = LdrpParseDynamic(Mod);
    if (VEA_SUCCESS(Status))
        Status = LdrpLoadDependencies(Mod); 

    Mod->Flags &= ~LDRP_FLAG_LOADING;

    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LDR] gagal memuat '%s': 0x%08X\n", Name, Status);
        return Status;      /* cleanup modul gagal: TODO, lihat catatan */
    }

    /* Post-order: dependensi sudah masuk duluan, jadi daftar init berurutan leaf-first */
    InsertTailList(&LdrpPebLdr.InInitializationOrderModuleList,
                   &Mod->InInitializationOrderLinks);

    *OutMod = Mod;
    return STATUS_SUCCESS;
}

VEASTATUS
LdrpLoadDependencies(IN PLDR_MODULE Mod)
{
    PELF32_DYN D;
    PLDR_MODULE Dep;
    VEASTATUS Status;

    for (D = Mod->Dynamic; D->d_tag != DT_NULL; D++)
    {
        if (D->d_tag != DT_NEEDED) continue;

        Status = LdrpLoadDependency(Mod->StrTab + D->d_un.d_val, &Dep);
        if (!VEA_SUCCESS(Status)) return Status;
    }
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
LdrLoadDll(
    IN PCSTR SearchPath OPTIONAL,
    IN PULONG DllCharacteristics OPTIONAL,
    IN PANSI_STRING DllName,
    OUT PVOID *BaseAddress
)
{
    PLDR_MODULE Mod = NULL;
    PLIST_ENTRY E;
    VEASTATUS Status;

    (VOID)SearchPath;
    (VOID)DllCharacteristics;

    if (!DllName || !DllName->Buffer || !BaseAddress)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *BaseAddress = NULL;

    /* 1. Map modul + seluruh dependensi DT_NEEDED-nya (otomatis cek duplikat) */
    Status = LdrpLoadDependency(DllName->Buffer, &Mod);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    /* 2. Relokasi hanya modul baru yang belum berstatus LDRP_FLAG_PROCESSED */
    for (E = LdrpPebLdr.InInitializationOrderModuleList.Flink;
         E != &LdrpPebLdr.InInitializationOrderModuleList;
         E = E->Flink)
    {
        PLDR_MODULE M = CONTAINING_RECORD(E, LDR_MODULE, InInitializationOrderLinks);
        if (M->Flags & LDRP_FLAG_PROCESSED)
        {
            continue;
        }

        Status = RtlApplyElfRelocations((PELF32_EHDR)M->Base,
                                        (ULONG_PTR)M->Base,
                                        LdrpResolveGlobalSymbol);
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }

        M->Flags |= LDRP_FLAG_PROCESSED;
    }

    /* 3. Jalankan .init / .init_array / DllMain hanya untuk modul baru (belum LDRP_FLAG_INITED) */
    LdrpRunInitRoutines(NULL);

    *BaseAddress = Mod->Base;
    return STATUS_SUCCESS;
}

VOID
VEAPI
LdrpInit(
    IN PKTRAP_FRAME Context,
    IN PVOID SysArg1,
    IN PVOID SysArg2
)
{
    PPEB Peb = NtCurrentPeb();
    LONG Prev = _InterlockedCompareExchange(&LdrpProcessInitialized, 1, 0);

    /* Proses dianggap belum di-init jika Prev == 0 ATAU ProcessHeap di PEB per-proses masih NULL */
    if (Prev == 0 || (Peb && Peb->ProcessHeap == NULL))
    {
        VEASTATUS Status = LdrpInitializeProcessMinimal(Context, SysArg1);
        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[LDR/INIT] FAILED Status=0x%08X, terminating...\n", Status);
            VzTerminateProcess(NtCurrentProcess(), Status);
        }
    }
    else
    {
        LdrpInitializeThreadMinimal(Context);
    }

    VzContinue(Context, FALSE);

    VzTerminateProcess(NtCurrentProcess(), STATUS_APP_INIT_FAILURE);
}

VEASTATUS
VEAPI
LdrGetDllHandle(
    IN PCSTR SearchPath OPTIONAL,
    IN PULONG DllCharacteristics OPTIONAL,
    IN PANSI_STRING DllName,
    OUT PVOID *DllHandle
)
{
    CHAR NameBuf[128];
    PLDR_MODULE Mod;

    UNREFERENCED_PARAMETER(SearchPath);
    UNREFERENCED_PARAMETER(DllCharacteristics);

    if (!DllHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *DllHandle = NULL;

    /* Jika DllName kosong/NULL, kembalikan base EXE utama dari PEB */
    if (!DllName || !DllName->Buffer || DllName->Length == 0)
    {
        PPEB Peb = NtCurrentPeb();
        if (!Peb || !Peb->ImageBaseAddress)
        {
            return STATUS_DLL_NOT_FOUND;
        }

        *DllHandle = Peb->ImageBaseAddress;
        return STATUS_SUCCESS;
    }

    if (DllName->Length >= sizeof(NameBuf))
    {
        return STATUS_NAME_TOO_LONG;
    }

    RtlCopyMemory(NameBuf, DllName->Buffer, DllName->Length);
    NameBuf[DllName->Length] = '\0';

    Mod = LdrpFindModuleByName(NameBuf);
    if (!Mod)
    {
        return STATUS_DLL_NOT_FOUND;
    }

    *DllHandle = Mod->Base;
    return STATUS_SUCCESS;
}

/* EOF */