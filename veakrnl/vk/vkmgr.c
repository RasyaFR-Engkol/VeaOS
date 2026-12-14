/* VeaOS SPDX License ----------------------------------------------------
  SPDX-License-Identifier: GPL-2.0-only
  LICENSE     : GNU General Public License v2.0
  FILE        : vkmgr.c
  CREATOR     : RasyaFR-Engkol
  MAINTAINER  : VeaOS Team
  PURPOSE     : VeaKey Subsystem
----- Effective since 07-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
* DATE       : 30-07-2026
* NAME       : RasyaFR-Engkol
* REVISION   : Creating file vkinit.c
* --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

PVK_HIVE VkSystemHive = NULL;
PVK_HIVE VkSamHive    = NULL;
PVK_HIVE VkSoftwareHive = NULL;

/* PRIVATE ****************************************************************/

static VOID
VkpExpandSystemRootPath(
    IN  PCSTR SourcePath,
    OUT PCHAR DestBuffer,
    IN  ULONG DestBufferSize
)
{
    static const CHAR Token[] = "%SYSTEMROOT%";
    const ULONG TokenLen = sizeof(Token) - 1;
    ULONG outIdx = 0;

    if (!SourcePath || !DestBuffer || DestBufferSize == 0)
    {
        return;
    }

    for (ULONG i = 0; SourcePath[i] != '\0' && outIdx < DestBufferSize - 1; )
    {
        /* Cek kecocokan case-insensitive untuk "%SYSTEMROOT%" */
        BOOLEAN Match = TRUE;
        for (ULONG k = 0; k < TokenLen; k++)
        {
            CHAR c1 = SourcePath[i + k];
            CHAR c2 = Token[k];
            if (c1 >= 'a' && c1 <= 'z') c1 -= ('a' - 'A');
            if (c1 != c2)
            {
                Match = FALSE;
                break;
            }
        }

        if (Match)
        {
            PCSTR Prefix = VK_SYSTEM_ROOT_PREFIX;
            for (ULONG p = 0; Prefix[p] != '\0' && outIdx < DestBufferSize - 1; p++)
            {
                DestBuffer[outIdx++] = Prefix[p];
            }
            i += TokenLen;
        }
        else
        {
            DestBuffer[outIdx++] = SourcePath[i++];
        }
    }

    DestBuffer[outIdx] = '\0';
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
VkpMarkCellDirty(
    IN PVK_HIVE Hive,
    IN ULONG CellOffset
)
{
    if (!Hive || VkIsVolatileOffset(CellOffset) || Hive->IsReadOnly)
    {
        return;
    }

    // Check RawOffset
    ULONG RawOffset = VkGetRawOffset(CellOffset);

    // Should not more than HiveBaseAddress length
    if (RawOffset >= Hive->Length)
    {
        KdPrintf("[Vk] WARNING | CellOffset 0x%X exceeds Hive Length!\n", CellOffset);
        return;
    }

    // Count Block Index
    ULONG BlockIndex  = RawOffset / VK_BLOCK_SIZE;
    ULONG VectorIndex = BlockIndex / 32; // 1 ULONG = 32 Bits
    ULONG BitShift    = BlockIndex % 32;

    if (VectorIndex < Hive->DirtyVectorSize)
    {
        // Set as dirty
        Hive->DirtyVector[VectorIndex] |= (1 << BitShift);
        Hive->IsDirty = TRUE;
    }
}

// Helper API
PKEY_DIRECTORY_NODE
VEAPI
VkpFindSubkey(
    IN PVK_HIVE Hive,
    IN PKEY_DIRECTORY_NODE ParentNode,
    IN PCHAR SubkeyName,
    IN ULONG NameLen,
    OUT PULONG OutSubkeyOffset
)
{
    if (!Hive || !ParentNode || !SubkeyName || NameLen == 0)
    {
        return NULL;
    }

    ULONG CurrentOff = ParentNode->FirstSubKeyOffset;
    ULONG Index = 0;

    while (CurrentOff != 0)
    {
        // 1. Pake VkpGetCellPointer (Aman buat Stable & Volatile!)
        PKEY_DIRECTORY_NODE Node = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, CurrentOff);

        if (!Node || Node->Signature != KEY_DIR_SIG)
        {
            DPRINT("[VkFindSubkey] ERROR | Corrupted node at Off 0x%X (Node=%p, Sig=0x%X)\n",
                   CurrentOff, Node, Node ? Node->Signature : 0);
            break;
        }

        // 2. String Matching
        if (Node->NameLength == NameLen)
        {
            INT CmpRes = RtlRawStringCompareN(Node->Name, SubkeyName, NameLen);

            if (CmpRes == 0)
            {

                if (OutSubkeyOffset)
                    *OutSubkeyOffset = CurrentOff; // Return offset asli (Stable/Volatile)

                return Node; // Return Pointer Node-nya
            }
        }
        // 3. Next Sibling
        CurrentOff = Node->NextSiblingOffset;
        Index++;
    }
    return NULL; // Not found
}

PKEY_FILE_NODE
VEAPI
VkpFindValueNode(
    IN PVK_HIVE Hive,
    IN PKEY_DIRECTORY_NODE DirectoryNode,
    IN PANSI_STRING ValueName,
    OUT PULONG OutValueOffset OPTIONAL
)
{
	if (!Hive || !DirectoryNode || !ValueName || !ValueName->Buffer || ValueName->Length == 0)
    {
        return NULL;
    }

    ULONG CurrentValOff = DirectoryNode->FirstValueOffset;

	while (CurrentValOff != 0)
    {
        // Resolve pointer via VkpGetCellPointer (Aman buat Stable/Volatile!)
        PKEY_FILE_NODE FileNode = (PKEY_FILE_NODE)VkpGetCellPointer(Hive, CurrentValOff);

        if (!FileNode || FileNode->Signature != KEY_FILE_SIG)
        {
            // Corrupted chain / invalid offset
            break;
        }

        // Compare String Length & Name Buffer
        if (ValueName->Length == FileNode->NameLength &&
            RtlRawStringCompareN(ValueName->Buffer, FileNode->Name, FileNode->NameLength) == 0)
        {
            if (OutValueOffset != NULL)
            {
                *OutValueOffset = CurrentValOff;
            }

            return FileNode; // Found! Return pointer to KEY_FILE_NODE
        }

        // Next Sibling Value
        CurrentValOff = FileNode->NextValueOffset;
    }

    return NULL; // Value not found
}

BOOLEAN
VEAPI
VkpInitializeHiveFromBuffer(
    IN PVOID HiveBuffer,
    IN ULONG HiveLength,
    IN PCHAR HiveFilePath OPTIONAL,
    OUT PVK_HIVE *OutHive
)
{
    PKEY_FILE_HEADER Header;
    PKEY_BASE_BLOCK  BaseBlock;
    PKEY_DIRECTORY_NODE RootNode;

    if (!HiveBuffer || HiveLength < (0x1000 + sizeof(KEY_BASE_BLOCK) + sizeof(KEY_DIRECTORY_NODE)) || !OutHive)
    {
        return FALSE;
    }

    *OutHive = NULL;
    Header = (PKEY_FILE_HEADER)HiveBuffer;

    if (Header->Signature != KEY_HEADER_SIG)
    {
        KdPrintf("[Vk] ERROR: Hive corrupted. Header mismatch (Expected 'KEY1')\n");
        return FALSE;
    }

    if (Header->PrimarySequence != Header->SecondarySequence)
    {
        KdPrintf("[Vk] ERROR: Hive corrupted. PrimarySequence != SecondarySequence\n");
        return FALSE;
    }

    BaseBlock = (PKEY_BASE_BLOCK)((PUCHAR)HiveBuffer + 0x1000);
    if (BaseBlock->Signature != KEY_BIN_SIG)
    {
        KdPrintf("[Vk] ERROR: Hive corrupted. First BIN1 block mismatch\n");
        return FALSE;
    }

    PVOID KernelPoolHive = UlAllocatePoolWithTag(NonPagedPool, HiveLength, 'VkHv');
    if (!KernelPoolHive)
    {
        KdPrintf("[Vk] ERROR: Failed to allocate NonPagedPool for Hive (%u bytes)\n", HiveLength);
        return FALSE;
    }

    RtlCopyMemory(KernelPoolHive, HiveBuffer, HiveLength);

    PVK_HIVE NewHive = (PVK_HIVE)UlAllocatePoolWithTag(NonPagedPool, sizeof(VK_HIVE), 'VkHv');
    if (!NewHive)
    {
        UlFreePoolWithTag(KernelPoolHive, 'VkHv');
        return FALSE;
    }

    RtlZeroMemory(NewHive, sizeof(VK_HIVE));

    NewHive->Signature   = VKHIVE_SIG;
    NewHive->Length      = HiveLength;
    NewHive->BaseAddress = KernelPoolHive;
    NewHive->Header      = (PKEY_FILE_HEADER)KernelPoolHive;
    NewHive->BaseBlock   = (PKEY_BASE_BLOCK)((PUCHAR)KernelPoolHive + 0x1000);
    NewHive->FreeOffset  = HiveLength;

    NewHive->StableBins[0].BinBase       = KernelPoolHive;
    NewHive->StableBins[0].BinSize       = HiveLength;
    NewHive->StableBins[0].BinBaseOffset = 0;
    NewHive->StableBinCount              = 1;

    if (HiveFilePath != NULL)
    {
        ULONG PathLen = (ULONG)RtlRawStringLength(HiveFilePath);
        PCHAR PathCopy = (PCHAR)UlAllocatePoolWithTag(NonPagedPool, PathLen + 1, 'VkHv');
        if (PathCopy)
        {
            RtlCopyMemory(PathCopy, HiveFilePath, PathLen);
            PathCopy[PathLen] = '\0';
            NewHive->HiveFilePath.Buffer        = PathCopy;
            NewHive->HiveFilePath.Length        = (USHORT)PathLen;
            NewHive->HiveFilePath.MaximumLength = (USHORT)(PathLen + 1);
        }
    }

    ULONG TotalBlocks = HiveLength / VK_BLOCK_SIZE;
    NewHive->DirtyVectorSize = (TotalBlocks / 32) + 1;
    NewHive->DirtyVector = (PULONG)UlAllocatePoolWithTag(
        NonPagedPool,
        NewHive->DirtyVectorSize * sizeof(ULONG),
        'VkDv'
    );

    if (!NewHive->DirtyVector)
    {
        if (NewHive->HiveFilePath.Buffer) UlFreePoolWithTag(NewHive->HiveFilePath.Buffer, 'VkHv');
        UlFreePoolWithTag(NewHive, 'VkHv');
        UlFreePoolWithTag(KernelPoolHive, 'VkHv');
        return FALSE;
    }

    RtlZeroMemory(NewHive->DirtyVector, NewHive->DirtyVectorSize * sizeof(ULONG));

    RootNode = (PKEY_DIRECTORY_NODE)((PUCHAR)NewHive->BaseBlock + sizeof(KEY_BASE_BLOCK));
    if (RootNode->Signature != KEY_DIR_SIG)
    {
        KdPrintf("[Vk] ERROR: Root node signature mismatch! Expected 'DN'\n");
        UlFreePoolWithTag(NewHive->DirtyVector, 'VkDv');
        if (NewHive->HiveFilePath.Buffer) UlFreePoolWithTag(NewHive->HiveFilePath.Buffer, 'VkHv');
        UlFreePoolWithTag(NewHive, 'VkHv');
        UlFreePoolWithTag(KernelPoolHive, 'VkHv');
        return FALSE;
    }

    *OutHive = NewHive;
    return TRUE;
}

BOOLEAN
VEAPI
VkpMountHive(
    IN PVK_HIVE Hive,
    IN PCHAR MountPath
)
{
    VEASTATUS Status;
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING KeyPath;
    PVK_KEY_OBJECT KeyObject = NULL;

    if (!Hive || !Hive->BaseBlock || !MountPath)
    {
        return FALSE;
    }

    if (Hive->MountPath.Buffer == NULL)
    {
        ULONG MountLen = (ULONG)RtlRawStringLength(MountPath);
        PCHAR MountCopy = (PCHAR)UlAllocatePoolWithTag(NonPagedPool, MountLen + 1, 'VkMt');
        if (!MountCopy)
        {
            return FALSE;
        }
        RtlCopyMemory(MountCopy, MountPath, MountLen);
        MountCopy[MountLen] = '\0';

        Hive->MountPath.Buffer        = MountCopy;
        Hive->MountPath.Length        = (USHORT)MountLen;
        Hive->MountPath.MaximumLength = (USHORT)(MountLen + 1);
    }

    PKEY_DIRECTORY_NODE RootNode = (PKEY_DIRECTORY_NODE)(
        (PUCHAR)Hive->BaseBlock + sizeof(KEY_BASE_BLOCK)
    );

    if (RootNode->Signature != KEY_DIR_SIG)
    {
        KdPrintf("[Vk] ERROR: Root node signature mismatch for %s\n", MountPath);
        return FALSE;
    }

    RtlInitAnsiString(&KeyPath, MountPath);

    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    ObjAttr.ObjectName = &KeyPath;
    ObjAttr.Attributes = OBJ_PERMANENT;

    Status = ObCreateObject(
        KernelMode,
        VkKeyObjectType,
        &ObjAttr,
        KernelMode,
        NULL,
        sizeof(VK_KEY_OBJECT),
        0,
        0,
        (PVOID*)&KeyObject
    );

    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] ERROR: Failed to create KeyObject for %s (Status: 0x%X)\n", MountPath, Status);
        return FALSE;
    }

    RtlZeroMemory(KeyObject, sizeof(VK_KEY_OBJECT));
    KeyObject->HiveBase  = Hive;
    KeyObject->KeyNode   = RootNode;
    KeyObject->KeyOffset = (ULONG)((PUCHAR)RootNode - (PUCHAR)Hive->BaseAddress);
    RtlInitAnsiString(&KeyObject->FullKeyPath, MountPath);

    Status = ObInsertObject(
        KeyObject,
        NULL,
        0,
        0,
        NULL,
        NULL
    );

    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] ERROR: Failed to insert %s into Object Namespace (Status: 0x%X)\n", MountPath, Status);
        return FALSE;
    }
    
    return TRUE;
}

VEASTATUS
VEAPI
VkpLoadAndMountHiveFromFile(
    IN PCHAR FilePath,
    IN PCHAR MountPath,
    OUT PVK_HIVE *OutHive
)
{
    HANDLE FileHandle = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    OIP_INFORMATION IoStatus;
    ANSI_STRING FilePathStr;
    FILE_STANDARD_INFORMATION FileInfo;
    VEASTATUS Status;

    RtlInitAnsiString(&FilePathStr, FilePath);
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));
    ObjAttr.ObjectName = &FilePathStr;

    // 1. Buka file SAM.VKEY dari disk (sesuaikan nama syscall VFS kernel lu bila berbeda)
    Status = VeaOpenFile(
        &FileHandle,
        FILE_GENERIC_READ | VEA_SYNCHRONIZE,
        &ObjAttr,
        &IoStatus,
        FILE_SHARE_READ,
        FILE_SYNCHRONOUS_IO_NONALERT
    );

    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] ERROR: Failed to open hive file %s (Status: 0x%X)\n", FilePath, Status);
        return Status;
    }

    // 2. Ambil ukuran file
    RtlZeroMemory(&FileInfo, sizeof(FileInfo));
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));
    Status = ObioQueryInformationFileKernel(
        FileHandle,
        &IoStatus,
        &FileInfo,
        sizeof(FileInfo),
        FileStandardInformation
    );

    if (!VEA_SUCCESS(Status) || FileInfo.EndOfFile.LowPart == 0)
    {
        VeaClose(FileHandle);
        return Status;
    }

    if (FileInfo.EndOfFile.LowPart == 0)
    {
        KdPrintf("[Vk] ERROR: Hive file '%s' reported 0 bytes!\n", FilePath);
        VeaClose(FileHandle);
        return STATUS_END_OF_FILE; // atau STATUS_REGISTRY_CORRUPT
    }

    ULONG FileSize = FileInfo.EndOfFile.LowPart;
    PVOID TempBuf = UlAllocatePoolWithTag(NonPagedPool, FileSize, 'VkTp');
    if (!TempBuf)
    {
        VeaClose(FileHandle);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // 3. Baca seluruh isi SAM.VKEY ke buffer
    LARGE_INTEGER ByteOffset;
    ByteOffset.QuadPart = 0;
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));

    Status = ObioReadFileKernel(
        FileHandle,
        &IoStatus,
        TempBuf,
        FileSize,
        &ByteOffset
    );

    VeaClose(FileHandle);

    if (!VEA_SUCCESS(Status))
    {
        UlFreePoolWithTag(TempBuf, 'VkTp');
        return Status;
    }

    // 4. Validasi header & buat struktur PVK_HIVE
    if (!VkpInitializeHiveFromBuffer(TempBuf, FileSize, FilePath, OutHive))
    {
        KdPrintf("[Vk] VkpInitializeHiveFromBuffer failed for '%s' (%u bytes)\n",
                 FilePath, FileSize);
        UlFreePoolWithTag(TempBuf, 'VkTp');
        return STATUS_REGISTRY_CORRUPT;
    }

    UlFreePoolWithTag(TempBuf, 'VkTp');

    // 5. Mount ke Object Manager Namespace (/REGISTRY/MACHINE/SAM)
    if (!VkpMountHive(*OutHive, MountPath))
    {
        KdPrintf("[Vk] VkpMountHive failed for '%s'\n", MountPath);
        return STATUS_UNSUCCESSFUL;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpFlushHive(
    IN PVK_HIVE Hive
)
{
    HANDLE FileHandle = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    OIP_INFORMATION IoStatus;
    LARGE_INTEGER ByteOffset;
    VEASTATUS Status;

    if (!Hive || !Hive->Header || !Hive->DirtyVector)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (Hive->IsReadOnly)
    {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }

    if (!Hive->IsDirty)
    {
        return STATUS_SUCCESS;
    }

    if (!Hive->HiveFilePath.Buffer || Hive->HiveFilePath.Length == 0)
    {
        KdPrintf("[Vk] WARNING | Hive has no backing file path, cannot flush\n");
        return STATUS_OBJECT_PATH_NOT_FOUND;
    }

    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));
    ObjAttr.ObjectName = &Hive->HiveFilePath;

    Status = VeaOpenFile(
        &FileHandle,
        FILE_GENERIC_WRITE | VEA_SYNCHRONIZE,
        &ObjAttr,
        &IoStatus,
        0,
        FILE_SYNCHRONOUS_IO_NONALERT
    );
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] ERROR | VkpFlushHive failed to open '%s' (Status=0x%X)\n",
                 Hive->HiveFilePath.Buffer, Status);
        return Status;
    }

    // FASE 1: Naikkan PrimarySequence dan tulis Header Block (offset 0x0000)
    Hive->Header->PrimarySequence++;
    ByteOffset.QuadPart = 0;
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));

    Status = VzWriteFile(
        FileHandle,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        Hive->Header,
        VK_BLOCK_SIZE,
        &ByteOffset,
        NULL
    );
    if (!VEA_SUCCESS(Status) || IoStatus.Information != VK_BLOCK_SIZE)
    {
        VeaClose(FileHandle);
        return VEA_SUCCESS(Status) ? STATUS_UNSUCCESSFUL : Status;
    }

    // FASE 2: Iterasi seluruh block 0x1000 dan tulis hanya yang bit-nya aktif di DirtyVector
    ULONG TotalBlocks = Hive->Length / VK_BLOCK_SIZE;
    for (ULONG BlockIndex = 1; BlockIndex < TotalBlocks; BlockIndex++)
    {
        ULONG VectorIndex = BlockIndex / 32;
        ULONG BitShift    = BlockIndex % 32;

        if (VectorIndex >= Hive->DirtyVectorSize)
        {
            break;
        }

        if ((Hive->DirtyVector[VectorIndex] & (1UL << BitShift)) == 0)
        {
            continue;
        }

        ULONG BlockOffset = BlockIndex * VK_BLOCK_SIZE;
        PVOID BlockPtr = VkpGetCellPointer(Hive, BlockOffset);
        if (!BlockPtr)
        {
            continue;
        }

        ByteOffset.QuadPart = (LONGLONG)BlockOffset;
        RtlZeroMemory(&IoStatus, sizeof(IoStatus));

        Status = VzWriteFile(
            FileHandle,
            NULL,
            NULL,
            NULL,
            &IoStatus,
            BlockPtr,
            VK_BLOCK_SIZE,
            &ByteOffset,
            NULL
        );
        if (!VEA_SUCCESS(Status) || IoStatus.Information != VK_BLOCK_SIZE)
        {
            KdPrintf("[Vk] ERROR | Failed writing block 0x%X (Status=0x%X, Written=%u)\n",
                     BlockOffset, Status, IoStatus.Information);
            VeaClose(FileHandle);
            return VEA_SUCCESS(Status) ? STATUS_UNSUCCESSFUL : Status;
        }
    }

    // FASE 3: Samakan SecondarySequence dan tulis ulang Header Block sebagai commit
    Hive->Header->SecondarySequence = Hive->Header->PrimarySequence;
    ByteOffset.QuadPart = 0;
    RtlZeroMemory(&IoStatus, sizeof(IoStatus));

    Status = VzWriteFile(
        FileHandle,
        NULL,
        NULL,
        NULL,
        &IoStatus,
        Hive->Header,
        VK_BLOCK_SIZE,
        &ByteOffset,
        NULL
    );

    VeaClose(FileHandle);

    if (!VEA_SUCCESS(Status) || IoStatus.Information != VK_BLOCK_SIZE)
    {
        return VEA_SUCCESS(Status) ? STATUS_UNSUCCESSFUL : Status;
    }

    // Bersihkan DirtyVector setelah seluruh perubahan committed ke disk
    RtlZeroMemory(Hive->DirtyVector, Hive->DirtyVectorSize * sizeof(ULONG));
    Hive->IsDirty = FALSE;
    
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpLoadHivesFromHiveList(VOID)
{
    HANDLE hHiveList = NULL;
    PVK_KEY_OBJECT HiveListKeyObj = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING KeyPathStr;
    VEASTATUS Status;

    RtlInitAnsiString(&KeyPathStr, VK_HIVELIST_PATH_CCS);
    InitializeObjectAttributes(&ObjAttr, &KeyPathStr, OBJ_CASE_INSENSITIVE, NULL, NULL);

    Status = VeaOpenVeaKey(&hHiveList, KEY_READ_ACCESS, &ObjAttr);
    if (!VEA_SUCCESS(Status))
    {
        RtlInitAnsiString(&KeyPathStr, VK_HIVELIST_PATH_CS001);
        InitializeObjectAttributes(&ObjAttr, &KeyPathStr, 0, NULL, NULL);

        Status = VeaOpenVeaKey(&hHiveList, KEY_READ_ACCESS, &ObjAttr);
        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[Vk] ERROR: Failed to open Hive List (0x%08X)\n", Status);
            return Status;
        }
    }

    /* Reference objek langsung sebagai KernelMode agar tidak kena cek PreviousMode == UserMode */
    Status = ObReferenceObjectByHandle(
        hHiveList,
        KEY_QUERY_VALUE,
        VkKeyObjectType,
        KernelMode,
        (PVOID*)&HiveListKeyObj
    );
    if (!VEA_SUCCESS(Status))
    {
        ObCloseHandle(hHiveList, KernelMode);
        return Status;
    }

    for (ULONG Index = 0; ; Index++)
    {
        CHAR MountPath[256];
        CHAR RawFilePath[260];
        CHAR ExpandedFilePath[260];
        ULONG NameLen = 0;
        ULONG DataLen = 0;
        ULONG ValueType = 0;
        PVK_HIVE LoadedHive = NULL;

        RtlZeroMemory(MountPath, sizeof(MountPath));
        RtlZeroMemory(RawFilePath, sizeof(RawFilePath));
        RtlZeroMemory(ExpandedFilePath, sizeof(ExpandedFilePath));

        /* Panggil engine internal VkpEnumerateValueKey langsung */
        Status = VkpEnumerateValueKey(
            HiveListKeyObj,
            Index,
            MountPath,
            sizeof(MountPath),
            &NameLen,
            &ValueType,
            RawFilePath,
            sizeof(RawFilePath) - 1,
            &DataLen
        );

        if (Status == STATUS_NO_MORE_ENTRIES)
        {
            Status = STATUS_SUCCESS;
            break;
        }

        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[Vk] WARNING: VkpEnumerateValueKey idx %u failed: 0x%08X\n", Index, Status);
            break;
        }

        if (DataLen == 0 || RawFilePath[0] == '\0')
        {
            continue;
        }

        VkpNormalizeRegistryPathSlashes(MountPath);
        VkpExpandSystemRootPath(RawFilePath, ExpandedFilePath, sizeof(ExpandedFilePath));

        DPRINT("[Vk] HiveList[%u]: Mounting '%s' -> '%s'\n", Index, ExpandedFilePath, MountPath);

        Status = VkpLoadAndMountHiveFromFile(
            ExpandedFilePath,
            MountPath,
            &LoadedHive
        );

        if (!VEA_SUCCESS(Status))
        {
            KdPrintf("[Vk] WARNING: Failed mount '%s' to '%s' (0x%08X)\n",
                     ExpandedFilePath, MountPath, Status);
            continue;
        }

        if (RtlRawStringCompare(MountPath, "/REGISTRY/MACHINE/SAM") == 0)
        {
            VkSamHive = LoadedHive;
        }
        else if (RtlRawStringCompare(MountPath, "/REGISTRY/MACHINE/SOFTWARE") == 0)
        {
            VkSoftwareHive = LoadedHive;
        }
    }

    ObDereferenceObject(HiveListKeyObj);
    ObCloseHandle(hHiveList, KernelMode);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpUnloadHive(
    IN PCHAR MountPath
)
{
    HANDLE hRootKey = NULL;
    PVK_KEY_OBJECT KeyObject = NULL;
    PVK_HIVE Hive = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING KeyPathStr;
    VEASTATUS Status;

    if (!MountPath || MountPath[0] == '\0')
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* Proteksi: larang unload hive inti sistem */
    if (RtlRawStringCompare(MountPath, "/REGISTRY/MACHINE/SYSTEM") == 0 ||
        RtlRawStringCompare(MountPath, "/REGISTRY/MACHINE/SAM") == 0 ||
        RtlRawStringCompare(MountPath, "/REGISTRY/MACHINE/SOFTWARE") == 0 ||
        RtlRawStringCompare(MountPath, "/REGISTRY/USER/.DEFAULT") == 0)
    {
        return STATUS_ACCESS_DENIED;
    }

    RtlInitAnsiString(&KeyPathStr, MountPath);
    InitializeObjectAttributes(&ObjAttr, &KeyPathStr, 0, NULL, NULL);

    Status = VeaOpenVeaKey(&hRootKey, KEY_ALL_ACCESS, &ObjAttr);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = ObReferenceObjectByHandle(
        hRootKey,
        KEY_ALL_ACCESS,
        VkKeyObjectType,
        KernelMode,
        (PVOID*)&KeyObject
    );
    if (!VEA_SUCCESS(Status))
    {
        ObCloseHandle(hRootKey, KernelMode);
        return Status;
    }

    Hive = KeyObject->HiveBase;
    if (!Hive || !Hive->BaseBlock)
    {
        ObDereferenceObject(KeyObject);
        ObCloseHandle(hRootKey, KernelMode);
        return STATUS_INVALID_PARAMETER;
    }

    /* Pastikan yang di-unload benar-benar Root Key dari hive tersebut, bukan subkey di tengah */
    PKEY_DIRECTORY_NODE HiveRootNode = (PKEY_DIRECTORY_NODE)(
        (PUCHAR)Hive->BaseBlock + sizeof(KEY_BASE_BLOCK)
    );
    if (KeyObject->KeyNode != HiveRootNode)
    {
        ObDereferenceObject(KeyObject);
        ObCloseHandle(hRootKey, KernelMode);
        return STATUS_INVALID_PARAMETER;
    }

    /* 1. Flush semua dirty block ke file .VKEY sebelum dilepas */
    Status = VkpFlushHive(Hive);
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] WARNING: VkpFlushHive failed during unload of '%s' (0x%08X)\n",
                 MountPath, Status);
    }

    /* 2. Cabut status OBJ_PERMANENT agar Object Manager menghapusnya saat refcount == 0 */
    ObMakeTemporaryObject(KeyObject);

    ObDereferenceObject(KeyObject);
    ObCloseHandle(hRootKey, KernelMode);

    /* 3. Bebaskan seluruh alokasi memori milik PVK_HIVE */
    for (ULONG i = 0; i < Hive->StableBinCount; i++)
    {
        if (Hive->StableBins[i].BinBase != NULL)
        {
            UlFreePoolWithTag(Hive->StableBins[i].BinBase, 'VkHv');
            Hive->StableBins[i].BinBase = NULL;
        }
    }

    for (ULONG i = 0; i < Hive->VolatileBinCount; i++)
    {
        if (Hive->VolatileBins[i] != NULL)
        {
            UlFreePoolWithTag(Hive->VolatileBins[i], 'VkHv');
            Hive->VolatileBins[i] = NULL;
        }
    }

    if (Hive->DirtyVector != NULL)
    {
        UlFreePoolWithTag(Hive->DirtyVector, 'VkDv');
    }
    if (Hive->HiveFilePath.Buffer != NULL)
    {
        UlFreePoolWithTag(Hive->HiveFilePath.Buffer, 'VkHv');
    }
    if (Hive->MountPath.Buffer != NULL)
    {
        UlFreePoolWithTag(Hive->MountPath.Buffer, 'VkMt');
    }

    UlFreePoolWithTag(Hive, 'VkHv');
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpCaptureObjectPath(
    IN  POBJECT_ATTRIBUTES ObjectAttributes,
    IN  KPROCESSOR_MODE    PreviousMode,
    OUT PCHAR              OutPathBuffer,
    IN  ULONG              OutBufferSize
)
{
    OBJECT_ATTRIBUTES LocalAttr;
    ANSI_STRING LocalName;
    CHAR NameBuf[256];
    CHAR ParentBuf[256];
    VEASTATUS Status;

    if (!ObjectAttributes || !OutPathBuffer || OutBufferSize == 0)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlZeroMemory(OutPathBuffer, OutBufferSize);
    RtlZeroMemory(NameBuf, sizeof(NameBuf));
    RtlZeroMemory(ParentBuf, sizeof(ParentBuf));

    if (PreviousMode == UserMode)
    {
        if ((ULONG_PTR)ObjectAttributes >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        _VEA_TRY
        {
            RtlCopyMemory(&LocalAttr, ObjectAttributes, sizeof(OBJECT_ATTRIBUTES));
            if (!LocalAttr.ObjectName ||
                (ULONG_PTR)LocalAttr.ObjectName >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
            {
                return STATUS_ACCESS_VIOLATION;
            }

            RtlCopyMemory(&LocalName, LocalAttr.ObjectName, sizeof(ANSI_STRING));
            if (!LocalName.Buffer || LocalName.Length == 0 ||
                LocalName.Length >= sizeof(NameBuf) ||
                (ULONG_PTR)LocalName.Buffer >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
            {
                return STATUS_INVALID_PARAMETER;
            }

            RtlCopyMemory(NameBuf, LocalName.Buffer, LocalName.Length);
            NameBuf[LocalName.Length] = '\0';
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        RtlCopyMemory(&LocalAttr, ObjectAttributes, sizeof(OBJECT_ATTRIBUTES));
        if (!LocalAttr.ObjectName || !LocalAttr.ObjectName->Buffer ||
            LocalAttr.ObjectName->Length == 0 ||
            LocalAttr.ObjectName->Length >= sizeof(NameBuf))
        {
            return STATUS_INVALID_PARAMETER;
        }

        RtlCopyMemory(NameBuf, LocalAttr.ObjectName->Buffer, LocalAttr.ObjectName->Length);
        NameBuf[LocalAttr.ObjectName->Length] = '\0';
    }

    /* Jika ada RootDirectory (misal HKEY_USERS), gabungkan path parent + '/' + NameBuf */
    if (LocalAttr.RootDirectory != NULL)
    {
        PVK_KEY_OBJECT ParentKeyObj = NULL;
        Status = ObReferenceObjectByHandle(
            LocalAttr.RootDirectory,
            KEY_CREATE_SUB_KEY,
            VkKeyObjectType,
            PreviousMode,
            (PVOID*)&ParentKeyObj
        );

        if (VEA_SUCCESS(Status))
        {
            Status = VkpInitializeKeyObjectPath(ParentKeyObj);
            if (VEA_SUCCESS(Status))
            {
                RtlStringCbPrintfA(
                    OutPathBuffer,
                    OutBufferSize,
                    "%s/%s",
                    ParentKeyObj->FullKeyPath.Buffer,
                    NameBuf
                );
            }
            ObDereferenceObject(ParentKeyObj);
            return Status;
        }
        /* Jika RootDirectory adalah Object Directory (/REGISTRY/USER), ambil path-nya lewat ObQueryNameString */
        /* Fallback jika caller sudah mengirim full path */
    }

    RtlStringCbPrintfA(OutPathBuffer, OutBufferSize, "%s", NameBuf);
    return STATUS_SUCCESS;
}

/* EOF */