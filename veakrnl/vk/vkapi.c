/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : vkapi.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Syscall VeaKey Subsystem
 ----- Effective since 07-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-07-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file vkapi.c
 * --------------------------------------------------------------------- */

VOID
VEAPI
VkpDumpKeyRecursive(
    IN PVK_HIVE Hive,
    IN ULONG DirOffset,
    IN ULONG DepthLevel
);

/*
 * Open an existing VeaKey object and return a process handle for it.
 */
VEASTATUS
VEAPI
VeaOpenVeaKey(
    OUT PHANDLE KeyHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes
)
{
    PEPROCESS Process;
    PHANDLE_TABLE HandleTable;
    PVOID RootObject = NULL;
    OBJECT_ATTRIBUTES OpenAttributes;
    VEASTATUS Status;

    /* Validate the output and object-name arguments first. */
    if (!KeyHandle || !ObjectAttributes || !ObjectAttributes->ObjectName ||
        !ObjectAttributes->ObjectName->Buffer ||
        ObjectAttributes->ObjectName->Length == 0)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *KeyHandle = NULL;

    RtlCopyMemory(&OpenAttributes, ObjectAttributes, sizeof(OBJECT_ATTRIBUTES));

    /* OBJECT_ATTRIBUTES stores a parent object pointer internally, while
       this public VeaKey API receives a parent handle from the caller. */
    if (ObjectAttributes->RootDirectory != NULL)
    {
        OpenAttributes.RootDirectory = ObjectAttributes->RootDirectory;
    }

    /* Use the object manager lookup path so this operation never creates a
       missing key and returns STATUS_OBJECT_NAME_NOT_FOUND instead. */
    Status = ObOpenObjectByName(
        &OpenAttributes,
        VkKeyObjectType,
        KernelMode,
        DesiredAccess,
        NULL,
        KeyHandle
    );

    /* Drop the temporary parent reference after lookup has completed. */
    if (RootObject != NULL)
    {
        ObDereferenceObject(RootObject);
    }

    return Status;
}

VEASTATUS
VEAPI
VeaQueryValueKey(
    IN HANDLE KeyHandle,
    IN PANSI_STRING ValueName,
    OUT PULONG Type,
    OUT PVOID Data,
    IN ULONG DataSize,
    OUT PULONG ResultLength
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    VEASTATUS Status;

    Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_QUERY_VALUE,
        VkKeyObjectType,
        KernelMode,
        (PVOID)&KeyObject
    );

    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    Status = VkpQueryValueKey(KeyObject, ValueName, Type, Data, DataSize, ResultLength);

    ObDereferenceObject(KeyObject);

    return Status;
}

VEASTATUS
VEAPI
VeaQueryKeyPath(
    IN HANDLE KeyHandle,
    OUT PANSI_STRING KeyPath
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    PEPROCESS CurrentProcess;
    VEASTATUS Status;

    if (!KeyPath)
    {
        return STATUS_INVALID_PARAMETER;
    }

    CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
    if (!CurrentProcess || !CurrentProcess->ObjectTable)
    {
        return STATUS_INVALID_HANDLE;
    }

    Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_QUERY_VALUE,
        VkKeyObjectType,
        KernelMode,
        (PVOID)&KeyObject
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = VkpInitializeKeyObjectPath(KeyObject);
    if (VEA_SUCCESS(Status))
    {
        ULONG RequiredLength = KeyObject->FullKeyPath.Length + 1;

        /* Check KeyPath maximum length is big enough */
        if (!KeyPath->Buffer || KeyPath->MaximumLength < RequiredLength)
        {
            /* Report text length; caller must add one byte for '\0'. */
            KeyPath->Length = KeyObject->FullKeyPath.Length;
            KeyPath->MaximumLength = (USHORT)RequiredLength;
            ObDereferenceObject(KeyObject);
            return STATUS_BUFFER_TOO_SMALL;
        }

        /* Copy it */
        RtlCopyMemory(
            KeyPath->Buffer,
            KeyObject->FullKeyPath.Buffer,
            KeyObject->FullKeyPath.Length
        );
        KeyPath->Buffer[KeyObject->FullKeyPath.Length] = '\0';
        KeyPath->Length = KeyObject->FullKeyPath.Length;
    }

    ObDereferenceObject(KeyObject);
    return Status;
}

VEASTATUS
VEAPI
VeaDumpKdPrint(
    IN HANDLE KeyHandle
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    VEASTATUS Status;

    // 1. Resolve Handle dari User Mode / Kernel Mode ke Object Manager
    // **FIXME
    Status = ObReferenceObjectByHandle(
        KeyHandle,               
        KEY_READ_ACCESS,        // Expected Object Type
        VkKeyObjectType,    // Validate UserMode / KernelMode Boundary
        KernelMode,
        (PVOID*)&KeyObject
    );

    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[Vk] ERROR | VeaDumpKdPrint received invalid handle!\n");
        return Status;
    }

    // 2. Extract Hive & Node dari VK_KEY_OBJECT
    PVK_HIVE Hive = KeyObject->HiveBase;
    ULONG TargetOffset = KeyObject->KeyOffset;

    if (!Hive || TargetOffset == 0)
    {
        ObDereferenceObject(KeyObject);
        return STATUS_INVALID_HANDLE;
    }

    // 3. Print Header Information
    KdPrintf("\n==================================================\n");
    KdPrintf("          VEAOS REGISTRY DUMP (SYSCALL)           \n");
    KdPrintf("==================================================\n");
    KdPrintf("Hive Path    : %s\n", Hive->HiveFilePath.Buffer ? Hive->HiveFilePath.Buffer : "Volatile-Only");
    KdPrintf("Dump Root Off: 0x%X\n", TargetOffset);
    KdPrintf("Volatile Bins: %u Bins\n", Hive->VolatileBinCount);
    KdPrintf("--------------------------------------------------\n");

    // 4. Panggil Helper Rekursif Internal (Vkp...)
    VkpDumpKeyRecursive(Hive, TargetOffset, 0);

    KdPrintf("==================================================\n\n");

    // 5. Release Object Reference
    ObDereferenceObject(KeyObject);

    return STATUS_SUCCESS;
}

static VEASTATUS
VkpEnsureKeyPathRecursive(
    IN PVK_HIVE Hive,
    IN ULONG RootOffset,
    IN PANSI_STRING RelativePath,
    IN ULONG CreateOptions,
    OUT PULONG FinalKeyOffset,
    OUT PBOOLEAN KeyCreated
)
{
    VEASTATUS Status;
    ULONG CurrentOffset = RootOffset;
    BOOLEAN CreatedAny = FALSE;

    if (!Hive || RootOffset == 0 || !RelativePath || !RelativePath->Buffer || RelativePath->Length == 0 ||
        !FinalKeyOffset || !KeyCreated)
    {
        return STATUS_INVALID_PARAMETER;
    }

    *FinalKeyOffset = RootOffset;
    *KeyCreated = FALSE;

    PKEY_DIRECTORY_NODE CurrentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, RootOffset);
    if (!CurrentNode || CurrentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    CHAR PathBuffer[256];
    ULONG PathLen = RelativePath->Length;
    if (PathLen >= sizeof(PathBuffer))
    {
        return STATUS_NAME_TOO_LONG;
    }

    RtlZeroMemory(PathBuffer, sizeof(PathBuffer));
    RtlCopyMemory(PathBuffer, RelativePath->Buffer, PathLen);
    PathBuffer[PathLen] = '\0';

    PCHAR Cursor = PathBuffer;
    while (*Cursor == '/')
    {
        Cursor++;
    }

    while (*Cursor != '\0')
    {
        while (*Cursor == '/')
        {
            Cursor++;
        }

        if (*Cursor == '\0')
        {
            break;
        }

        PCHAR TokenStart = Cursor;
        while (*Cursor != '\0' && *Cursor != '/')
        {
            Cursor++;
        }

        ULONG TokenLen = (ULONG)(Cursor - TokenStart);
        if (TokenLen == 0)
        {
            continue;
        }

        CHAR TokenBuffer[128];
        if (TokenLen >= sizeof(TokenBuffer))
        {
            return STATUS_NAME_TOO_LONG;
        }

        RtlZeroMemory(TokenBuffer, sizeof(TokenBuffer));
        RtlCopyMemory(TokenBuffer, TokenStart, TokenLen);

        ANSI_STRING TokenName;
        TokenName.Buffer = TokenBuffer;
        TokenName.Length = (USHORT)TokenLen;
        TokenName.MaximumLength = (USHORT)TokenLen;

        ULONG ChildOffset = 0;
        PKEY_DIRECTORY_NODE ExistingNode = VkpFindSubkey(
            Hive,
            CurrentNode,
            TokenBuffer,
            TokenLen,
            &ChildOffset
        );

        if (!ExistingNode)
        {
            if (CreateOptions & REG_OPTION_VOLATILE)
            {
                Status = VkpAttachVolatileSubkey(Hive, CurrentOffset, &TokenName, &ChildOffset);
            }
            else
            {
                Status = VkpAttachStableSubkey(Hive, CurrentOffset, &TokenName, &ChildOffset);
            }

            if (!VEA_SUCCESS(Status))
            {
                return Status;
            }

            CreatedAny = TRUE;
        }

        CurrentOffset = ChildOffset;
        *FinalKeyOffset = CurrentOffset;

        CurrentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, CurrentOffset);
        if (!CurrentNode || CurrentNode->Signature != KEY_DIR_SIG)
        {
            return STATUS_OBJECT_TYPE_MISMATCH;
        }
    }

    *KeyCreated = CreatedAny;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaCreateKey(
    OUT PHANDLE KeyHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes,
    IN ULONG TitleIndex,
    IN PANSI_STRING Class OPTIONAL,
    IN ULONG CreateOptions,
    OUT PULONG Disposition OPTIONAL
)
{
    VEASTATUS Status;

    UNREFERENCED_PARAMETER(TitleIndex);
    UNREFERENCED_PARAMETER(Class);

    if (!KeyHandle || !ObjectAttributes || !ObjectAttributes->ObjectName)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PCHAR FullPath = ObjectAttributes->ObjectName->Buffer;
    USHORT PathLen = ObjectAttributes->ObjectName->Length;

    if (!FullPath || PathLen == 0)
    {
        return STATUS_INVALID_PARAMETER;
    }

    ANSI_STRING RelativePathStr;
    CHAR RelativePathBuf[256];
    ULONG RelativePathLen = 0;

    if (FullPath[0] == '/')
    {
        RelativePathLen = PathLen - 1;
        if (RelativePathLen > sizeof(RelativePathBuf) - 1)
        {
            return STATUS_NAME_TOO_LONG;
        }

        RtlZeroMemory(RelativePathBuf, sizeof(RelativePathBuf));
        RtlCopyMemory(RelativePathBuf, FullPath + 1, RelativePathLen);
    }
    else
    {
        RelativePathLen = PathLen;
        if (RelativePathLen > sizeof(RelativePathBuf) - 1)
        {
            return STATUS_NAME_TOO_LONG;
        }

        RtlZeroMemory(RelativePathBuf, sizeof(RelativePathBuf));
        RtlCopyMemory(RelativePathBuf, FullPath, RelativePathLen);
    }

    RelativePathStr.Buffer = RelativePathBuf;
    RelativePathStr.Length = (USHORT)RelativePathLen;
    RelativePathStr.MaximumLength = (USHORT)RelativePathLen;

    PVK_KEY_OBJECT ParentKeyObject = NULL;
    HANDLE ParentHandle = ObjectAttributes->RootDirectory;
    HANDLE OpenedParentHandle = NULL; // Untuk melacak handle temporary agar bisa ditutup

    if (ParentHandle != NULL)
    {
        Status = ObReferenceObjectByHandle(
            ParentHandle,
            0x10000,
            VkKeyObjectType,
            KernelMode,
            (PVOID*)&ParentKeyObject
        );

        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }
    else
    {
        LONG LastSlashIndex = -1;
        for (LONG i = (LONG)PathLen - 1; i >= 0; i--)
        {
            if (FullPath[i] == '/')
            {
                LastSlashIndex = i;
                break;
            }
        }

        if (LastSlashIndex > 0)
        {
            CHAR ParentPathBuf[256];
            ULONG ParentPathLen = (ULONG)LastSlashIndex;
            if (ParentPathLen >= sizeof(ParentPathBuf))
            {
                return STATUS_NAME_TOO_LONG;
            }

            RtlZeroMemory(ParentPathBuf, sizeof(ParentPathBuf));
            RtlCopyMemory(ParentPathBuf, FullPath, ParentPathLen);

            ANSI_STRING ParentPathStr;
            ParentPathStr.Buffer = ParentPathBuf;
            ParentPathStr.Length = (USHORT)ParentPathLen;
            ParentPathStr.MaximumLength = (USHORT)ParentPathLen;

            OBJECT_ATTRIBUTES ParentObjAttr;
            RtlZeroMemory(&ParentObjAttr, sizeof(OBJECT_ATTRIBUTES));
            ParentObjAttr.ObjectName = &ParentPathStr;
            ParentObjAttr.RootDirectory = NULL;

            Status = ObOpenObjectByName(
                &ParentObjAttr,
                VkKeyObjectType,
                KernelMode,
                KEY_CREATE_SUB_KEY,
                NULL,
                &OpenedParentHandle
            );

            if (!VEA_SUCCESS(Status))
            {
                DPRINT("VeaCreateKey: ObOpenObjectByName failed: 0x%x\n", Status);
                return Status;
            }

            Status = ObReferenceObjectByHandle(
                OpenedParentHandle,
                0x10000,
                VkKeyObjectType,
                KernelMode,
                (PVOID*)&ParentKeyObject
            );

            if (!VEA_SUCCESS(Status))
            {
                DPRINT("VeaCreateKey: ObReferenceObjectByHandle failed: 0x%x\n", Status);
                ObCloseHandle(OpenedParentHandle, KernelMode);
                return Status;
            }
        }
        else
        {
            return STATUS_OBJECT_PATH_INVALID;
        }
    }

    PVK_HIVE Hive = ParentKeyObject->HiveBase;
    ULONG ParentOffset = ParentKeyObject->KeyOffset;
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    ParentKeyObject->KeyNode = ParentNode;

    ULONG TargetSubkeyOffset = 0;
    BOOLEAN IsNewKeyCreated = FALSE;

    if (ObjectAttributes->RootDirectory != NULL)
    {
        Status = VkpEnsureKeyPathRecursive(
            Hive,
            ParentOffset,
            &RelativePathStr,
            CreateOptions,
            &TargetSubkeyOffset,
            &IsNewKeyCreated
        );
    }
    else
    {
        CHAR LeafNameBuf[128];
        ULONG LeafNameLen = 0;
        LONG LastSlashIndex = -1;

        for (LONG i = (LONG)PathLen - 1; i >= 0; i--)
        {
            if (FullPath[i] == '/')
            {
                LastSlashIndex = i;
                break;
            }
        }

        if (LastSlashIndex >= 0)
        {
            LeafNameLen = (ULONG)(PathLen - (LastSlashIndex + 1));
            if (LeafNameLen >= sizeof(LeafNameBuf))
            {
                ObDereferenceObject(ParentKeyObject);
                if (OpenedParentHandle) ObCloseHandle(OpenedParentHandle, KernelMode);
                return STATUS_NAME_TOO_LONG;
            }

            RtlZeroMemory(LeafNameBuf, sizeof(LeafNameBuf));
            RtlCopyMemory(LeafNameBuf, FullPath + LastSlashIndex + 1, LeafNameLen);

            ANSI_STRING LeafNameStr;
            LeafNameStr.Buffer = LeafNameBuf;
            LeafNameStr.Length = (USHORT)LeafNameLen;
            LeafNameStr.MaximumLength = (USHORT)LeafNameLen;

            if (LeafNameLen > 0)
            {
                if (CreateOptions & REG_OPTION_VOLATILE)
                {
                    Status = VkpAttachVolatileSubkey(
                        Hive, 
                        ParentOffset, 
                        &LeafNameStr, 
                        &TargetSubkeyOffset
                    );
                }
                else
                {
                    Status = VkpAttachStableSubkey(
                        Hive, 
                        ParentOffset, 
                        &LeafNameStr, 
                        &TargetSubkeyOffset
                    );
                }

                if (Status == STATUS_OBJECT_NAME_COLLISION)
                {
                    Status = STATUS_SUCCESS;
                    IsNewKeyCreated = FALSE;
                }
                else if (!VEA_SUCCESS(Status))
                {
                    ObDereferenceObject(ParentKeyObject);
                    if (OpenedParentHandle) ObCloseHandle(OpenedParentHandle, KernelMode);
                    return Status;
                }
                else
                {
                    IsNewKeyCreated = TRUE;
                }
            }
            else
            {
                Status = STATUS_OBJECT_PATH_INVALID;
            }
        }
        else
        {
            Status = STATUS_OBJECT_PATH_INVALID;
        }
    }

    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(ParentKeyObject);
        if (OpenedParentHandle) ObCloseHandle(OpenedParentHandle, KernelMode);
        return Status;
    }

    // Lepas parent dereference & tutup handle parent sementara jika ada
    ObDereferenceObject(ParentKeyObject);
    if (OpenedParentHandle)
    {
        ObCloseHandle(OpenedParentHandle, KernelMode);
        OpenedParentHandle = NULL;
    }

    PKEY_DIRECTORY_NODE TargetDirNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, TargetSubkeyOffset);
    PVK_KEY_OBJECT TargetKeyObject = NULL;

    Status = ObCreateObject(
        KeGetPreviousMode(),
        VkKeyObjectType,
        ObjectAttributes,
        KeGetPreviousMode(),
        NULL,
        sizeof(VK_KEY_OBJECT),
        0,
        0,
        (PVOID*)&TargetKeyObject
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    RtlZeroMemory(TargetKeyObject, sizeof(VK_KEY_OBJECT));
    TargetKeyObject->HiveBase  = Hive;
    TargetKeyObject->KeyNode   = TargetDirNode;
    TargetKeyObject->KeyOffset = TargetSubkeyOffset;

    Status = VkpInitializeKeyObjectPath(TargetKeyObject);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(TargetKeyObject);
        return Status;
    }

    // Panggil ObInsertObject versi baru (6 parameter)
    // Parameter DesiredAccess & KeyHandle langsung dikirim ke ObInsertObject
    Status = ObInsertObject(
        TargetKeyObject,
        NULL,           // AccessState
        DesiredAccess,  // DesiredAccess
        0,              // ObjectPointerBias
        NULL,           // NewObject
        KeyHandle       // Target handle dikembalikan langsung via ObInsertObject
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (Disposition != NULL)
    {
        *Disposition = IsNewKeyCreated ? REG_CREATED_NEW_KEY : REG_OPENED_EXISTING_KEY;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaSetValueKey(
    IN HANDLE KeyHandle,
    IN PANSI_STRING ValueName, // Nama File Node
    IN ULONG TitleIndex,
    IN ULONG Type,
    IN PVOID Data,
    IN ULONG DataSize
)
{
    if (!KeyHandle || !ValueName || !ValueName->Buffer)
    {
        return STATUS_INVALID_PARAMETER;
    }

    // =========================================================================
    // STEP 1: Ambil VK_KEY_OBJECT dari Handle Table
    // =========================================================================
    PVK_KEY_OBJECT KeyObject = NULL;
    VEASTATUS Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_SET_VALUE,
        VkKeyObjectType,
        KernelMode,
        (PVOID*)&KeyObject
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    PVK_HIVE Hive = KeyObject->HiveBase;
    PKEY_DIRECTORY_NODE TargetNode = KeyObject->KeyNode;

    // Cek apakah Key Parent ini Volatile (lewat Flag DIR_VOLATILE atau Offset Masking)
    BOOLEAN IsVolatile = (VkIsVolatileOffset(KeyObject->KeyOffset) || 
                         (TargetNode->Flags & KEY_DIR_VOLATILE)) ? TRUE : FALSE;

    // Check duplicate. after check, we should update data in place
    ULONG ExistingNodeOffset = 0;
    PKEY_FILE_NODE ExistingFileNode =
        VkpFindValueNode(Hive, TargetNode, ValueName, &ExistingNodeOffset);

    if (ExistingFileNode != NULL)
    {
        BOOLEAN WasInline = (ExistingFileNode->Flags & KEY_FILE_INLINE) ||
                            ExistingFileNode->DataLength <= sizeof(ULONG);

        // (A) Data baru <= 4 byte: SELALU inline di DataPOffset
        if (DataSize <= sizeof(ULONG))
        {
            ULONG InlineData = 0;
            if (Data != NULL && DataSize > 0)
            {
                RtlCopyMemory(&InlineData, Data, DataSize);
            }
            ExistingFileNode->DataPOffset = InlineData;
            ExistingFileNode->DataLength  = DataSize;
            ExistingFileNode->Type        = Type;
            ExistingFileNode->Flags      |= KEY_FILE_INLINE;

            VkpMarkCellDirty(Hive, ExistingNodeOffset);
            ObDereferenceObject(KeyObject);
            return STATUS_SUCCESS;
        }

        if (Data == NULL)
        {
            ObDereferenceObject(KeyObject);
            return STATUS_INVALID_PARAMETER;
        }

        // (B) Data > 4 byte, value lama out-of-line dan cukup: timpa di tempat
        if (!WasInline && DataSize <= ExistingFileNode->DataLength)
        {
            PVOID ExistingDataCell = VkpGetCellPointer(Hive, ExistingFileNode->DataPOffset);
            if (ExistingDataCell)
            {
                RtlCopyMemory((PUCHAR)ExistingDataCell + sizeof(LONG), Data, DataSize);
                ExistingFileNode->DataLength = DataSize;
                ExistingFileNode->Type       = Type;

                VkpMarkCellDirty(Hive, ExistingFileNode->DataPOffset);
                VkpMarkCellDirty(Hive, ExistingNodeOffset);
                ObDereferenceObject(KeyObject);
                return STATUS_SUCCESS;
            }
        }

        // (C) Butuh cell data baru
        {
            ULONG NewDataOffset = 0;
            ULONG CellAllocSize = DataSize + sizeof(LONG);
            PVOID NewDataCell = IsVolatile
                ? VkpAllocateVolatileCell(Hive, CellAllocSize, &NewDataOffset)
                : VkpAllocateStableCell(Hive, CellAllocSize, &NewDataOffset);
                

            if (!NewDataCell)
            {
                ObDereferenceObject(KeyObject);
                return STATUS_INSUFFICIENT_RESOURCES;
            }

            if (IsVolatile)
            {
                NewDataOffset = VkMakeVolatileOffset(NewDataOffset);   // <-- yang tadi hilang
            }

            *(PLONG)NewDataCell = -(LONG)CellAllocSize;
            RtlCopyMemory((PUCHAR)NewDataCell + sizeof(LONG), Data, DataSize);

            ExistingFileNode->DataPOffset = NewDataOffset;
            ExistingFileNode->DataLength  = DataSize;
            ExistingFileNode->Type        = Type;
            ExistingFileNode->Flags      &= ~KEY_FILE_INLINE;

            VkpMarkCellDirty(Hive, ExistingNodeOffset);
            ObDereferenceObject(KeyObject);
            return STATUS_SUCCESS;
        }
    }

    // =========================================================================
    // STEP 2: Alokasikan Cell untuk KEY_FILE_NODE
    // =========================================================================
    ULONG FileNodeOffset = 0;
    PKEY_FILE_NODE FileNode = NULL;
    ULONG NodeAllocationSize = sizeof(KEY_FILE_NODE) + ValueName->Length;

    if (IsVolatile)
    {
        FileNode = (PKEY_FILE_NODE)VkpAllocateVolatileCell(Hive, NodeAllocationSize, &FileNodeOffset);
        if (FileNode != NULL)
        {
            FileNodeOffset = VkMakeVolatileOffset(FileNodeOffset);
        }
    }
    else
    {
        FileNode = (PKEY_FILE_NODE)VkpAllocateStableCell(Hive, NodeAllocationSize, &FileNodeOffset);
    }

    if (!FileNode || FileNodeOffset == 0 || FileNodeOffset == 0xFFFFFFFF)
    {
        ObDereferenceObject(KeyObject);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(FileNode, NodeAllocationSize);      // <-- pindah ke sini

    // STEP 3
    ULONG DataOffset = 0;
    ULONG InlineFlag = 0;

    if (DataSize <= sizeof(ULONG))
    {
        if (Data != NULL && DataSize > 0)
        {
            RtlCopyMemory(&DataOffset, Data, DataSize);
        }
        InlineFlag = KEY_FILE_INLINE;
    }
    else
    {
        if (Data == NULL)
        {
            ObDereferenceObject(KeyObject);
            return STATUS_INVALID_PARAMETER;
        }

        PVOID DataCellPtr = NULL;
        ULONG CellAllocSize = DataSize + sizeof(LONG);

        if (IsVolatile)
        {
            DataCellPtr = VkpAllocateVolatileCell(Hive, CellAllocSize, &DataOffset);
            if (DataCellPtr != NULL)
            {
                DataOffset = VkMakeVolatileOffset(DataOffset);
            }
        }
        else
        {
            DataCellPtr = VkpAllocateStableCell(Hive, CellAllocSize, &DataOffset);
        }

        if (!DataCellPtr)
        {
            ObDereferenceObject(KeyObject);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        *(PLONG)DataCellPtr = -(LONG)CellAllocSize;
        RtlCopyMemory((PUCHAR)DataCellPtr + sizeof(LONG), Data, DataSize);
    }

    // STEP 4
    FileNode->CellSize        = -(LONG)NodeAllocationSize;
    FileNode->Signature       = KEY_FILE_SIG;
    FileNode->NextValueOffset = 0;
    FileNode->NameLength      = ValueName->Length;
    FileNode->DataPOffset     = DataOffset;
    FileNode->DataLength      = DataSize;
    FileNode->Type            = Type;
    FileNode->Flags           = (IsVolatile ? KEY_FILE_VOLATILE : KEY_FILE_DEFAULT) | InlineFlag;

    // Copy string Nama File Node ke Flexible Array Member
    RtlCopyMemory(FileNode->Name, ValueName->Buffer, ValueName->Length);

    TargetNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, KeyObject->KeyOffset);
    KeyObject->KeyNode = TargetNode;

    // =========================================================================
    // STEP 5: Attach File Node ke Single Linked List milik Target Directory Node
    // =========================================================================
    if (TargetNode->FirstValueOffset == 0)
    {
        // Jika belum punya File Node sama sekali, pasang di head
        TargetNode->FirstValueOffset = FileNodeOffset;
        VkpMarkCellDirty(Hive, KeyObject->KeyOffset);
    }
    else
    {
        // Traverse linked list lewat NextValueOffset sampai ketemu ekornya
        ULONG CurrentOffset = TargetNode->FirstValueOffset;
        PKEY_FILE_NODE CurrentFileNode = NULL;

        while (CurrentOffset != 0)
        {
            CurrentFileNode = (PKEY_FILE_NODE)VkpGetCellPointer(Hive, CurrentOffset);
            if (!CurrentFileNode)
            {
                break;
            }

            if (CurrentFileNode->NextValueOffset == 0)
            {
                // Sambungkan ke ekor
                CurrentFileNode->NextValueOffset = FileNodeOffset;
                VkpMarkCellDirty(Hive, CurrentOffset);
                break;
            }

            CurrentOffset = CurrentFileNode->NextValueOffset;
        }
    }

    ObDereferenceObject(KeyObject);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaEnumerateKey(
    IN HANDLE KeyHandle,
    IN ULONG Index,
    OUT PCHAR SubKeyName,
    IN ULONG SubKeyNameSize,
    OUT PULONG ResultNameLength OPTIONAL,
    OUT PULONG SubKeyCount OPTIONAL,
    OUT PULONG Flags OPTIONAL
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    CHAR KernelNameBuf[256];
    ULONG LocalNameLen = 0;
    ULONG LocalSubKeyCount = 0;
    ULONG LocalFlags = 0;
    VEASTATUS Status;

    if (PreviousMode == UserMode)
    {
        if ((SubKeyName && (ULONG_PTR)SubKeyName >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (ResultNameLength && (ULONG_PTR)ResultNameLength >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (SubKeyCount && (ULONG_PTR)SubKeyCount >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (Flags && (ULONG_PTR)Flags >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_READ_ACCESS,
        VkKeyObjectType,
        PreviousMode,
        (PVOID*)&KeyObject
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    RtlZeroMemory(KernelNameBuf, sizeof(KernelNameBuf));
    Status = VkpEnumerateKey(
        KeyObject,
        Index,
        KernelNameBuf,
        sizeof(KernelNameBuf),
        &LocalNameLen,
        &LocalSubKeyCount,
        &LocalFlags
    );

    ObDereferenceObject(KeyObject);

    if (Status == STATUS_NO_MORE_ENTRIES)
    {
        return Status;
    }

    if (VEA_SUCCESS(Status) && (!SubKeyName || SubKeyNameSize < LocalNameLen + 1))
    {
        Status = STATUS_BUFFER_TOO_SMALL;
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            if (ResultNameLength) *ResultNameLength = LocalNameLen;
            if (SubKeyCount)      *SubKeyCount      = LocalSubKeyCount;
            if (Flags)            *Flags            = LocalFlags;

            if (VEA_SUCCESS(Status) && SubKeyName)
            {
                RtlCopyMemory(SubKeyName, KernelNameBuf, LocalNameLen + 1);
            }
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return GetExceptionCode();
        }
        _VEA_END;
    }
    else
    {
        if (ResultNameLength) *ResultNameLength = LocalNameLen;
        if (SubKeyCount)      *SubKeyCount      = LocalSubKeyCount;
        if (Flags)            *Flags            = LocalFlags;

        if (VEA_SUCCESS(Status) && SubKeyName)
        {
            RtlCopyMemory(SubKeyName, KernelNameBuf, LocalNameLen + 1);
        }
    }

    return Status;
}

VEASTATUS
VEAPI
VeaEnumerateValueKey(
    IN HANDLE KeyHandle,
    IN ULONG Index,
    OUT PCHAR ValueName,
    IN ULONG ValueNameSize,
    OUT PULONG ResultNameLength OPTIONAL,
    OUT PULONG Type OPTIONAL,
    OUT PVOID Data OPTIONAL,
    IN ULONG DataSize,
    OUT PULONG ResultDataLength OPTIONAL
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    CHAR KernelNameBuf[256];
    UCHAR StackDataBuf[512];
    PVOID KernelDataPtr = StackDataBuf;
    ULONG KernelDataCap = sizeof(StackDataBuf);
    BOOLEAN PoolAllocated = FALSE;
    ULONG LocalNameLen = 0;
    ULONG LocalDataLen = 0;
    ULONG LocalType = 0;
    VEASTATUS Status;

    if (PreviousMode == UserMode)
    {
        if ((ValueName && (ULONG_PTR)ValueName >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (ResultNameLength && (ULONG_PTR)ResultNameLength >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (Type && (ULONG_PTR)Type >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (Data && (ULONG_PTR)Data >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS) ||
            (ResultDataLength && (ULONG_PTR)ResultDataLength >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS))
        {
            return STATUS_ACCESS_VIOLATION;
        }
    }

    Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_QUERY_VALUE,
        VkKeyObjectType,
        PreviousMode,
        (PVOID*)&KeyObject
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (DataSize > sizeof(StackDataBuf))
    {
        KernelDataPtr = UlAllocatePoolWithTag(NonPagedPool, DataSize, 'VkEn');
        if (!KernelDataPtr)
        {
            ObDereferenceObject(KeyObject);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        KernelDataCap = DataSize;
        PoolAllocated = TRUE;
    }

    RtlZeroMemory(KernelNameBuf, sizeof(KernelNameBuf));
    RtlZeroMemory(KernelDataPtr, KernelDataCap);

    Status = VkpEnumerateValueKey(
        KeyObject,
        Index,
        KernelNameBuf,
        sizeof(KernelNameBuf),
        &LocalNameLen,
        &LocalType,
        KernelDataPtr,
        KernelDataCap,
        &LocalDataLen
    );

    ObDereferenceObject(KeyObject);

    if (Status == STATUS_NO_MORE_ENTRIES)
    {
        if (PoolAllocated) UlFreePoolWithTag(KernelDataPtr, 'VkEn');
        return Status;
    }

    /* Cek kecukupan buffer milik caller */
    if (VEA_SUCCESS(Status))
    {
        if (!ValueName || ValueNameSize < LocalNameLen + 1)
        {
            Status = STATUS_BUFFER_TOO_SMALL;
        }
        else if (LocalDataLen > 0 && (!Data || DataSize < LocalDataLen))
        {
            Status = STATUS_BUFFER_TOO_SMALL;
        }
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            if (ResultNameLength) *ResultNameLength = LocalNameLen;
            if (Type)             *Type             = LocalType;
            if (ResultDataLength) *ResultDataLength = LocalDataLen;

            if (ValueName && ValueNameSize >= LocalNameLen + 1)
            {
                RtlCopyMemory(ValueName, KernelNameBuf, LocalNameLen + 1);
            }

            if (VEA_SUCCESS(Status) && LocalDataLen > 0 && Data)
            {
                RtlCopyMemory(Data, KernelDataPtr, LocalDataLen);
            }
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            Status = GetExceptionCode();
        }
        _VEA_END;
    }
    else
    {
        if (ResultNameLength) *ResultNameLength = LocalNameLen;
        if (Type)             *Type             = LocalType;
        if (ResultDataLength) *ResultDataLength = LocalDataLen;

        if (ValueName && ValueNameSize >= LocalNameLen + 1)
        {
            RtlCopyMemory(ValueName, KernelNameBuf, LocalNameLen + 1);
        }

        if (VEA_SUCCESS(Status) && LocalDataLen > 0 && Data)
        {
            RtlCopyMemory(Data, KernelDataPtr, LocalDataLen);
        }
    }

    if (PoolAllocated)
    {
        UlFreePoolWithTag(KernelDataPtr, 'VkEn');
    }

    return Status;
}

VEASTATUS
VEAPI
VeaInitializeKey(IN ULONG Flags)
{
    if (Flags == VK_INIT_BOOT_SM)
    {
        return VkpLoadHivesFromHiveList();
    }

    if (Flags >= VK_INIT_BOOT_ACCEPTED)
    {
        // TODO:
        // Placeholder kalau nanti mau bikin backup LastKnownGood
        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_PARAMETER;
}

VEASTATUS
VEAPI
VeaFlushKey(
    IN HANDLE KeyHandle
)
{
    PVK_KEY_OBJECT KeyObject = NULL;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    VEASTATUS Status;

    if (!KeyHandle)
    {
        return STATUS_INVALID_HANDLE;
    }

    Status = ObReferenceObjectByHandle(
        KeyHandle,
        KEY_QUERY_VALUE,
        VkKeyObjectType,
        PreviousMode,
        (PVOID*)&KeyObject
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = VkpFlushHive(KeyObject->HiveBase);

    ObDereferenceObject(KeyObject);
    return Status;
}

VEASTATUS
VEAPI
VeaLoadKey(
    IN POBJECT_ATTRIBUTES TargetKey,
    IN POBJECT_ATTRIBUTES SourceFile
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    CHAR MountPath[256];
    CHAR FilePath[260];
    PVK_HIVE LoadedHive = NULL;
    VEASTATUS Status;

    /* 1. Wajib memegang SeRestorePrivilege (seperti NT asli) */
    if (PreviousMode == UserMode &&
        !SfSinglePrivilegeCheck(SfRestorePrivilege, PreviousMode))
    {
        return STATUS_PRIVILEGE_NOT_HELD;
    }

    /* 2. Capture & validasi TargetKey (contoh: "/REGISTRY/USER/S-1-5-21-...-1000") */
    Status = VkpCaptureObjectPath(TargetKey, PreviousMode, MountPath, sizeof(MountPath));
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }
    VkpNormalizeRegistryPathSlashes(MountPath);

    /* 3. Capture & validasi SourceFile (contoh: "D1P1:/User/Rasya/NTUSER.VKEY") */
    Status = VkpCaptureObjectPath(SourceFile, PreviousMode, FilePath, sizeof(FilePath));
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    /* 4. Load hive dari file & mount ke Object Manager */
    Status = VkpLoadAndMountHiveFromFile(FilePath, MountPath, &LoadedHive);
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[Vk] VeaLoadKey failed ('%s' -> '%s'): 0x%08X\n",
               FilePath, MountPath, Status);
        return Status;
    }

    DPRINT("[Vk] VeaLoadKey mounted '%s' -> '%s'\n", FilePath, MountPath);
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaUnloadKey(
    IN POBJECT_ATTRIBUTES TargetKey
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    CHAR MountPath[256];
    VEASTATUS Status;

    /* 1. Wajib memegang SeRestorePrivilege */
    if (PreviousMode == UserMode &&
        !SfSinglePrivilegeCheck(SfRestorePrivilege, PreviousMode))
    {
        return STATUS_PRIVILEGE_NOT_HELD;
    }

    /* 2. Capture path mount point yang mau dilepas */
    Status = VkpCaptureObjectPath(TargetKey, PreviousMode, MountPath, sizeof(MountPath));
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }
    VkpNormalizeRegistryPathSlashes(MountPath);

    /* 3. Flush & unmount hive */
    Status = VkpUnloadHive(MountPath);
    if (!VEA_SUCCESS(Status))
    {
        DPRINT("[Vk] VeaUnloadKey failed for '%s': 0x%08X\n", MountPath, Status);
    }

    return Status;
}

/* EOF */