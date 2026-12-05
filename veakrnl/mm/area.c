/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : area.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : MM Area
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 04-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file area.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

RTL_AVL_TREE MmKernelMemoryAreaTree;
KSPIN_LOCK   MmKernelMemoryAreaLock;

/* PUBLIC *****************************************************************/

PMEMORY_AREA
VEAPI
MmpAllocateMemoryArea(VOID)
{
    PMEMORY_AREA Area = (PMEMORY_AREA)UlAllocatePoolWithTag(NonPagedPool,
                                                            sizeof(MEMORY_AREA),
                                                            MEMORY_AREA_MAGIC);
    if (!Area)
    {
        return NULL;
    }

    RtlZeroMemory(Area, sizeof(MEMORY_AREA));
    Area->Magic = MEMORY_AREA_MAGIC;
    InitializeListHead(&Area->SectionData.RegionListHead);
    return Area;
}

VOID
VEAPI
MmpFreeMemoryArea(IN PMEMORY_AREA MemoryArea)
{
    if (!MemoryArea) return;
    MemoryArea->Magic = 0;
    UlFreePool(MemoryArea);
}

/* EOF */