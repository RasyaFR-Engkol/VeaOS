/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : handle.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Handle of VEAPI
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 02-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file handle.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

PVEAPI_HANDLE_ENTRY gHandleTable = NULL;
USHORT gFreeListHead = VEAPI_INVALID_HANDLE_INDEX;
ULONG gActiveHandles = 0;
KSPIN_LOCK gHandleTableLock;
BOOLEAN gHandleTableInit = FALSE;

#define VP_POOL_ALLOC(_size) UlAllocatePoolWithTag(NonPagedPool, _size, 'VPPP')
#define VP_POOL_FREE(p) UlFreePool(p)

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
VpHandleTableInitialize(VOID)
{
    if (gHandleTableInit)
    {
        return STATUS_SUCCESS;
    }

    SIZE_T TableBytes = sizeof(VEAPI_HANDLE_ENTRY) * VEAPI_MAX_HANDLES;
    gHandleTable = (PVEAPI_HANDLE_ENTRY)VP_POOL_ALLOC(TableBytes);
    if (!gHandleTable)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(gHandleTable, TableBytes);
    KsInitializeSpinlock(&gHandleTableLock);

    for (ULONG i = 1; i < (VEAPI_MAX_HANDLES - 1); i++)
    {
        gHandleTable[i].Unique   = 1;
        gHandleTable[i].NextFree = i + 1;
    }

    gHandleTable[VEAPI_MAX_HANDLES - 1].Unique   = 1;
    gHandleTable[VEAPI_MAX_HANDLES - 1].NextFree = VEAPI_INVALID_HANDLE_INDEX;

    gFreeListHead    = 1;
    gActiveHandles   = 0;
    gHandleTableInit = TRUE;

    return STATUS_SUCCESS;
}

HANDLE
VEAPI
VpCreateHandle(
    IN PVOID Object,
    IN VEA_HANDLE_TYPE Type,
    IN UCHAR EntryFlags
)
{
    KIRQL OldIrql;
    USHORT Index;
    PVEAPI_HANDLE_ENTRY Entry;
    BOOLEAN IsStock = ((EntryFlags & VEA_HENTRY_STOCK) != 0);

    if (!gHandleTableInit || !Object || Type <= VEA_TYPE_FREE || Type >= VEA_TYPE_MAX)
    {
        return NULL;
    }

    KsAcquireSpinLock(&gHandleTableLock, &OldIrql);

    Index = gFreeListHead;
    if (Index == VEAPI_INVALID_HANDLE_INDEX)
    {
        KsReleaseSpinLock(&gHandleTableLock, OldIrql);
        DPRINT("[VEAPI/HDL] Handle table is full (Max=%u)\n", VEAPI_MAX_HANDLES);
        return NULL;
    }

    Entry         = &gHandleTable[Index];
    gFreeListHead = Entry->NextFree;

    Entry->Object       = Object;
    Entry->OwnerProcess = IsStock ? NULL : (PEPROCESS)PtGetCurrentProcess();
    Entry->Type         = (UCHAR)Type;
    Entry->Flags        = EntryFlags | VEA_HENTRY_IN_USE;
    Entry->NextFree     = VEAPI_INVALID_HANDLE_INDEX;
    Entry->LockCount    = 0;

    if (Entry->Unique == 0)
    {
        Entry->Unique = 1;
    }

    gActiveHandles++;
    HANDLE Result = VEA_MAKE_HANDLE(Index, Type, IsStock, Entry->Unique);

    KsReleaseSpinLock(&gHandleTableLock, OldIrql);
    return Result;
}

PVOID
VEAPI
VpLookupHandle(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE ExpectedType,
    IN BOOLEAN         EnforceOwner
)
{
    ULONG_PTR Raw = (ULONG_PTR)hObj;

    /* Tolak NULL atau pointer 64-bit mentah */
    if (!gHandleTableInit || Raw == 0)
    {
        return NULL;
    }

    ULONG Index          = VEA_HANDLE_INDEX(hObj);
    VEA_HANDLE_TYPE Type  = VEA_HANDLE_TYPE_OF(hObj);
    UCHAR Unique          = VEA_HANDLE_UNIQUE(hObj);

    if (Index == VEAPI_INVALID_HANDLE_INDEX || Index >= VEAPI_MAX_HANDLES)
    {
        return NULL;
    }

    if (ExpectedType != VEA_TYPE_FREE && Type != ExpectedType)
    {
        return NULL;
    }

    KIRQL OldIrql;
    PVOID Object = NULL;

    KsAcquireSpinLock(&gHandleTableLock, &OldIrql);

    PVEAPI_HANDLE_ENTRY Entry = &gHandleTable[Index];
    if ((Entry->Flags & VEA_HENTRY_IN_USE) &&
        !(Entry->Flags & VEA_HENTRY_DESTROYING) &&
        Entry->Type == (UCHAR)Type &&
        Entry->Unique == Unique &&
        Entry->Object != NULL)
    {
        BOOLEAN IsPublicOrStock = ((Entry->Flags & (VEA_HENTRY_STOCK | VEA_HENTRY_PUBLIC)) != 0);

        if (!EnforceOwner || IsPublicOrStock ||
            Entry->OwnerProcess == (PEPROCESS)PtGetCurrentProcess())
        {
            Object = Entry->Object;
        }
    }

    KsReleaseSpinLock(&gHandleTableLock, OldIrql);
    return Object;
}

BOOLEAN
VEAPI
VpDestroyHandle(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE ExpectedType,
    IN BOOLEAN         EnforceOwner
)
{
    ULONG_PTR Raw = (ULONG_PTR)hObj;

    if (!gHandleTableInit || Raw == 0)
    {
        return FALSE;
    }

    USHORT Index          = VEA_HANDLE_INDEX(hObj);
    VEA_HANDLE_TYPE Type  = VEA_HANDLE_TYPE_OF(hObj);
    UCHAR Unique          = VEA_HANDLE_UNIQUE(hObj);

    if (Index == VEAPI_INVALID_HANDLE_INDEX || Index >= VEAPI_MAX_HANDLES)
    {
        return FALSE;
    }

    if (ExpectedType != VEA_TYPE_FREE && Type != ExpectedType)
    {
        return FALSE;
    }

    KIRQL OldIrql;
    BOOLEAN Destroyed = FALSE;

    KsAcquireSpinLock(&gHandleTableLock, &OldIrql);

    PVEAPI_HANDLE_ENTRY Entry = &gHandleTable[Index];
    if ((Entry->Flags & VEA_HENTRY_IN_USE) &&
        Entry->Type == (UCHAR)Type &&
        Entry->Unique == Unique)
    {
        /* Stock object (WHITE_BRUSH, BLACK_PEN, dll) tidak boleh dihapus */
        if (Entry->Flags & VEA_HENTRY_STOCK)
        {
            KsReleaseSpinLock(&gHandleTableLock, OldIrql);
            return FALSE;
        }

        if (EnforceOwner && Entry->OwnerProcess != (PEPROCESS)PtGetCurrentProcess())
        {
            KsReleaseSpinLock(&gHandleTableLock, OldIrql);
            return FALSE;
        }

        Entry->Object       = NULL;
        Entry->OwnerProcess = NULL;
        Entry->Type         = VEA_TYPE_FREE;
        Entry->Flags        = 0;

        /* Naikkan generation counter agar handle lama langsung basi (anti-UAF) */
        Entry->Unique++;
        if (Entry->Unique == 0)
        {
            Entry->Unique = 1;
        }

        /* Kembalikan slot ke kepala free-list */
        Entry->NextFree = gFreeListHead;
        gFreeListHead   = Index;

        if (gActiveHandles > 0)
        {
            gActiveHandles--;
        }
        Destroyed = TRUE;
    }

    KsReleaseSpinLock(&gHandleTableLock, OldIrql);
    return Destroyed;
}

VOID
VEAPI
VpDestroyProcessHandles(
    IN PEPROCESS Process
)
{
    if (!gHandleTableInit || !Process)
    {
        return;
    }

    /*
     * Pass 0: Hancurkan VEA_TYPE_DC (dan sisa VEA_TYPE_WINDOW jika ada) lebih dulu
     *         agar referensi objek terpilih di dalam DC dilepas sebelum objeknya di-free.
     * Pass 1: Hancurkan seluruh sisa handle non-stock milik Process.
     */
    for (ULONG Pass = 0; Pass < 2; Pass++)
    {
        while (TRUE)
        {
            KIRQL OldIrql;
            HANDLE FoundHandle        = NULL;
            PVOID FoundObject         = NULL;
            VEA_HANDLE_TYPE FoundType = VEA_TYPE_FREE;

            KsAcquireSpinLock(&gHandleTableLock, &OldIrql);

            for (USHORT i = 1; i < VEAPI_MAX_HANDLES; i++)
            {
                PVEAPI_HANDLE_ENTRY Entry = &gHandleTable[i];

                if (!(Entry->Flags & VEA_HENTRY_IN_USE) ||
                    (Entry->Flags & VEA_HENTRY_STOCK) ||
                    Entry->OwnerProcess != Process)
                {
                    continue;
                }

                VEA_HANDLE_TYPE Type = (VEA_HANDLE_TYPE)Entry->Type;
                if (Pass == 0 && Type != VEA_TYPE_DC && Type != VEA_TYPE_WINDOW)
                {
                    continue;
                }

                FoundHandle = VEA_MAKE_HANDLE(i, Type, FALSE, Entry->Unique);
                FoundObject = Entry->Object;
                FoundType   = Type;

                /* Cabut slot secara atomik & kembalikan ke free-list */
                Entry->Object       = NULL;
                Entry->OwnerProcess = NULL;
                Entry->Type         = VEA_TYPE_FREE;
                Entry->Flags        = 0;

                Entry->Unique++;
                if (Entry->Unique == 0)
                {
                    Entry->Unique = 1;
                }

                Entry->NextFree = gFreeListHead;
                gFreeListHead   = i;

                if (gActiveHandles > 0)
                {
                    gActiveHandles--;
                }
                break;
            }

            KsReleaseSpinLock(&gHandleTableLock, OldIrql);

            if (!FoundObject)
            {
                break;
            }

            /* Bebaskan memori objek di luar spinlock sesuai subsistem pemiliknya */
            switch (FoundType)
            {
                case VEA_TYPE_DC:
                case VEA_TYPE_BITMAP:
                case VEA_TYPE_BRUSH:
                case VEA_TYPE_PEN:
                case VEA_TYPE_FONT:
                case VEA_TYPE_REGION:
                    GdipCleanupHandleObject(FoundType, FoundObject);
                    break;

                case VEA_TYPE_WINDOW:
                case VEA_TYPE_CURSOR:
                case VEA_TYPE_ICON:
                case VEA_TYPE_MENU:
                    UserCleanupHandleObject(FoundHandle, FoundType, FoundObject);
                    break;

                default:
                    VP_POOL_FREE(FoundObject);
                    break;
            }
        }
    }
}

/* EOF */