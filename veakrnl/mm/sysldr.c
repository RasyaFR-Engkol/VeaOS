/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sysldr.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : System Loader
 ----- Effective since 10-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>


/* Revision History ------------------------------------------------------
 * DATE       : 31-10-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sysldr.c
 * --------------------------------------------------------------------- */
extern POBJECT_TYPE MmSectionObjectType;

/* DEBUG */

VOID
MiDumpMemory(
    IN PVOID BaseAddress,
    IN ULONG Length
)
{
    PUCHAR Buffer = (PUCHAR)BaseAddress;
    
    DPRINT("=================== MEMORY DUMP @ %p (%u bytes) ===================\n", BaseAddress, Length);
    for (ULONG i = 0; i < Length; i += 16)
    {
        DPRINT("%08X: %02X %02X %02X %02X %02X %02X %02X %02X - %02X %02X %02X %02X %02X %02X %02X %02X\n",
               i,
               Buffer[i+0], Buffer[i+1], Buffer[i+2], Buffer[i+3],
               Buffer[i+4], Buffer[i+5], Buffer[i+6], Buffer[i+7],
               Buffer[i+8], Buffer[i+9], Buffer[i+10], Buffer[i+11],
               Buffer[i+12], Buffer[i+13], Buffer[i+14], Buffer[i+15]);
    }
    DPRINT("===================================================================\n");
}

ULONG_PTR
VEAPI
MiFindKernelExport(IN PCSTR SymbolName)
{
    if (!SymbolName) return 0;

    PVEA_EXPORT_ENTRY Entry = __veasymboltable_start;

    // Scan seksi .veasymboltable dari start sampai end (atau NULL terminator)
    while (Entry < __veasymboltable_end && Entry->Name != NULL)
    {
        LONG NameLen = RtlRawStringLength(SymbolName);
        
        if (RtlRawStringLength(Entry->Name) == NameLen &&
            RtlEqualMemory((PVOID)Entry->Name, (PVOID)SymbolName, NameLen))
        {
            /* KETEMU! Return Virtual Address murni fungsi kernel */
            return (ULONG_PTR)Entry->Address;
        }

        Entry++;
    }

    DPRINT("[MM/LDR] ERROR: Unresolved kernel symbol '%s'!\n", SymbolName);
    return 0;
}

VEASTATUS
VEAPI
LdrRelocateImage(
    IN PVOID BaseAddress,
    IN PKERNEL_SYMBOL_RESOLVER KernelResolver OPTIONAL
)
{
    PELF32_EHDR ElfHeader = (PELF32_EHDR)BaseAddress;

    if (!BaseAddress)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!RtlValidateElfHeader(ElfHeader, sizeof(ELF32_EHDR)))
    {
        DPRINT("[MM/LDR] Invalid ELF Header at %p!\n", BaseAddress);
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    if (ElfHeader->e_type == ET_REL && ElfHeader->e_shoff != 0)
    {
        PELF32_SHDR ShdrTable = (PELF32_SHDR)((ULONG_PTR)BaseAddress + ElfHeader->e_shoff);
        ULONG MaxFileEnd = ElfHeader->e_shoff + (ElfHeader->e_shnum * sizeof(ELF32_SHDR));

        for (ULONG i = 0; i < ElfHeader->e_shnum; i++)
        {
            if (ShdrTable[i].sh_type != SHT_NULL && ShdrTable[i].sh_type != SHT_NOBITS)
            {
                ULONG End = ShdrTable[i].sh_offset + ShdrTable[i].sh_size;
                if (End > MaxFileEnd) MaxFileEnd = End;
            }
        }

        ULONG Cursor = ALIGN_UP_BY(MaxFileEnd, 16);
        for (ULONG i = 0; i < ElfHeader->e_shnum; i++)
        {
            if ((ShdrTable[i].sh_flags & SHF_ALLOC) && ShdrTable[i].sh_type == SHT_NOBITS)
            {
                ULONG Align = ShdrTable[i].sh_addralign ? ShdrTable[i].sh_addralign : 16;
                Cursor = ALIGN_UP_BY(Cursor, Align);

                RtlZeroMemory((PUCHAR)BaseAddress + Cursor, ShdrTable[i].sh_size);
                ShdrTable[i].sh_offset = Cursor;
                Cursor += ShdrTable[i].sh_size;
            }
        }
    }

    PKERNEL_SYMBOL_RESOLVER Resolver = KernelResolver ? KernelResolver : MiFindKernelExport;

    VEASTATUS Status = RtlApplyElfRelocations(
        ElfHeader,
        (ULONG_PTR)BaseAddress,
        Resolver
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[MM/LDR] RtlApplyElfRelocations failed with status 0x%08X\n", Status);
        return Status;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
MiLoadImageSection(
    IN OUT PSECTION *SectionPtr,
    OUT PVOID *ImageBase,
    IN PANSI_STRING FileName,
    IN BOOLEAN SessionLoad,
    IN PDATA_TABLE_ENTRY LdrEntry
)
{
    PSECTION Section;
    VEASTATUS Status;
    PEPROCESS Process;
    PVOID TempBase = NULL;
    SIZE_T ViewSize = 0;
    LARGE_INTEGER SectionOffset;
    ULONG ImageSize;
    PFN_COUNT PageCount;
    PFN_COUNT MappedPages = 0;
    PMMPTE BasePte = NULL;
    PVOID DriverBase = NULL;
    ULONG_PTR CurrentVa;

    if (!SectionPtr || !*SectionPtr || !ImageBase)
    {
        return STATUS_INVALID_PARAMETER;
    }

    Section = *SectionPtr;

    if (SessionLoad)
    {
        DPRINT("[MM/LDR] Session loading not supported!\n");
        return STATUS_NOT_IMPLEMENTED;
    }

    UNREFERENCED_PARAMETER(FileName);
    UNREFERENCED_PARAMETER(LdrEntry);

    Process = (PEPROCESS)PtGetCurrentProcess();
    RtlZeroMemory(&SectionOffset, sizeof(LARGE_INTEGER));

    Status = MmMapViewOfSection(
        Section,
        Process,
        &TempBase,
        0,
        0,
        &SectionOffset,
        &ViewSize,
        ViewUnmap,
        0,
        PAGE_EXECUTE_READ
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[MM/LDR] MmMapViewOfSection failed with status 0x%08X\n", Status);
        return Status;
    }

    ImageSize = (ULONG)Section->SizeOfSection.QuadPart;
    if (ImageSize == 0)
    {
        MmUnmapViewOfSection(Process, TempBase);
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    PageCount = (PFN_COUNT)((ImageSize + PAGE_SIZE - 1) >> PAGE_SHIFT);

    /* 1. Reservasi rentang KVA driver langsung dari SystemPteSpace */
    BasePte = MiReserveSystemPtes(PageCount, SystemPteSpace);
    if (!BasePte)
    {
        DPRINT("[MM/LDR] Failed to reserve System PTEs for driver (%u pages)\n", PageCount);
        MmUnmapViewOfSection(Process, TempBase);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    DriverBase = MiPteToAddress(BasePte);
    CurrentVa = (ULONG_PTR)DriverBase;

    for (PFN_COUNT i = 0; i < PageCount; i++, CurrentVa += PAGE_SIZE)
    {
        PMMPTE Pte;
        MMPTE TempPte;
        ULONG PhysPage;

        if (!MmpEnsurePageTable((ULONG)CurrentVa))
        {
            DPRINT("[MM/LDR] Out of memory creating page table for driver map!\n");
            goto Failure;
        }

        PhysPage = MmAllocatePhysicalPage();
        if (PhysPage == 0 || PhysPage == 0xFFFFFFFFUL)
        {
            DPRINT("[MM/LDR] Out of physical memory during driver map!\n");
            goto Failure;
        }

        Pte = MiAddressToPte(CurrentVa);
        MI_MAKE_VALID_PTE(TempPte, PhysPage >> PAGE_SHIFT, 0, 1);
        MI_WRITE_VALID_PTE(Pte, TempPte);
        MMI_INVALIDATE_TLB(CurrentVa);

        MappedPages++;
    }

    ULONG CopyBytes = ImageSize;
    {
        PELF32_EHDR Eh = (PELF32_EHDR)TempBase;
        if (Eh->e_type == ET_REL && Eh->e_shoff != 0)
        {
            PELF32_SHDR Sh = (PELF32_SHDR)((ULONG_PTR)TempBase + Eh->e_shoff);
            ULONG FileEnd = Eh->e_shoff + (Eh->e_shnum * sizeof(ELF32_SHDR));

            for (ULONG i = 0; i < Eh->e_shnum; i++)
            {
                if (Sh[i].sh_type != SHT_NULL && Sh[i].sh_type != SHT_NOBITS)
                {
                    ULONG End = Sh[i].sh_offset + Sh[i].sh_size;
                    if (End > FileEnd && End < (16 * 1024 * 1024))
                    {
                        FileEnd = End;
                    }
                }
            }

            if (FileEnd < CopyBytes)
            {
                CopyBytes = FileEnd;
            }
        }
    }

    RtlCopyMemory(DriverBase, TempBase, CopyBytes);

    {
        ULONG TotalMappedBytes = (ULONG)PageCount << PAGE_SHIFT;
        if (TotalMappedBytes > CopyBytes)
        {
            RtlZeroMemory((PUCHAR)DriverBase + CopyBytes, TotalMappedBytes - CopyBytes);
        }
    }

    Status = MmUnmapViewOfSection(Process, TempBase);
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[MM/LDR] Warning: Failed to unmap temporary section view: 0x%08X\n", Status);
    }

    *ImageBase = DriverBase;

    return STATUS_SUCCESS;

Failure:
    /* Unmap & bebaskan frame fisik yang sudah sempat terpasang sebelum gagal */
    CurrentVa = (ULONG_PTR)DriverBase;
    for (PFN_COUNT i = 0; i < MappedPages; i++, CurrentVa += PAGE_SIZE)
    {
        PMMPTE Pte = MiAddressToPte(CurrentVa);
        if (Pte->Hard.Valid)
        {
            ULONG PhysPage = Pte->Hard.PageFrameNumber << PAGE_SHIFT;
            MI_ERASE_PTE(Pte);
            MMI_INVALIDATE_TLB(CurrentVa);
            MmFreePhysicalPage(PhysPage);
        }
    }

    MiReleaseSystemPtes(BasePte, PageCount, SystemPteSpace);
    MmUnmapViewOfSection(Process, TempBase);
    return STATUS_NO_MEMORY;
}

VEASTATUS
VEAPI
MmCheckSystemImage(IN HANDLE FileHandle)
{
    VEASTATUS Status;
    ELF32_EHDR ElfHeader;
    OIP_INFORMATION IoStatusBlock;
    LARGE_INTEGER ByteOffset;

    if (!FileHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* Set offset pembacaan ke awal file (Offset 0) */
    ByteOffset.QuadPart = 0;

    /* 1. Baca Header ELF32 dari disk/file system via VeaReadFile */
    Status = VeaReadFile(
        FileHandle,
        NULL,
        NULL,
        NULL,
        &IoStatusBlock,
        &ElfHeader,
        sizeof(ELF32_EHDR),
        &ByteOffset,
        NULL
    );

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[MM/LDR] Failed to read ELF header from FileHandle: 0x%08X\n", Status);
        return Status;
    }

    /* Pastikan byte yang terbaca cukup untuk satu struktur ELF32_EHDR */
    if (IoStatusBlock.Information < sizeof(ELF32_EHDR))
    {
        DPRINT("[MM/LDR] File too small to contain a valid ELF header!\n");
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    /* 2. Validasi Magic & Struktur Dasar ELF32 via Rtl */
    if (!RtlValidateElfHeader(&ElfHeader, sizeof(ELF32_EHDR)))
    {
        DPRINT("[MM/LDR] Invalid ELF magic or corrupt header structure!\n");
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    /* 3. Cek Arsitektur Target CPU (Wajib x86 32-bit / EM_386) */
    if (ElfHeader.e_machine != EM_386)
    {
        DPRINT("[MM/LDR] Machine type mismatch! Expected EM_386 (%u), got %u\n",
                EM_386, ElfHeader.e_machine);
        return STATUS_IMAGE_MACHINE_TYPE_MISMATCH;
    }

    /* 4. Cek Tipe File ELF (Wajib ET_REL untuk Driver Module .ko, atau ET_DYN/ET_EXEC) */
    if (ElfHeader.e_type != ET_REL && 
        ElfHeader.e_type != ET_DYN && 
        ElfHeader.e_type != ET_EXEC)
    {
        DPRINT("[MM/LDR] Invalid ELF file type for system image: %u\n", ElfHeader.e_type);
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    /* 5. Cek kelayakan Program/Section Header Table offset */
    if (ElfHeader.e_shoff == 0 && ElfHeader.e_phoff == 0)
    {
        DPRINT("[MM/LDR] ELF binary has no section or program headers!\n");
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
MmLoadSystemImage(
    IN PANSI_STRING FileName,
    IN PANSI_STRING NamePrefix OPTIONAL,
    IN PANSI_STRING LoadedName OPTIONAL,
    IN ULONG Flags,
    OUT PVOID *ModuleObject,
    OUT PVOID *ImageBaseAddress
)
{
    PCHAR Buffer;
    ANSI_STRING BaseName, BaseDirectory;
    PLIST_ENTRY NextEntry;
    PLOADED_MODULE_LIST_ENTRY ModuleEntry;
    PSECTION Section = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    HANDLE FileHandle = NULL, SectionHandle = NULL;
    OIP_INFORMATION IoInformation;
    ACCESS_MASK DesiredAccess;
    PVOID LoadedModuleBase = NULL;
    ULONG DriverSize, EntrySize;
    PELF32_EHDR ElfHeader;
    ULONG EntryOffset;
    VEASTATUS Status;
    
    Buffer = UlAllocatePoolWithTag(
        NonPagedPool,
        256,
        'Ldr '
    );
    if (!Buffer) return STATUS_INSUFFICIENT_RESOURCES;

    if (FileName->Buffer[0] == '/')
    {
        PCHAR P;
        ULONG BaseLength;

        P = &FileName->Buffer[FileName->Length];
        while (*(P - 1) != '/') P--;

        BaseLength = (ULONG)(&FileName->Buffer[FileName->Length] - P);
        BaseLength *= sizeof(CHAR);

        BaseName.Length =(USHORT)BaseLength;
        BaseName.Buffer = P;
    }
    else
    {
        BaseName.Length = FileName->Length;
        BaseName.Buffer = FileName->Buffer;
    }

    BaseName.MaximumLength = BaseName.Length;

    BaseDirectory = *FileName;
    BaseDirectory.Length -= BaseName.Length;
    BaseDirectory.MaximumLength = BaseDirectory.Length;

    /* TODO: Support Prefix Name */

    if (LoadedName) BaseName = *LoadedName;

LoaderScan:
    NextEntry = PtLoadedModuleList.Flink;

    while (NextEntry != &PtLoadedModuleList)
    {
        ModuleEntry = CONTAINING_RECORD(NextEntry, LOADED_MODULE_LIST_ENTRY, Link);

        if (RtlEqualString(&BaseName, &ModuleEntry->FilePath, TRUE))
        {
            break; // Driver ketemu di list!
        }

        NextEntry = NextEntry->Flink;
    }

    if (NextEntry != &PtLoadedModuleList)
    {
        if (Section)
        {
            ObDereferenceObject(Section);
            Section = NULL;
        }

        goto Quickie;
    }
    else if (!Section)
    {   
        ModuleEntry = NULL;

        InitializeObjectAttributes(
            &ObjAttr,
            FileName,
            OBJ_KERNEL_HANDLE,
            NULL,
            NULL
        );

        Status = VeaOpenFile(
            &FileHandle,
            FILE_EXECUTE,
            &ObjAttr,
            &IoInformation,
            FILE_SHARE_READ | FILE_SHARE_DELETE,
            0
        );
        if (!VEA_SUCCESS(Status))
        {
            DPRINT("[Mm] VeaOpenFile failed: 0x%x\n", Status);
            goto Quickie;
        }

#if 0
        //Status = MmCheckSystemImage(FileHandle);
        //if ((Status == STATUS_INVALID_IMAGE_FORMAT) || 
        //    (Status == STATUS_INVALID_FILE_FOR_SECTION) ||
        //    (Status == STATUS_IMAGE_MACHINE_TYPE_MISMATCH))
        //{
        //    goto Quickie;
        //}
#endif
        
        if (Flags)
        {
            DesiredAccess = SECTION_MAP_READ | SECTION_MAP_WRITE;
        }
        else
        {
            DesiredAccess = SECTION_ALL_ACCESS;
        }

        InitializeObjectAttributes(
            &ObjAttr,
            NULL,
            OBJ_KERNEL_HANDLE,
            NULL,
            NULL
        );

        Status = VeaCreateSection(
            &SectionHandle,
            DesiredAccess,
            &ObjAttr,
            NULL,
            PAGE_EXECUTE,
            SEC_IMAGE,
            FileHandle
        );
        if (!VEA_SUCCESS(Status))
        {
            DPRINT("VeaCreateSection failed: 0x%x\n", Status);
            goto Quickie;
        }

        Status = ObReferenceObjectByHandle(
            SectionHandle,
            SECTION_MAP_EXECUTE,
            MmSectionObjectType,
            KernelMode,
            (PVOID*)&Section
        );
        VeaClose(SectionHandle);

        if (!VEA_SUCCESS(Status)) goto Quickie;

        if (Flags)
        {
            /* TODO: Support Session Loading*/
            DPRINT("[Mm] Session Loading unsupported\n");
            goto Quickie;
        }
    }
    else
    {
        ModuleEntry = NULL;
    }

    Status = MiLoadImageSection(
        &Section,
        &LoadedModuleBase,
        FileName,
        FALSE,
        NULL
    );

    DriverSize = ((PMM_IMAGE_SECTION_OBJECT)Section->Segment)->ImageInformation.ImageFileSize;

    if (!Flags)
    {
        // NO SESSION THO. THIS IS TODO
    }

    if (!VEA_SUCCESS(Status))
    {
        DPRINT("MiLoadImageSection failed: 0x%x\n", Status);
        goto Quickie;
    }

    Status = LdrRelocateImage(
        LoadedModuleBase, NULL
    );
    
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("LdrRelocateImage failed with status 0x%08X\n", Status);
        goto Quickie;
    }

    ElfHeader = (PELF32_EHDR)LoadedModuleBase;

    EntrySize = sizeof(LOADED_MODULE_LIST_ENTRY);
    ModuleEntry = (PLOADED_MODULE_LIST_ENTRY)UlAllocatePoolWithTag(
        NonPagedPool,
        EntrySize,
        TAG_MODULE_OBJECT
    );
    if (!ModuleEntry)
    {
        Status = STATUS_INSUFFICIENT_RESOURCES;
        goto Quickie;
    }

    RtlZeroMemory(ModuleEntry, EntrySize);
    ModuleEntry->ImageBase = LoadedModuleBase;
    ModuleEntry->ImageSize = DriverSize;

    EntryOffset = ElfHeader->e_entry;
    if (ElfHeader->e_type == ET_REL)
    {
        PELF32_SHDR ShdrTable = (PELF32_SHDR)((ULONG_PTR)LoadedModuleBase + ElfHeader->e_shoff);
        for (ULONG i = 0; i < ElfHeader->e_shnum; i++)
        {
            /* Cari seksi yang punya flag Executable (biasanya .text) */
            if (ShdrTable[i].sh_flags & SHF_EXECINSTR)
            {
                EntryOffset += ShdrTable[i].sh_offset;
                break;
            }
        }
    }
    ModuleEntry->EntryPoint = (PVOID)((ULONG_PTR)LoadedModuleBase + EntryOffset);
    ModuleEntry->Flags = LDRP_SYSTEM_MAPPED | LDRP_DRIVER_LOADED;

    RtlDuplicateAnsiString(
        RTL_DUPLICATE_ANSI_STRING_NULL_TERMINATE,
        FileName,
        &ModuleEntry->FilePath
    );

    /* TODO: Notify every registered callback */

    InsertTailList(&PtLoadedModuleList, &ModuleEntry->Link);

    // MiWriteProtectSystemImage(LoadedModuleBase);

    if (ModuleObject)
    {
        *ModuleObject = ModuleEntry;
    }

    if (ImageBaseAddress)
    {
        *ImageBaseAddress = LoadedModuleBase;
    }
    
    Status = STATUS_SUCCESS;

Quickie:
    if (!VEA_SUCCESS(Status) && LoadedModuleBase != NULL)
    {
        // Unmap virtual memory jika loading gagal
        // MiUnmapSystemImage(LoadedModuleBase, DriverSize);
        LoadedModuleBase = NULL;
    }

    if (FileHandle) VeaClose(FileHandle);
    if (Buffer) UlFreePoolWithTag(Buffer, 'Ldr ');
    if (Section) ObDereferenceObject(Section);

    return Status;
}