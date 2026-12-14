/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sec.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Security Client
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi.h> /* FIXME: BOOL Definition */
#include <advapi_private.h>
#include <advapi.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 14-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sec.c
 * --------------------------------------------------------------------- */

BOOL
VEAPI
RevertToSelf(VOID)
{
    HANDLE NullToken = NULL;
    VEASTATUS Status;

    Status = VzSetInformationThread(
        NtCurrentThread(),
        ThreadImpersonationToken,
        &NullToken,
        sizeof(HANDLE)
    );
    if (!VEA_SUCCESS(Status))
    {
        BaseSetLastVeaError(Status);
        return FALSE;
    }

    return TRUE;
}

/* EOF */