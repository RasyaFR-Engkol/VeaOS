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

static VOID
ExpExtractInitialPath(
    IN  PCSTR lpCmdLine,
    OUT PCHAR pOutPath,
    IN  SIZE_T OutSize
)
{
    RtlStringCchCopyA(pOutPath, OutSize, "D1P1:/");

    if (!lpCmdLine || lpCmdLine[0] == '\0')
    {
        return;
    }

    /* Lewati spasi awal */
    PCSTR p = lpCmdLine;
    while (*p == ' ') p++;

    /* Kalau lpCmdLine diawali nama executable sendiri (misal "...explorer.elf D1P1:/"), lompati token pertama */
    if (RtlRawStringString(p, ".elf") != NULL)
    {
        while (*p != '\0' && *p != ' ') p++;
        while (*p == ' ') p++;
    }

    if (*p != '\0')
    {
        RtlStringCchCopyA(pOutPath, OutSize, p);
    }
}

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
    UNREFERENCED_PARAMETER(prevInstance);
    UNREFERENCED_PARAMETER(nShowCmd);

    HWND hExistingTray = FindWindowExA(NULL, NULL, "Shell_TrayWnd", NULL);

    /* MODE 1: Shell belum jalan -> Inisialisasi Desktop (Progman) + Taskbar (Shell_TrayWnd) */
    if (hExistingTray == NULL)
    {
        HWND hProgmanWnd = ExpInitProgman();
        if (!hProgmanWnd)
        {
            return 1;
        }

        HWND hTrayWnd = ExpCreateTrayWindow(hInstance);
        if (!hTrayWnd)
        {
            DPRINT("Failed to create Shell_TrayWnd\n");
            DestroyWindow(hProgmanWnd);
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

    /* MODE 2: Shell sudah jalan -> Buka jendela File Explorer utama (CabinetWClass) */
    CHAR InitialPath[MAX_PATH];
    ExpExtractInitialPath(lpCmdLine, InitialPath, sizeof(InitialPath));

    HWND hBrowserWnd = ExpCreateBrowserWindow(hInstance, InitialPath);
    if (!hBrowserWnd)
    {
        return 1;
    }

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    return (INT)msg.wParam;
}

/* EOF */