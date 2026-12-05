/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Explorer Main Entry
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <explorer.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

// All function prefix namespace must have Exp*

/* PUBLIC *****************************************************************/

INT
WINAPI
WinMain(
    IN HINSTANCE hInstance,
    IN HINSTANCE prevInstance,
    IN PSTR lpCmdLine,
    INT nShowCmd
)
{
    HWND hProgmanWnd = ExpInitProgman();
    if (!hProgmanWnd)
    {
        return 1;
    }

    HWND hTrayWnd = ExpCreateTrayWindow(hInstance);
    if (!hTrayWnd)
    {
        return 1;
    }

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    DestroyWindow(hProgmanWnd);
    return (INT)msg.wParam;
}