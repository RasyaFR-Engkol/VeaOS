/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : dllmain.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : DLLMAIN of ShellAPI
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <shellapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file dllmain.c
 * --------------------------------------------------------------------- */

BOOL
WINAPI
DllMain(
    IN HINSTANCE hinstDLL,
    IN DWORD     fdwReason,
    IN PVOID    lpvReserved
)
{
    UNREFERENCED_PARAMETER(hinstDLL);
    UNREFERENCED_PARAMETER(fdwReason);
    UNREFERENCED_PARAMETER(lpvReserved);
    return TRUE;
}

/* EOF */