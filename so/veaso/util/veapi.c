/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : veapi.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VEAPI
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>
#include <winuser.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file veapi.c
 * --------------------------------------------------------------------- */

LRESULT
VEAPI
VeaCallbackWndProc(
    IN PWNDPROC_CALLBACK_ARGS Args,
    IN ULONG InputLength
)
{
    UNREFERENCED_PARAMETER(InputLength);

    LPARAM FinalLParam = Args->lParam;

    if (Args->Flags & WNDPROC_FLAG_LPARAM_OFFSET)
    {
        PUCHAR Base = (PUCHAR)Args;
        FinalLParam = (LPARAM)(Base + Args->lParam);

        /* Relokasi semua nested pointer (seperti lpszName, lpszClass, lpData) */
        for (ULONG i = 0; i < Args->FixupCount && i < WNDPROC_MAX_FIXUPS; i++)
        {
            ULONG_PTR *PtrField = (ULONG_PTR *)(Base + Args->FixupOffsets[i]);
            if (*PtrField != 0)
            {
                *PtrField += (ULONG_PTR)Base;
            }
        }
    }

    WNDPROC WndProc = (WNDPROC)Args->lpfnWndProc;
    return WndProc(Args->hWnd, Args->Msg, Args->wParam, FinalLParam);
}

/* EOF */