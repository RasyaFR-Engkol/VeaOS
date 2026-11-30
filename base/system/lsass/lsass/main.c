/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

int
WINAPI
WinMain(
    IN HINSTANCE hInstance,
    IN HINSTANCE hPrevInstance,
    IN PSTR lpCmdLine,
    IN INT nShowCmd
)
{
    VEASTATUS Status = STATUS_SUCCESS;

    UNREFERENCED_PARAMETER(hInstance);
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);
    UNREFERENCED_PARAMETER(nShowCmd);
    
    KdPrintf("[LSASS] Local Security Authority Subsystem\n");
    KdPrintf("[LSASS] Initializing...\n");

    Status = LsapInitLsa();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASS] LsapInitLsa() failed: 0x%x\n", Status);
        goto OffWeGo;
    }

    Status = SamIInitialize();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[LSASS] SamIInitialize() failed: 0x%x\n", Status);
        goto OffWeGo;
    }

    VeaTerminateThread(NtCurrentThread(), Status);

OffWeGo:
    return (INT)Status;
}