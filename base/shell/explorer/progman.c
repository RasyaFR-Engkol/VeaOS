/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : progman.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Progman
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <explorer.h>
#include <psdk/ks.h>
#include <psdk/audfile.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file progman.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define IDM_DESK_VIEW_LARGE     2001
#define IDM_DESK_VIEW_MEDIUM    2002
#define IDM_DESK_VIEW_SMALL     2003

#define IDM_DESK_SORT_NAME      2004
#define IDM_DESK_SORT_SIZE      2005
#define IDM_DESK_SORT_TYPE      2006

#define IDM_DESK_NEW_FOLDER     2007
#define IDM_DESK_NEW_SHORTCUT   2008
#define IDM_DESK_NEW_TEXTDOC    2009

#define IDM_DESK_REFRESH        2010
#define IDM_DESK_RUN_TESTAPP    2011
#define IDM_DESK_PROPERTIES     2012

static UINT gViewMode = IDM_DESK_VIEW_MEDIUM;
static UINT gSortMode = IDM_DESK_SORT_NAME;
static CHAR gWallpaperPath[MAX_PATH];
static HBITMAP ghWallpaperBmp = NULL;
static BITMAP  gWallpaperInfo;

/* PRIVATE ****************************************************************/

static VOID
ExpProgmanShowContextMenu(
    IN HWND  hWnd,
    IN POINT ScreenPt
)
{
    HMENU hRoot    = CreatePopupMenu();
    HMENU hSubView = CreatePopupMenu();
    HMENU hSubSort = CreatePopupMenu();
    HMENU hSubNew  = CreatePopupMenu();

    if (!hRoot || !hSubView || !hSubSort || !hSubNew)
    {
        if (hSubView) DestroyMenu(hSubView);
        if (hSubSort) DestroyMenu(hSubSort);
        if (hSubNew)  DestroyMenu(hSubNew);
        if (hRoot)    DestroyMenu(hRoot);
        return;
    }

    /* Submenu 1: View > (sekalian ngetes MF_CHECKED) */
    AppendMenuA(hSubView, MF_STRING | (gViewMode == IDM_DESK_VIEW_LARGE  ? MF_CHECKED : 0), IDM_DESK_VIEW_LARGE,  "Large Icons");
    AppendMenuA(hSubView, MF_STRING | (gViewMode == IDM_DESK_VIEW_MEDIUM ? MF_CHECKED : 0), IDM_DESK_VIEW_MEDIUM, "Medium Icons");
    AppendMenuA(hSubView, MF_STRING | (gViewMode == IDM_DESK_VIEW_SMALL  ? MF_CHECKED : 0), IDM_DESK_VIEW_SMALL,  "Small Icons");

    /* Submenu 2: Sort By > */
    AppendMenuA(hSubSort, MF_STRING | (gSortMode == IDM_DESK_SORT_NAME ? MF_CHECKED : 0), IDM_DESK_SORT_NAME, "Name");
    AppendMenuA(hSubSort, MF_STRING | (gSortMode == IDM_DESK_SORT_SIZE ? MF_CHECKED : 0), IDM_DESK_SORT_SIZE, "Size");
    AppendMenuA(hSubSort, MF_STRING | (gSortMode == IDM_DESK_SORT_TYPE ? MF_CHECKED : 0), IDM_DESK_SORT_TYPE, "Item Type");

    /* Submenu 3: New > */
    AppendMenuA(hSubNew, MF_STRING, IDM_DESK_NEW_FOLDER,   "Folder");
    AppendMenuA(hSubNew, MF_STRING, IDM_DESK_NEW_SHORTCUT, "Shortcut");
    AppendMenuA(hSubNew, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hSubNew, MF_STRING, IDM_DESK_NEW_TEXTDOC,  "Text Document");

    /* Susun Menu Utama */
    AppendMenuA(hRoot, MF_POPUP, (UINT_PTR)hSubView, "View");
    AppendMenuA(hRoot, MF_POPUP, (UINT_PTR)hSubSort, "Sort By");
    AppendMenuA(hRoot, MF_STRING, IDM_DESK_REFRESH,  "Refresh");
    AppendMenuA(hRoot, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hRoot, MF_POPUP, (UINT_PTR)hSubNew,  "New");
    AppendMenuA(hRoot, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hRoot, MF_STRING, IDM_DESK_RUN_TESTAPP, "Launch TestVeapiApp");
    AppendMenuA(hRoot, MF_STRING | MF_GRAYED, IDM_DESK_PROPERTIES, "Properties");

    TrackPopupMenu(
        hRoot,
        TPM_LEFTALIGN | TPM_TOPALIGN,
        ScreenPt.x,
        ScreenPt.y,
        0,
        hWnd,
        NULL
    );

    /* DestroyMenu pada hRoot otomatis membebaskan submenu yang terpasang (atau hancurkan manual jika belum recursive) */
    DestroyMenu(hRoot);
}

static VOID
ExpProgmanUnloadWallpaper(VOID)
{
    if (ghWallpaperBmp != NULL)
    {
        DeleteObject(ghWallpaperBmp);
        ghWallpaperBmp = NULL;
    }

    RtlZeroMemory(&gWallpaperInfo, sizeof(gWallpaperInfo));
}

static VOID
ExpProgmanReloadWallpaper(
    IN HWND hWnd
)
{
    ExpProgmanUnloadWallpaper();
    RtlZeroMemory(gWallpaperPath, sizeof(gWallpaperPath));

    if (SystemParametersInfoA(SPI_GETDESKWALLPAPER,
                              sizeof(gWallpaperPath),
                              gWallpaperPath,
                              0) && gWallpaperPath[0] != '\0')
    {

        ghWallpaperBmp = (HBITMAP)LoadImageA(
            NULL,
            gWallpaperPath,
            IMAGE_BITMAP,
            0,
            0,
            LR_LOADFROMFILE
        );

        if (ghWallpaperBmp != NULL)
        {
            if (GetObjectA(ghWallpaperBmp, sizeof(BITMAP), &gWallpaperInfo) == 0)
            {
                DPRINT("Progman: GetObjectA failed\n");
                ExpProgmanUnloadWallpaper();
            }
        }
        else
        {
            DPRINT("Progman: LoadImageA failed for path '%s'\n", gWallpaperPath);
        }
    }

    InvalidateRect(hWnd, NULL, TRUE);
}

/* PUBLIC *****************************************************************/

LRESULT
CALLBACK
ExpProgmanWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
            ExpProgmanReloadWallpaper(hWnd);
            return 0;

        case WM_ERASEBKGND:
        {
            /* Jika ada wallpaper full-screen, biarkan WM_PAINT yang menggambar agar tidak flicker */
            if (ghWallpaperBmp != NULL)
            {
                return 1;
            }

            HDC hDC = (HDC)wParam;
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            FillRect(hDC, &rcClient, (HBRUSH)(COLOR_DESKTOP + 1));
            return 1;
        }

        case WM_RBUTTONUP:
        {
            POINT pt = {
                (LONG)(SHORT)(lParam & 0xFFFF),
                (LONG)(SHORT)(((ULONG_PTR)lParam >> 16) & 0xFFFF)
            };
            ClientToScreen(hWnd, &pt);
            ExpProgmanShowContextMenu(hWnd, pt);
            return 0;
        }

        case WM_COMMAND:
        {
            WORD CmdId = LOWORD(wParam);
            switch (CmdId)
            {
                case IDM_DESK_VIEW_LARGE:
                case IDM_DESK_VIEW_MEDIUM:
                case IDM_DESK_VIEW_SMALL:
                    gViewMode = CmdId;
                    InvalidateRect(hWnd, NULL, TRUE);
                    break;

                case IDM_DESK_SORT_NAME:
                case IDM_DESK_SORT_SIZE:
                case IDM_DESK_SORT_TYPE:
                    gSortMode = CmdId;
                    InvalidateRect(hWnd, NULL, TRUE);
                    break;

                case IDM_DESK_REFRESH:
                    ExpProgmanReloadWallpaper(hWnd);
                    break;

                case IDM_DESK_RUN_TESTAPP:
                {
                    STARTUPINFOA si;
                    PROCESS_INFORMATION pi;
                    RtlZeroMemory(&si, sizeof(si));
                    si.cb = sizeof(si);
                    RtlZeroMemory(&pi, sizeof(pi));

                    if (CreateProcessA(NULL, "TestVeapiApp.elf", NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
                    {
                        CloseHandle(pi.hThread);
                        CloseHandle(pi.hProcess);
                    }
                    break;
                }

                default:
                    DPRINT("Progman: Menu command %u clicked\n", CmdId);
                    break;
            }
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hDC = BeginPaint(hWnd, &ps);
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            INT ClientW = rcClient.right - rcClient.left;
            INT ClientH = rcClient.bottom - rcClient.top;
            BOOL Drawn = FALSE;

            if (ghWallpaperBmp != NULL &&
                gWallpaperInfo.bmWidth > 0 &&
                gWallpaperInfo.bmHeight > 0)
            {
                HDC hMemDC = CreateCompatibleDC(hDC);
                if (hMemDC != NULL)
                {
                    HGDIOBJ hOldBmp = SelectObject(hMemDC, ghWallpaperBmp);

                    Drawn = StretchBlt(
                        hDC,
                        0,
                        0,
                        ClientW,
                        ClientH,
                        hMemDC,
                        0,
                        0,
                        gWallpaperInfo.bmWidth,
                        gWallpaperInfo.bmHeight,
                        SRCCOPY
                    );

                    if (hOldBmp != NULL)
                    {
                        SelectObject(hMemDC, hOldBmp);
                    }
                    DeleteDC(hMemDC);
                }
            }

            if (!Drawn)
            {
                FillRect(hDC, &ps.rcPaint, (HBRUSH)(COLOR_DESKTOP + 1));
            }

            EndPaint(hWnd, &ps);
            return 0;
        }
        
        case WM_WINDOWPOSCHANGING:
        {
            /* Paksa Progman selalu stay di paling bawah Z-order */
            PWINDOWPOS pPos = (PWINDOWPOS)lParam;
            if (pPos)
            {
                pPos->hwndInsertAfter = HWND_BOTTOM;
            }
            return 0;
        }

        case WM_CLOSE:
            /* Jangan biarkan Alt+F4 menutup desktop; nanti bisa picu Shutdown dialog */
            return 0;

        default:
            return DefWindowProcA(hWnd, Msg, wParam, lParam);
    }
}

HWND
VEAPI
ExpInitProgman(VOID)
{
    WNDCLASSEXA wc;
    HWND hWnd;
    INT ScreenWidth;
    INT ScreenHeight;
    HANDLE hAudioThread;
    HINSTANCE hInstance = GetModuleHandleA(NULL);

    RtlZeroMemory(&wc, sizeof(WNDCLASSEXA));
    wc.cbSize        = sizeof(WNDCLASSEXA);
    wc.style         = CS_DBLCLKS;
    wc.lpfnWndProc   = ExpProgmanWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = PROGMAN_CLASS_NAME;

    if (!RegisterClassExA(&wc))
    {
        return NULL;
    }

    ScreenWidth  = GetSystemMetrics(SM_CXSCREEN);
    ScreenHeight = GetSystemMetrics(SM_CYSCREEN);

    hWnd = CreateWindowExA(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        PROGMAN_CLASS_NAME,
        "Program Manager",
        WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        0,
        0,
        ScreenWidth,
        ScreenHeight,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (hWnd == NULL)
    {
        return NULL;
    }

    SetWindowPos(
        hWnd,
        HWND_BOTTOM,
        0,
        0,
        ScreenWidth,
        ScreenHeight,
        SWP_NOACTIVATE | SWP_SHOWWINDOW
    );

    UpdateWindow(hWnd);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    RtlZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);

    RtlZeroMemory(&pi, sizeof(pi));

    if (CreateProcessA(
            NULL, // lpApplicationName
            "TestVeapiApp.elf",                                          // lpCommandLine (atau isi path yg sama kalau butuh argv[0])
            NULL,                                          // lpProcessAttributes
            NULL,                                          // lpThreadAttributes
            FALSE,                                         // bInheritHandles
            0,                                             // dwCreationFlags
            NULL,                                          // lpEnvironment
            NULL,                  // lpCurrentDirectory
            &si,                                           // lpStartupInfo
            &pi                                            // lpProcessInformation
        ))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }

    return hWnd;
}

/* EOF */