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

static CHAR gWallpaperPath[MAX_PATH];
static HBITMAP ghWallpaperBmp = NULL;
static BITMAP  gWallpaperInfo;

/* PRIVATE ****************************************************************/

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
    wc.hbrBackground = (HBRUSH)(COLOR_DESKTOP + 1);
    wc.lpszClassName = PROGMAN_CLASS_NAME;

    if (!RegisterClassExA(&wc))
    {
        return NULL;
    }

    ScreenWidth  = GetSystemMetrics(SM_CXSCREEN);
    ScreenHeight = GetSystemMetrics(SM_CYSCREEN);

    hWnd = CreateWindowExA(
        WS_EX_TOOLWINDOW,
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

    return hWnd;
}

/* EOF */