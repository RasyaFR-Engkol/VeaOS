/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : vkobject.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VeaKey Subsystem
 ----- Effective since 07-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-07-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file vkobject.c
 * --------------------------------------------------------------------- 
 * DATE       : 01-08-2026
 * NAME       : RasyaFR-Engkol
 * REVISION:  : VkpParseKey supporting Symlink
 * --------------------------------------------------------------------- */

PVOID
VEAPI
VkpGetCellPointer(
    PVK_HIVE Hive,
    ULONG CellOffset
);

VEASTATUS
VEAPI
VkpInitializeKeyObjectPath(
    IN PVK_KEY_OBJECT KeyObject
)
{
    const CHAR *RegistryPrefix;
    PKEY_DIRECTORY_NODE RootNode;
    PKEY_DIRECTORY_NODE CurrentNode;
    PKEY_DIRECTORY_NODE Components[64];
    ULONG PrefixLength;
    ULONG ComponentCount = 0;
    ULONG PathLength = 0;
    ULONG Position;

    if (KeyObject->HiveBase == VkSamHive)
    {
        RegistryPrefix = "/REGISTRY/MACHINE/SAM";
    }
    else if (KeyObject->HiveBase == VkSoftwareHive)
    {
        RegistryPrefix = "/REGISTRY/MACHINE/SOFTWARE";
    }
    else
    {
        RegistryPrefix = "/REGISTRY/MACHINE/SYSTEM";
    }

    if (!KeyObject || !KeyObject->HiveBase || !KeyObject->KeyNode)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RootNode = (PKEY_DIRECTORY_NODE)(
        (PUCHAR)KeyObject->HiveBase->BaseBlock + sizeof(KEY_BASE_BLOCK)
    );
    CurrentNode = KeyObject->KeyNode;

    while (CurrentNode != RootNode)
    {
        if (ComponentCount >= sizeof(Components) / sizeof(Components[0]) ||
            CurrentNode->NameLength == 0)
        {
            return STATUS_NAME_TOO_LONG;
        }

        Components[ComponentCount++] = CurrentNode;

        if (CurrentNode->ParentOffset == 0)
        {
            return STATUS_OBJECT_PATH_INVALID;
        }

        CurrentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(
            KeyObject->HiveBase,
            CurrentNode->ParentOffset
        );

        if (!CurrentNode || CurrentNode->Signature != KEY_DIR_SIG)
        {
            return STATUS_OBJECT_TYPE_MISMATCH;
        }
    }

    PrefixLength = (ULONG)RtlRawStringLength(RegistryPrefix);
    PathLength = PrefixLength;
    for (ULONG i = 0; i < ComponentCount; i++)
    {
        PathLength += 1 + Components[i]->NameLength;
    }

    if (PathLength + 1 > sizeof(KeyObject->FullKeyPathBuffer))
    {
        return STATUS_NAME_TOO_LONG;
    }

    RtlZeroMemory(KeyObject->FullKeyPathBuffer, sizeof(KeyObject->FullKeyPathBuffer));
    RtlCopyMemory(
        KeyObject->FullKeyPathBuffer,
        (PVOID)RegistryPrefix,
        PrefixLength
    );
    Position = PrefixLength;

    while (ComponentCount != 0)
    {
        PKEY_DIRECTORY_NODE Component = Components[--ComponentCount];

        KeyObject->FullKeyPathBuffer[Position++] = '/';
        RtlCopyMemory(
            KeyObject->FullKeyPathBuffer + Position,
            Component->Name,
            Component->NameLength
        );
        Position += Component->NameLength;
    }

    KeyObject->FullKeyPathBuffer[Position] = '\0';
    KeyObject->FullKeyPath.Buffer = KeyObject->FullKeyPathBuffer;
    KeyObject->FullKeyPath.Length = (USHORT)Position;
    KeyObject->FullKeyPath.MaximumLength = VK_MAX_KEY_PATH_LENGTH;

    return STATUS_SUCCESS;
}

static PCHAR VkpGetNextToken(PCHAR Path, PCHAR* SavePtr) {
    PCHAR Str = Path ? Path : *SavePtr;
    if (!Str || *Str == '\0') return NULL;

    // Skip leading slashes '/'
    while (*Str == '/') Str++;
    if (*Str == '\0') return NULL;

    PCHAR TokenStart = Str;
    while (*Str != '\0' && *Str != '/') 
    {
        Str++;
    }

    if (*Str == '/') 
    {
        *Str = '\0';
        *SavePtr = Str + 1;
    } 
    else 
    {
        *SavePtr = Str;
    }

    return TokenStart;
}

VEASTATUS
VEAPI
VkpParseKeyObject(
    PVOID ParseObject,
    POB_LOOKUP_CONTEXT LookupContext,
    PVOID Context,
    PVOID *ResolvedObject
)
{
    PVK_KEY_OBJECT ParentKeyObject = (PVK_KEY_OBJECT)ParseObject;
    PVK_HIVE Hive = ParentKeyObject->HiveBase;
    PKEY_DIRECTORY_NODE CurrentNode = ParentKeyObject->KeyNode;
    PUCHAR HiveBuffer = (PUCHAR)Hive->BaseAddress;

    // Make sure Lookup is OK
    if (!LookupContext || !ResolvedObject) {
        return STATUS_INVALID_PARAMETER;
    }

    if (LookupContext->CaseInsensitive) {
        return STATUS_INVALID_PARAMETER;
    }

    // Make sure it is valid access mask
    POBJECT_TYPE TargetObjectType = LookupContext->ExpectedType 
                                    ? LookupContext->ExpectedType 
                                    : VkKeyObjectType;

    if (TargetObjectType != NULL && TargetObjectType->ValidAccessMask != 0)
    {
        // Make sure the right bit is passed and not a wrong bit
        if ((LookupContext->DesiredAccess & ~TargetObjectType->ValidAccessMask) != 0)
        {
            KdPrintf("[Vk] ERROR | Access mask 0x%X contains invalid bits for ObjectType (Valid: 0x%X)\n",
                     LookupContext->DesiredAccess,
                     TargetObjectType->ValidAccessMask);
            return STATUS_ACCESS_DENIED; 
        }
    }

    // If no remaining names, that means the target is ROOT itself
    if (LookupContext->RemainingName.Length == 0 ||
        LookupContext->RemainingName.Buffer == NULL)
    {
        *ResolvedObject = ParentKeyObject;
        return STATUS_SUCCESS;
    }


    // The remainingname condition is ofc the key path to KEY_FILE, or 
    // KEY_DIRECTORY. we need to parse it 1 by 1
    //
    // FIXME: We must use flexible PathBuffer
    CHAR PathBuffer[256];
    ULONG CopyLen = (LookupContext->RemainingName.Length < 255) 
                    ? LookupContext->RemainingName.Length 
                    : 255;
    RtlCopyMemory(PathBuffer, LookupContext->RemainingName.Buffer, CopyLen);
    PathBuffer[CopyLen] = '\0';

    // Tokenize it      
    PCHAR SavePtr = NULL;
    PCHAR Token = VkpGetNextToken(PathBuffer, &SavePtr);

    PKEY_DIRECTORY_NODE FoundChild = NULL;
    ULONG FoundChildOffset = 0;

    // Traverse the object through or Linked List
    while (Token != NULL)
    {
        ULONG TokenLen = (ULONG)RtlRawStringLength(Token);
        
        // Dapatkan token berikutnya untuk pengecekan InsertMode & iterasi selanjutnya
        PCHAR NextToken = VkpGetNextToken(NULL, &SavePtr);

            
        if (LookupContext->InsertMode && NextToken == NULL)
        {
            RtlCopyMemory(LookupContext->ReparseBuffer, Token, TokenLen + 1);
            RtlInitAnsiString(&LookupContext->RemainingName, LookupContext->ReparseBuffer);

            LookupContext->CurrentDirectory = ParentKeyObject; 
            *ResolvedObject = NULL; 
            return STATUS_SUCCESS; 
        }
        
        // Panggil helper universal
        FoundChild = VkpFindSubkey(Hive, CurrentNode, Token, TokenLen, &FoundChildOffset);

        if (!FoundChild)
        {
            return STATUS_OBJECT_NAME_NOT_FOUND;
        }

        if (FoundChild->Flags & KEY_DIR_SYMLINK)
        {
            ANSI_STRING SymValueName;
            RtlInitAnsiString(&SymValueName, "SymbolicLinkValue");

            PKEY_FILE_NODE LinkValue = VkpFindValueNode(Hive, FoundChild, &SymValueName, NULL);
            if (!LinkValue || LinkValue->Type != FILE_KEY_LINK)
            {
                return STATUS_OBJECT_NAME_INVALID;
            }

            PCHAR TargetPath = NULL;
            if ((LinkValue->Flags & KEY_FILE_INLINE) || LinkValue->DataLength <= sizeof(ULONG))
            {
                TargetPath = (PCHAR)&LinkValue->DataPOffset;
            }
            else
            {
                PUCHAR CellPtr = (PUCHAR)VkpGetCellPointer(Hive, LinkValue->DataPOffset);
                if (!CellPtr)
                {
                    return STATUS_OBJECT_NAME_INVALID;
                }
                TargetPath = (PCHAR)(CellPtr + sizeof(LONG));
            }

            ULONG TargetLen = (ULONG)RtlRawStringLength(TargetPath);

            // Karena NextToken memegang token persis setelah token ini, 
            // kita gabungkan TargetPath dengan NextToken dan sisa SavePtr bila ada.
            ULONG RemainderLen = 0;
            CHAR RemainderBuf[256];
            RtlZeroMemory(RemainderBuf, sizeof(RemainderBuf));

            if (NextToken != NULL)
            {
                ULONG NextLen = (ULONG)RtlRawStringLength(NextToken);
                RtlCopyMemory(RemainderBuf, NextToken, NextLen);
                RemainderLen = NextLen;

                if (SavePtr && *SavePtr)
                {
                    RemainderBuf[RemainderLen++] = '/';
                    ULONG SaveLen = (ULONG)RtlRawStringLength(SavePtr);
                    RtlCopyMemory(RemainderBuf + RemainderLen, SavePtr, SaveLen);
                    RemainderLen += SaveLen;
                }
            }

            ULONG TotalLen = TargetLen + (RemainderLen > 0 ? 1 + RemainderLen : 0);
            if (TotalLen >= sizeof(LookupContext->ReparseBuffer))
            {
                return STATUS_NAME_TOO_LONG;
            }

            ULONG Pos = 0;
            RtlCopyMemory(LookupContext->ReparseBuffer, TargetPath, TargetLen);
            Pos = TargetLen;

            if (RemainderLen > 0)
            {
                LookupContext->ReparseBuffer[Pos++] = '/';
                RtlCopyMemory(LookupContext->ReparseBuffer + Pos, RemainderBuf, RemainderLen);
                Pos += RemainderLen;
            }
            LookupContext->ReparseBuffer[Pos] = '\0';

            RtlInitAnsiString(&LookupContext->RemainingName, LookupContext->ReparseBuffer);

            return STATUS_REPARSE;
        }

        CurrentNode = FoundChild;
        Token = NextToken; // <--- FIX: Cukup assign NextToken, JANGAN panggil VkpGetNextToken lagi!
    }

    // Make new node
    PVK_KEY_OBJECT NewKeyObject = NULL;
    OBJECT_ATTRIBUTES ObjAttr;
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));

    VEASTATUS Status = ObCreateObject(
        KernelMode,
        LookupContext->ExpectedType ? LookupContext->ExpectedType : VkKeyObjectType,
        &ObjAttr,
        KernelMode,
        NULL,
        sizeof(VK_KEY_OBJECT),
        0,
        0,
        (PVOID)&NewKeyObject
    );

    if (!VEA_SUCCESS(Status)) {
        return Status;
    }

    // Set our new data
    RtlZeroMemory(NewKeyObject, sizeof(VK_KEY_OBJECT));
    NewKeyObject->HiveBase    = Hive;
    NewKeyObject->KeyNode     = FoundChild;
    NewKeyObject->KeyOffset   = FoundChildOffset;

    Status = VkpInitializeKeyObjectPath(NewKeyObject);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(NewKeyObject);
        return Status;
    }

    RtlZeroMemory(&LookupContext->RemainingName, sizeof(ANSI_STRING));

    *ResolvedObject = NewKeyObject;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpQueryValueKey(
    IN PVK_KEY_OBJECT KeyObject,
    IN PANSI_STRING ValueName,
    OUT PULONG Type,
    OUT PVOID Data,
    IN ULONG DataSize,
    OUT PULONG ResultLength
)
{
    // Basic checking
    if (!KeyObject || !KeyObject->HiveBase || !ValueName)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PVK_HIVE Hive = KeyObject->HiveBase;
    PKEY_DIRECTORY_NODE KeyDirNode = (PKEY_DIRECTORY_NODE)KeyObject->KeyNode;

    if (!KeyDirNode || KeyDirNode->Signature != KEY_DIR_SIG)
    {
        KdPrintf("[Vk] ERROR | Invalid Directory Node!\n");
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    // Use oour helper
    PKEY_FILE_NODE FileNode = VkpFindValueNode(Hive, KeyDirNode, ValueName, NULL);

    if (!FileNode)
    {
        // Value tidak ditemukan
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    // Metadata filling
    if (Type != NULL)
        *Type = FileNode->Type;
    
    if (ResultLength != NULL)
        *ResultLength = FileNode->DataLength;

    // Resolve Data Payload Pointer
    PVOID ValueData = NULL;

    if (FileNode->DataLength <= sizeof(ULONG))
    {
        // Inline Data 
        ValueData = &FileNode->DataPOffset;
    }
    else
    {
        // Out-of-line Data (Cell Offset)
        PUCHAR CellPtr = (PUCHAR)VkpGetCellPointer(Hive, FileNode->DataPOffset);
        if (CellPtr != NULL)
        {
            ValueData = (PVOID)(CellPtr + sizeof(LONG));
        }
    }

    if (!ValueData)
    {
        KdPrintf("[Vk] ERROR | Invalid DataPOffset 0x%X\n", FileNode->DataPOffset);
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    // Safe Buffer Copying
    ULONG BytesToCopy = FileNode->DataLength;
    BOOLEAN IsCallerBufferTooSmall = FALSE;

    if (DataSize < FileNode->DataLength)
    {
        BytesToCopy = DataSize;
        IsCallerBufferTooSmall = TRUE;
    }

    if (Data != NULL && BytesToCopy > 0)
    {
        RtlCopyMemory(Data, ValueData, BytesToCopy);
    }

    if (IsCallerBufferTooSmall)
    {
        return STATUS_BUFFER_TOO_SMALL;
    }

    return STATUS_SUCCESS;
}

//
// Last TODO for nextday
//
// 1. Do volatile checking
// 2. VOLATILE
// 3. Create VeaCreateKey, and it's dispo. 
//    are these volatile or stable KEY
PVOID
VEAPI
VkpGetCellPointer(
    PVK_HIVE Hive,
    ULONG CellOffset
)
{
    if (!Hive || CellOffset == 0)
        return NULL;

    ULONG RawOffset = VkGetRawOffset(CellOffset);

    // Buka dari Volatile Pool
    if (VkIsVolatileOffset(CellOffset))
    {
        ULONG BinIndex    = RawOffset / VK_BIN_SIZE; 
        ULONG LocalOffset = RawOffset & VK_VOLATILE_BIN_MASK; 

        if (BinIndex >= Hive->VolatileBinCount || !Hive->VolatileBins[BinIndex])
        {
            KdPrintf("[Vk] ERROR | Invalid Volatile Bin Index: %u\n", BinIndex);
            return NULL;
        }

        return (PVOID)((PUCHAR)Hive->VolatileBins[BinIndex] + LocalOffset);
    }

    for(ULONG i = 0; i < Hive->StableBinCount; i++)
    {
        PVK_STABLE_BIN Bin = &Hive->StableBins[i];

        if (RawOffset >= Bin->BinBaseOffset &&
            RawOffset <  Bin->BinBaseOffset + Bin->BinSize)
        {
            ULONG LocalOffset = RawOffset - Bin->BinBaseOffset;
            return (PVOID)((PUCHAR)Bin->BinBase + LocalOffset);
        }
    }

    KdPrintf("[Vk] ERROR | Stable Offset 0x%X not found in any BIN\n", RawOffset);
    return NULL;
}

//
// For allocating Volatile Cell
//
PVOID
VEAPI
VkpAllocateVolatileCell(
    IN PVK_HIVE Hive,
    IN ULONG Size,
    OUT PULONG RawVolatileOffset
)
{
    if (!Hive || Size == 0 || !RawVolatileOffset)
    {
        return NULL;
    }

    // Align them so cpu happy :). 4 is best option
    ULONG AllignedSize = VK_ALIGN_UP(Size, 4); 

    // Condition:
    // 1. No Volatile Bin
    // 2. CurrentBinFreeOffset is nearly full
    if(Hive->VolatileBinCount == 0 ||
       (Hive->CurrentBinFreeOffset + AllignedSize) > VK_BIN_SIZE)
    {
        VEASTATUS Status;
        
        // Allocate new Volatile Cell
        Status = HvAllocateVolatileCell(Hive);
        if(!VEA_SUCCESS(Status))
        {
            return NULL;
        }
    }

    // Get active bin information now
    ULONG ActiveBinIndex = Hive->VolatileBinCount - 1;
    PUCHAR BinBase = (PUCHAR)Hive->VolatileBins[ActiveBinIndex];
    
    *RawVolatileOffset = (ActiveBinIndex * VK_BIN_SIZE) + Hive->CurrentBinFreeOffset;

    PVOID AllocatedCell = (PVOID)(BinBase + Hive->CurrentBinFreeOffset);
    Hive->CurrentBinFreeOffset += AllignedSize;

    return AllocatedCell;
}

//
// Routine to attach Volatile Key
//
VEASTATUS
VEAPI
VkpAttachVolatileSubkey(
    IN PVK_HIVE Hive,
    IN ULONG ParentOffset,
    IN PANSI_STRING SubkeyName,
    OUT PULONG CreatedSubkeyOffset
)
{
    // Basic validation
    if (!Hive || !SubkeyName || !SubkeyName->Buffer || SubkeyName->Length == 0 || !CreatedSubkeyOffset)
    {
        return STATUS_INVALID_PARAMETER;
    }

    // Get Parent Node
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    // Cek Duplication
    ULONG ExistingOffset = 0;
    PKEY_DIRECTORY_NODE ExistingNode = VkpFindSubkey(
        Hive, 
        ParentNode, 
        SubkeyName->Buffer, 
        SubkeyName->Length, 
        &ExistingOffset
    );

    if (ExistingNode != NULL)
    {
        // Subkey dengan nama ini sudah ada!
        *CreatedSubkeyOffset = ExistingOffset;
        return STATUS_OBJECT_NAME_COLLISION; 
    }

    // Calculate size for this cell
    USHORT NameLen = SubkeyName->Length;
    ULONG  NodeSize = sizeof(KEY_DIRECTORY_NODE) + NameLen;

    ULONG RawVolatileOffset = 0;
    PKEY_DIRECTORY_NODE NewVolatileNode = (PKEY_DIRECTORY_NODE)VkpAllocateVolatileCell(
        Hive, 
        NodeSize, 
        &RawVolatileOffset
    );
    
    if (!NewVolatileNode)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // Make Volatile Key Offset (Bit 0x80000000 SET)
    ULONG VolatileCellOffset = VkMakeVolatileOffset(RawVolatileOffset);

    // Fill Metadata
    RtlZeroMemory(NewVolatileNode, NodeSize);
    NewVolatileNode->CellSize           = -(LONG)NodeSize; // Negative = Used
    NewVolatileNode->Signature          = KEY_DIR_SIG;     // 'DN'
    NewVolatileNode->Flags              = KEY_DIR_VOLATILE;
    NewVolatileNode->ParentOffset       = ParentOffset;  
    NewVolatileNode->FirstSubKeyOffset  = 0;
    NewVolatileNode->NextSiblingOffset  = 0;
    NewVolatileNode->FirstValueOffset   = 0;
    NewVolatileNode->SubKeyCount        = 0;
    NewVolatileNode->NameLength         = NameLen;
    RtlCopyMemory(NewVolatileNode->Name, SubkeyName->Buffer, NameLen);

    // Link
    if (ParentNode->FirstSubKeyOffset == 0)
    {
        // Fast path: Parent doesn't have KEY_DN
        ParentNode->FirstSubKeyOffset = VolatileCellOffset;
    }
    else
    {
        // Slow path: Unfortunately, parent has KEY_DN attached
        // with another
        ULONG CurrSiblingOff = ParentNode->FirstSubKeyOffset;

        while (CurrSiblingOff != 0)
        {
            PKEY_DIRECTORY_NODE CurrSibling = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, CurrSiblingOff);

            if (!CurrSibling || CurrSibling->Signature != KEY_DIR_SIG)
            {
                // Sibling chain corrupted
                return STATUS_OBJECT_TYPE_MISMATCH;
            }

            if (CurrSibling->NextSiblingOffset == 0)
            {
                CurrSibling->NextSiblingOffset = VolatileCellOffset;
                break;
            }

            CurrSiblingOff = CurrSibling->NextSiblingOffset;
        }
    }

    // Update Parent Metadata
    ParentNode->SubKeyCount++;

    // Mark dirty the ParentOffset. go take a bath
    VkpMarkCellDirty(Hive, ParentOffset);

    *CreatedSubkeyOffset = VolatileCellOffset;
    return STATUS_SUCCESS;
}

//
// Routine to create new KEY and attach it ANYWHERE
//
VEASTATUS
VEAPI
VkpAttachVolatileKey(
    IN PVK_HIVE Hive,
    IN ULONG ParentOffset,
    IN PANSI_STRING ValueName,
    IN ULONG Type,
    IN PVOID Data,
    IN ULONG DataSize,
    OUT PULONG CreatedValueOffset
)
{
    // Condition
    // 1. No Hive
    // 2. No ValueName or ValueName invalid
    // 3. No CreateValueOffset
    if (!Hive || 
        !ValueName || 
        !ValueName->Buffer || 
        ValueName->Length == 0 || 
        !CreatedValueOffset)
    {
        return STATUS_INVALID_PARAMETER;
    }

    // Take our Parent Directory
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    // Check duplication
    PKEY_FILE_NODE ExistingValue = VkpFindValueNode(Hive, ParentNode, ValueName, NULL);
    if(ExistingValue)
    {
        return STATUS_OBJECT_NAME_COLLISION;
    }

    // Check wether the data should be inlined or external
    ULONG DataPOffset = 0;

    if (DataSize <= sizeof(ULONG))
    {
        if (Data != NULL && DataSize > 0)
        {
            RtlCopyMemory(&DataPOffset, Data, DataSize);
        }
    }
    else
    {
        // SlowPath haha
        if (Data == NULL)
        {
            return STATUS_INVALID_PARAMETER;
        }

        ULONG RawDataOff = 0;
        ULONG CellAllocSize = DataSize + sizeof(LONG);
        PVOID DataCell = VkpAllocateVolatileCell(Hive, CellAllocSize, &RawDataOff);
        if (!DataCell)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        // Copy out Payload instantly
        *(PLONG)DataCell = -(LONG)CellAllocSize;
        RtlCopyMemory((PUCHAR)DataCell + sizeof(LONG), Data, DataSize);

        DataPOffset = VkMakeVolatileOffset(RawDataOff);
    }

    // Allocate Volatile Cell for our KEY_FN
    USHORT NameLen = ValueName->Length;
    ULONG  NodeSize = sizeof(KEY_FILE_NODE) + NameLen;
    ULONG RawNodeOff = 0;
    PKEY_FILE_NODE NewFileNode = (PKEY_FILE_NODE)VkpAllocateVolatileCell(
        Hive, 
        NodeSize, 
        &RawNodeOff
    );

    if (!NewFileNode)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // Fill out KEY_FN metadata
    ULONG VolatileValueOffset = VkMakeVolatileOffset(RawNodeOff);

    RtlZeroMemory(NewFileNode, NodeSize);
    NewFileNode->CellSize        = -(LONG)NodeSize; // Negatif = Cell Terpakai
    NewFileNode->Signature       = KEY_FILE_SIG;    // 'FN' (0x4E46)
    NewFileNode->NextValueOffset = 0;
    NewFileNode->NameLength      = NameLen;
    NewFileNode->DataPOffset     = DataPOffset;     // Nunjuk ke Inline Data atau Cell Volatile Payload
    NewFileNode->DataLength      = DataSize;
    NewFileNode->Type            = Type;            // REG_SZ, REG_DWORD, REG_BINARY, dll.
    NewFileNode->Flags = KEY_FILE_VOLATILE | ((DataSize <= sizeof(ULONG)) ? KEY_FILE_INLINE : 0);
    RtlCopyMemory(NewFileNode->Name, ValueName->Buffer, NameLen);

    // Link the key
    if (ParentNode->FirstValueOffset == 0)
    {
        // Fast Path
        ParentNode->FirstValueOffset = VolatileValueOffset;
    }
    else
    {
        // Slow Path
        ULONG CurrValOff = ParentNode->FirstValueOffset;
        while (CurrValOff != 0)
        {
            PKEY_FILE_NODE CurrVal = (PKEY_FILE_NODE)VkpGetCellPointer(Hive, CurrValOff);

            if (!CurrVal || CurrVal->Signature != KEY_FILE_SIG)
            {
                // Structural corruption check
                return STATUS_OBJECT_TYPE_MISMATCH;
            }

            if (CurrVal->NextValueOffset == 0)
            {
                CurrVal->NextValueOffset = VolatileValueOffset;
                break;
            }

            CurrValOff = CurrVal->NextValueOffset;
        }
    }

    // Parent is dirty and need to take a bath
    VkpMarkCellDirty(Hive, ParentOffset);

    *CreatedValueOffset = VolatileValueOffset;
    return STATUS_SUCCESS;
}

PVOID
VEAPI
VkpAllocateStableCell(
    IN PVK_HIVE Hive,
    IN ULONG Size,
    OUT PULONG OutStableOffset
)
{
    if (!Hive || Size == 0 || !OutStableOffset)
    {
        return NULL;
    }

    // Align it so CPU happy :)
    ULONG AlignedSize = VK_ALIGN_UP(Size, 4);

    // Condition:
    // 1. Hive Free Offset is zero
    // 2. Hive Free Offset + this AlignedSize more than Hive Length
    if (Hive->FreeOffset == 0 || (Hive->FreeOffset + AlignedSize) > Hive->Length)
    {
        HvAllocateStableCell(Hive);
    }

    // Lets update our free offset. Take data allocatedoffset
    // and allocatedcell
    ULONG AllocatedOffset = Hive->FreeOffset;
    PVOID AllocatedCell = VkpGetCellPointer(Hive, AllocatedOffset);
    if (!AllocatedCell)
        return NULL;

    Hive->FreeOffset += AlignedSize;
    VkpMarkCellDirty(Hive, AllocatedOffset);

    // Return our new AllocateCell
    *OutStableOffset = AllocatedOffset; 
    return AllocatedCell;
}

VEASTATUS
VEAPI
VkpAttachStableSubkey(
    IN PVK_HIVE Hive,
    IN ULONG ParentOffset,
    IN PANSI_STRING SubkeyName,
    OUT PULONG CreatedSubkeyOffset
)
{
    // Condition
    // 1. No Hive
    // 2. No ValueName or ValueName invalid
    // 3. No CreateValueOffset
    if (!Hive || !SubkeyName || !SubkeyName->Buffer || SubkeyName->Length == 0 || !CreatedSubkeyOffset)
    {
        return STATUS_INVALID_PARAMETER;
    }

    // Get parent node and cek duplication, return if there is a duplication
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    ULONG ExistingOffset = 0;
    PKEY_DIRECTORY_NODE ExistingNode = VkpFindSubkey(
        Hive, 
        ParentNode, 
        SubkeyName->Buffer, 
        SubkeyName->Length, 
        &ExistingOffset
    );

    if (ExistingNode != NULL)
    {
        *CreatedSubkeyOffset = ExistingOffset;
        return STATUS_OBJECT_NAME_COLLISION; 
    }

    // Calculate size for allocating stable cell
    USHORT NameLen = SubkeyName->Length;
    ULONG  NodeSize = sizeof(KEY_DIRECTORY_NODE) + NameLen;

    ULONG StableCellOffset = 0;
    PKEY_DIRECTORY_NODE NewStableNode = (PKEY_DIRECTORY_NODE)VkpAllocateStableCell(
        Hive, 
        NodeSize, 
        &StableCellOffset
    );

    if (!NewStableNode)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_TYPE_MISMATCH; // seharusnya gak mungkin, tapi jaga-jaga
    }

    // Fill our metadata
    RtlZeroMemory(NewStableNode, NodeSize);
    NewStableNode->CellSize           = -(LONG)NodeSize; // Negative = Used
    NewStableNode->Signature          = KEY_DIR_SIG;     // 'DN'
    NewStableNode->Flags              = 0;               // 0 = Stable Key
    NewStableNode->ParentOffset       = ParentOffset;  
    NewStableNode->FirstSubKeyOffset  = 0;
    NewStableNode->NextSiblingOffset  = 0;
    NewStableNode->FirstValueOffset   = 0;
    NewStableNode->SubKeyCount        = 0;
    NewStableNode->NameLength         = NameLen;
    RtlCopyMemory(NewStableNode->Name, SubkeyName->Buffer, NameLen);

    // Link our Subkey to annother Subkey
    if (ParentNode->FirstSubKeyOffset == 0)
    {
        // Fast path
        ParentNode->FirstSubKeyOffset = StableCellOffset;
    }
    else
    {
        // Slow path
        ULONG CurrSiblingOff = ParentNode->FirstSubKeyOffset;

        while (CurrSiblingOff != 0)
        {
            PKEY_DIRECTORY_NODE CurrSibling = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, CurrSiblingOff);

            if (!CurrSibling || CurrSibling->Signature != KEY_DIR_SIG)
            {
                return STATUS_OBJECT_TYPE_MISMATCH;
            }

            if (CurrSibling->NextSiblingOffset == 0)
            {
                CurrSibling->NextSiblingOffset = StableCellOffset;
                
                // Tandai Sibling Terakhir ini Dirty karena NextSiblingOffset-nya diubah!
                VkpMarkCellDirty(Hive, CurrSiblingOff);
                break;
            }

            CurrSiblingOff = CurrSibling->NextSiblingOffset;
        }
    }

    // Update SubKey Count
    ParentNode->SubKeyCount++;
    VkpMarkCellDirty(Hive, ParentOffset);

    *CreatedSubkeyOffset = StableCellOffset;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpAttachStableValueKey(
    IN PVK_HIVE Hive,
    IN ULONG ParentOffset,
    IN PANSI_STRING ValueName,
    IN ULONG Type,
    IN PVOID Data,
    IN ULONG DataSize,
    OUT PULONG CreatedValueOffset
)
{
    if (!Hive || !ValueName || !ValueName->Buffer || ValueName->Length == 0 || !CreatedValueOffset)
    {
        return STATUS_INVALID_PARAMETER;
    }

    // 1. Get Parent Node
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }

    // 2. CEK DUPLIKASI VALUE
    PKEY_FILE_NODE ExistingValue = VkpFindValueNode(Hive, ParentNode, ValueName, NULL);
    if (ExistingValue != NULL)
    {
        return STATUS_OBJECT_NAME_COLLISION;
    }

    // 3. ATUR PAYLOAD DATA (INLINE VS OUT-OF-LINE STABLE CELL)
    ULONG DataPOffset = 0;

    if (DataSize <= sizeof(ULONG))
    {
        // Inline Data: Copy langsung ke field DataPOffset
        if (Data != NULL && DataSize > 0)
        {
            RtlCopyMemory(&DataPOffset, Data, DataSize);
        }
    }
    else
    {
        // Out-of-line Data: Alokasi Cell Stable khusus untuk Payload Data
        if (Data == NULL)
        {
            return STATUS_INVALID_PARAMETER;
        }

        ULONG CellAllocSize = DataSize + sizeof(LONG);
        PVOID DataCell = VkpAllocateStableCell(Hive, CellAllocSize, &DataPOffset);
        if (!DataCell)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        *(PLONG)DataCell = -(LONG)CellAllocSize;
        RtlCopyMemory((PUCHAR)DataCell + sizeof(LONG), Data, DataSize);
    }

    // 4. ALOKASI STABLE CELL UNTUK KEY_FILE_NODE ('FN')
    USHORT NameLen = ValueName->Length;
    ULONG  NodeSize = sizeof(KEY_FILE_NODE) + NameLen;

    ULONG StableValueOffset = 0;
    PKEY_FILE_NODE NewFileNode = (PKEY_FILE_NODE)VkpAllocateStableCell(
        Hive, 
        NodeSize, 
        &StableValueOffset
    );

    if (!NewFileNode)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // Refresh pointer
    ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, ParentOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_TYPE_MISMATCH; // seharusnya gak mungkin, tapi jaga-jaga
    }

    // 5. ISI METADATA KEY_FILE_NODE
    RtlZeroMemory(NewFileNode, NodeSize);
    NewFileNode->CellSize        = -(LONG)NodeSize; // Negatif = Used Cell
    NewFileNode->Signature       = KEY_FILE_SIG;    // 'FN'
    NewFileNode->NextValueOffset = 0;
    NewFileNode->NameLength      = NameLen;
    NewFileNode->DataPOffset     = DataPOffset;     // Raw Stable Offset atau Inline Bytes
    NewFileNode->DataLength      = DataSize;
    NewFileNode->Type            = Type;
    NewFileNode->Flags           = 0;               // 0 = Stable File Node
    RtlCopyMemory(NewFileNode->Name, ValueName->Buffer, NameLen);

    // 6. TAUTKAN KE LINKED LIST PARENT
    if (ParentNode->FirstValueOffset == 0)
    {
        // Fast Path
        ParentNode->FirstValueOffset = StableValueOffset;
    }
    else
    {
        // Slow Path: Iterasi sampai Value Sibling paling ujung
        ULONG CurrValOff = ParentNode->FirstValueOffset;

        while (CurrValOff != 0)
        {
            PKEY_FILE_NODE CurrVal = (PKEY_FILE_NODE)VkpGetCellPointer(Hive, CurrValOff);

            if (!CurrVal || CurrVal->Signature != KEY_FILE_SIG)
            {
                return STATUS_OBJECT_TYPE_MISMATCH;
            }

            if (CurrVal->NextValueOffset == 0)
            {
                CurrVal->NextValueOffset = StableValueOffset;

                // Mark Sibling Lama Dirty
                VkpMarkCellDirty(Hive, CurrValOff);
                break;
            }

            CurrValOff = CurrVal->NextValueOffset;
        }
    }

    // Mark Parent Dirty
    VkpMarkCellDirty(Hive, ParentOffset);

    *CreatedValueOffset = StableValueOffset;
    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VkpEnumerateKey(
    IN PVK_KEY_OBJECT KeyObject,
    IN ULONG Index,
    OUT PCHAR SubKeyName,
    IN ULONG SubKeyNameSize,
    OUT PULONG ResultNameLength,
    OUT PULONG SubKeyCount OPTIONAL,
    OUT PULONG Flags OPTIONAL
)
{
    if (!KeyObject || !KeyObject->HiveBase || !ResultNameLength)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PVK_HIVE Hive = KeyObject->HiveBase;
    PKEY_DIRECTORY_NODE ParentNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, KeyObject->KeyOffset);
    if (!ParentNode || ParentNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    KeyObject->KeyNode = ParentNode;

    if (Index >= ParentNode->SubKeyCount)
    {
        return STATUS_NO_MORE_ENTRIES;
    }

    ULONG CurrentIndex = 0;
    ULONG CurrOffset   = ParentNode->FirstSubKeyOffset;

    while (CurrOffset != 0)
    {
        PKEY_DIRECTORY_NODE ChildNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, CurrOffset);
        if (!ChildNode || ChildNode->Signature != KEY_DIR_SIG)
        {
            return STATUS_OBJECT_TYPE_MISMATCH;
        }

        if (CurrentIndex == Index)
        {
            *ResultNameLength = ChildNode->NameLength;
            if (SubKeyCount) *SubKeyCount = ChildNode->SubKeyCount;
            if (Flags)       *Flags       = ChildNode->Flags;

            /* Butuh ruang untuk karakter nama + null-terminator '\0' */
            if (!SubKeyName || SubKeyNameSize < (ULONG)ChildNode->NameLength + 1)
            {
                return STATUS_BUFFER_TOO_SMALL;
            }

            RtlCopyMemory(SubKeyName, ChildNode->Name, ChildNode->NameLength);
            SubKeyName[ChildNode->NameLength] = '\0';
            return STATUS_SUCCESS;
        }

        CurrOffset = ChildNode->NextSiblingOffset;
        CurrentIndex++;
    }

    return STATUS_NO_MORE_ENTRIES;
}

VEASTATUS
VEAPI
VkpEnumerateValueKey(
    IN PVK_KEY_OBJECT KeyObject,
    IN ULONG Index,
    OUT PCHAR ValueName,
    IN ULONG ValueNameSize,
    OUT PULONG ResultNameLength,
    OUT PULONG Type OPTIONAL,
    OUT PVOID Data OPTIONAL,
    IN ULONG DataSize,
    OUT PULONG ResultDataLength OPTIONAL
)
{
    if (!KeyObject || !KeyObject->HiveBase || !ResultNameLength)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PVK_HIVE Hive = KeyObject->HiveBase;
    PKEY_DIRECTORY_NODE DirNode = (PKEY_DIRECTORY_NODE)VkpGetCellPointer(Hive, KeyObject->KeyOffset);
    if (!DirNode || DirNode->Signature != KEY_DIR_SIG)
    {
        return STATUS_OBJECT_TYPE_MISMATCH;
    }

    KeyObject->KeyNode = DirNode;

    ULONG CurrentIndex = 0;
    ULONG CurrValOff   = DirNode->FirstValueOffset;

    while (CurrValOff != 0)
    {
        PKEY_FILE_NODE FileNode = (PKEY_FILE_NODE)VkpGetCellPointer(Hive, CurrValOff);
        if (!FileNode || FileNode->Signature != KEY_FILE_SIG)
        {
            return STATUS_OBJECT_TYPE_MISMATCH;
        }

        if (CurrentIndex == Index)
        {
            *ResultNameLength = FileNode->NameLength;
            if (Type)             *Type             = FileNode->Type;
            if (ResultDataLength) *ResultDataLength = FileNode->DataLength;

            /* 1. Validasi & salin nama value (+ '\0') */
            if (!ValueName || ValueNameSize < (ULONG)FileNode->NameLength + 1)
            {
                return STATUS_BUFFER_TOO_SMALL;
            }

            RtlCopyMemory(ValueName, FileNode->Name, FileNode->NameLength);
            ValueName[FileNode->NameLength] = '\0';

            /* 2. Jika data kosong (0 byte), langsung sukses */
            if (FileNode->DataLength == 0)
            {
                return STATUS_SUCCESS;
            }

            /* 3. Validasi ukuran buffer data */
            if (!Data || DataSize < FileNode->DataLength)
            {
                return STATUS_BUFFER_TOO_SMALL;
            }

            /* 4. Resolve pointer payload (Inline vs Out-of-line Cell) */
            PVOID ValueData = NULL;
            if ((FileNode->Flags & KEY_FILE_INLINE) || FileNode->DataLength <= sizeof(ULONG))
            {
                ValueData = &FileNode->DataPOffset;
            }
            else
            {
                PUCHAR CellPtr = (PUCHAR)VkpGetCellPointer(Hive, FileNode->DataPOffset);
                if (!CellPtr)
                {
                    return STATUS_OBJECT_TYPE_MISMATCH;
                }
                ValueData = (PVOID)(CellPtr + sizeof(LONG));
            }

            RtlCopyMemory(Data, ValueData, FileNode->DataLength);
            return STATUS_SUCCESS;
        }

        CurrValOff = FileNode->NextValueOffset;
        CurrentIndex++;
    }

    return STATUS_NO_MORE_ENTRIES;
}

/* EOF */