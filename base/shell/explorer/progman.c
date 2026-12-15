/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : progman.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Progman
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <explorer.h>
#include <psdk/advapi.h>
#include <psdk/shellapi.h>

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

#define IDC_SC_TARGET_EDIT      3001
#define IDC_SC_NAME_EDIT        3002
#define IDC_SC_ARGS_EDIT        3003
#define IDC_SC_OK_BTN           3004
#define IDC_SC_CANCEL_BTN       3005

#define NEW_SC_CLASS_NAME       "VeaNewShortcutDlg"

#define MAX_DESKTOP_ITEMS       64
#define DESKTOP_GRID_W          84
#define DESKTOP_GRID_H          88
#define DESKTOP_MARGIN_X        12
#define DESKTOP_MARGIN_Y        12

typedef struct _DESKTOP_ITEM
{
    CHAR    DisplayName[64];
    CHAR    FilePath[MAX_PATH];     
    CHAR    TargetPath[MAX_PATH];   
    CHAR    WorkingDir[MAX_PATH];
    CHAR    Arguments[192];
    BOOL    IsShortcut;
    USHORT  Subsystem;
    ULONG   ShowCommand;
    ULONG   FileSize;
    HICON   hIcon;
    RECT    IconRect;
    RECT    TextRect;
    RECT    ItemRect;
} DESKTOP_ITEM, *PDESKTOP_ITEM;

static UINT gViewMode = IDM_DESK_VIEW_MEDIUM;
static UINT gSortMode = IDM_DESK_SORT_NAME;
static CHAR gWallpaperPath[MAX_PATH];
static HBITMAP ghWallpaperBmp = NULL;
static BITMAP  gWallpaperInfo;
static DESKTOP_ITEM gDesktopItems[MAX_DESKTOP_ITEMS];
static INT          gDesktopItemCount = 0;
static INT          gSelectedItem     = -1;
static HWND ghProgmanWnd   = NULL;
static HWND ghNewScDlg     = NULL;

/* PRIVATE ****************************************************************/

static INT
ExpProgmanGetIconSize(VOID)
{
    if (gViewMode == IDM_DESK_VIEW_LARGE) return 48;
    if (gViewMode == IDM_DESK_VIEW_SMALL) return 24;
    return 32; /* IDM_DESK_VIEW_MEDIUM */
}

static VOID
ExpProgmanClearItems(VOID)
{
    for (INT i = 0; i < gDesktopItemCount; i++)
    {
        if (gDesktopItems[i].hIcon != NULL)
        {
            DestroyIcon(gDesktopItems[i].hIcon);
            gDesktopItems[i].hIcon = NULL;
        }
    }
    gDesktopItemCount = 0;
    gSelectedItem     = -1;
}

static VOID
ExpProgmanLayoutItems(
    IN HWND hWnd
)
{
    RECT rcClient;
    GetClientRect(hWnd, &rcClient);

    /* Sisakan ruang bawah ~36px buat taskbar */
    INT MaxY     = (rcClient.bottom > 48) ? (rcClient.bottom - 40) : 560;
    INT IconSize = ExpProgmanGetIconSize();
    INT CellW    = (IconSize == 48) ? 96 : DESKTOP_GRID_W;
    INT CellH    = IconSize + 52;

    INT CurX = DESKTOP_MARGIN_X;
    INT CurY = DESKTOP_MARGIN_Y;

    for (INT i = 0; i < gDesktopItemCount; i++)
    {
        PDESKTOP_ITEM Item = &gDesktopItems[i];

        if (CurY + CellH > MaxY && CurY > DESKTOP_MARGIN_Y)
        {
            CurY  = DESKTOP_MARGIN_Y;
            CurX += CellW;
        }

        Item->ItemRect.left   = CurX;
        Item->ItemRect.top    = CurY;
        Item->ItemRect.right  = CurX + CellW;
        Item->ItemRect.bottom = CurY + CellH;

        Item->IconRect.left   = CurX + (CellW - IconSize) / 2;
        Item->IconRect.top    = CurY + 4;
        Item->IconRect.right  = Item->IconRect.left + IconSize;
        Item->IconRect.bottom = Item->IconRect.top + IconSize;

        Item->TextRect.left   = CurX + 2;
        Item->TextRect.top    = Item->IconRect.bottom + 4;
        Item->TextRect.right  = CurX + CellW - 2;
        Item->TextRect.bottom = CurY + CellH - 2;

        CurY += CellH;
    }
}

static VOID
ExpProgmanScanFolder(
    IN PCSTR FolderPath
)
{
    CHAR SearchPattern[MAX_PATH];
    WIN32_FIND_DATAA FindData;

    RtlStringCbPrintfA(SearchPattern, sizeof(SearchPattern), "%s/*", FolderPath);

    HANDLE hFind = FindFirstFileA(SearchPattern, &FindData);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return;
    }

    do
    {
        if (FindData.cFileName[0] == '.')
        {
            continue; /* Lewati "." dan ".." */
        }

        if (gDesktopItemCount >= MAX_DESKTOP_ITEMS)
        {
            break;
        }

        PDESKTOP_ITEM Item = &gDesktopItems[gDesktopItemCount];
        RtlZeroMemory(Item, sizeof(DESKTOP_ITEM));

        RtlStringCbPrintfA(Item->FilePath, sizeof(Item->FilePath), "%s/%s",
                           FolderPath, FindData.cFileName);
        Item->FileSize = FindData.nFileSizeLow;

        VEA_SHORTCUT_INFO ScInfo;
        if (ShIsShortcutFileA(FindData.cFileName) &&
            ShLoadShortcutA(Item->FilePath, &ScInfo))
        {
            Item->IsShortcut  = TRUE;
            Item->Subsystem   = ScInfo.Subsystem;
            Item->ShowCommand = ScInfo.ShowCommand;
            Item->hIcon       = ScInfo.hIcon; /* Ownership HICON pindah ke Desktop Item */

            RtlCopyRawStringN(Item->DisplayName, ScInfo.DisplayName, sizeof(Item->DisplayName) - 1);
            RtlCopyRawStringN(Item->TargetPath,  ScInfo.TargetPath,  sizeof(Item->TargetPath) - 1);
            RtlCopyRawStringN(Item->WorkingDir,  ScInfo.WorkingDir,  sizeof(Item->WorkingDir) - 1);
            RtlCopyRawStringN(Item->Arguments,   ScInfo.Arguments,   sizeof(Item->Arguments) - 1);

            gDesktopItemCount++;
        }
        else
        {
            /* File atau folder biasa non-.vs */
            Item->IsShortcut = FALSE;
            RtlCopyRawStringN(Item->DisplayName, FindData.cFileName, sizeof(Item->DisplayName) - 1);
            RtlCopyRawStringN(Item->TargetPath,  Item->FilePath,    sizeof(Item->TargetPath) - 1);
            Item->hIcon = LoadIconA(NULL, IDI_APPLICATION);
            gDesktopItemCount++;
        }

    } while (FindNextFileA(hFind, &FindData));

    FindClose(hFind);
}

static VOID
ExpProgmanRefreshItems(
    IN HWND hWnd
)
{
    CHAR UserDesktop[MAX_PATH];
    CHAR PublicDesktop[MAX_PATH];

    RtlZeroMemory(UserDesktop, sizeof(UserDesktop));
    RtlZeroMemory(PublicDesktop, sizeof(PublicDesktop));

    ExpProgmanClearItems();

    if (SHGetFolderPathA(NULL,
                         CSIDL_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE,
                         NULL,
                         SHGFP_TYPE_CURRENT,
                         UserDesktop) == S_OK && UserDesktop[0] != '\0')
    {
        ExpProgmanScanFolder(UserDesktop);
    }

    if (SHGetFolderPathA(NULL,
                         CSIDL_COMMON_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE,
                         NULL,
                         SHGFP_TYPE_CURRENT,
                         PublicDesktop) == S_OK && PublicDesktop[0] != '\0')
    {
        ExpProgmanScanFolder(PublicDesktop);
    }

    ExpProgmanLayoutItems(hWnd);
    InvalidateRect(hWnd, NULL, TRUE);
}

static VOID
ExpProgmanPaintItems(
    IN HDC hDC
)
{
    INT IconSize = ExpProgmanGetIconSize();
    HBRUSH hSelBrush = CreateSolidBrush(RGB(51, 153, 255));

    SetBkMode(hDC, TRANSPARENT);

    for (INT i = 0; i < gDesktopItemCount; i++)
    {
        PDESKTOP_ITEM Item = &gDesktopItems[i];

        /* 1. Highlight kotak kalau item lagi dipilih */
        if (i == gSelectedItem && hSelBrush != NULL)
        {
            FillRect(hDC, &Item->ItemRect, hSelBrush);
        }

        /* 2. Gambar Ikon */
        if (Item->hIcon != NULL)
        {
            DrawIconEx(
                hDC,
                Item->IconRect.left,
                Item->IconRect.top,
                Item->hIcon,
                IconSize,
                IconSize,
                0,
                NULL,
                DI_NORMAL
            );
        }

        /* 3. Drop shadow hitam + teks putih biar kebaca di wallpaper terang/gelap */
        RECT rcShadow = Item->TextRect;
        OffsetRect(&rcShadow, 1, 1);

        SetTextColor(hDC, RGB(0, 0, 0));
        DrawTextA(hDC, Item->DisplayName, -1, &rcShadow,
                  DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);

        SetTextColor(hDC, RGB(255, 255, 255));
        DrawTextA(hDC, Item->DisplayName, -1, &Item->TextRect,
                  DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }

    if (hSelBrush != NULL)
    {
        DeleteObject(hSelBrush);
    }
}

static INT
ExpProgmanHitTest(
    IN POINT Pt
)
{
    for (INT i = 0; i < gDesktopItemCount; i++)
    {
        if (PtInRect(&gDesktopItems[i].ItemRect, Pt))
        {
            return i;
        }
    }
    return -1;
}

static VOID
ExpProgmanExecuteItem(
    IN PDESKTOP_ITEM Item
)
{
    if (!Item || Item->FilePath[0] == '\0')
    {
        return;
    }

    HINSTANCE hRes = ShellExecuteA(
        NULL,
        "open",
        Item->FilePath,
        NULL,
        NULL,
        Item->ShowCommand ? (INT)Item->ShowCommand : SW_SHOWNORMAL
    );

    if ((ULONG_PTR)hRes <= 32)
    {
        DPRINT("Progman: ShellExecuteA('%s') failed (code=%lu)\n",
               Item->FilePath, (ULONG_PTR)hRes);
    }
}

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

static VOID
ExpProgmanSanitizeFileName(
    IN  PCSTR RawName,
    OUT PSTR  OutName,
    IN  ULONG OutSize
)
{
    ULONG k = 0;
    for (ULONG i = 0; RawName[i] != '\0' && k + 1 < OutSize; i++)
    {
        CHAR c = RawName[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"'  || c == '<' || c == '>' || c == '|')
        {
            c = '_';
        }
        OutName[k++] = c;
    }
    OutName[k] = '\0';
}

static LRESULT
CALLBACK
ExpNewShortcutWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
        {
            HINSTANCE hInst = GetModuleHandleA(NULL);

            CreateWindowExA(0, "STATIC", "Target Path (e.g. D1P1:/VeaOS/TestVeapiApp.elf):",
                            WS_CHILD | WS_VISIBLE,
                            14, 12, 340, 18, hWnd, NULL, hInst, NULL);
            HWND hEditTarget = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            14, 32, 344, 22, hWnd, (HMENU)IDC_SC_TARGET_EDIT, hInst, NULL);

            CreateWindowExA(0, "STATIC", "Shortcut Name:",
                            WS_CHILD | WS_VISIBLE,
                            14, 62, 340, 18, hWnd, NULL, hInst, NULL);
            CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            14, 82, 344, 22, hWnd, (HMENU)IDC_SC_NAME_EDIT, hInst, NULL);

            CreateWindowExA(0, "STATIC", "Arguments (Optional):",
                            WS_CHILD | WS_VISIBLE,
                            14, 112, 340, 18, hWnd, NULL, hInst, NULL);
            CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            14, 132, 344, 22, hWnd, (HMENU)IDC_SC_ARGS_EDIT, hInst, NULL);

            CreateWindowExA(0, "BUTTON", "OK",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                            194, 168, 78, 26, hWnd, (HMENU)IDC_SC_OK_BTN, hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                            280, 168, 78, 26, hWnd, (HMENU)IDC_SC_CANCEL_BTN, hInst, NULL);

            SetFocus(hEditTarget);
            return 0;
        }

        case WM_COMMAND:
        {
            WORD CmdId = LOWORD(wParam);
            if (CmdId == IDC_SC_CANCEL_BTN)
            {
                DestroyWindow(hWnd);
                return 0;
            }

            if (CmdId == IDC_SC_OK_BTN)
            {
                VEA_SHORTCUT_INFO ScInfo;
                RtlZeroMemory(&ScInfo, sizeof(ScInfo));

                GetWindowTextA(GetDlgItem(hWnd, IDC_SC_TARGET_EDIT),
                               ScInfo.TargetPath, sizeof(ScInfo.TargetPath));
                GetWindowTextA(GetDlgItem(hWnd, IDC_SC_NAME_EDIT),
                               ScInfo.DisplayName, sizeof(ScInfo.DisplayName));
                GetWindowTextA(GetDlgItem(hWnd, IDC_SC_ARGS_EDIT),
                               ScInfo.Arguments, sizeof(ScInfo.Arguments));

                if (ScInfo.TargetPath[0] == '\0' || ScInfo.DisplayName[0] == '\0')
                {
                    MessageBoxA(hWnd, "Target Path for shortcut must be included..",
                                "New Shortcut", MB_OK | MB_ICONWARNING);
                    return 0;
                }

                ScInfo.Subsystem   = VS_SUBSYSTEM_WIN32;
                ScInfo.ShowCommand = SW_SHOWNORMAL;

                CHAR DesktopDir[MAX_PATH];
                CHAR SafeName[64];
                CHAR VsFullPath[MAX_PATH];

                if (SHGetFolderPathA(NULL, CSIDL_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE,
                                     NULL, SHGFP_TYPE_CURRENT, DesktopDir) != S_OK)
                {
                    MessageBoxA(hWnd, "Failed to found desktop folder.",
                                "New Shortcut", MB_OK | MB_ICONERROR);
                    return 0;
                }

                ExpProgmanSanitizeFileName(ScInfo.DisplayName, SafeName, sizeof(SafeName));
                if (SafeName[0] == '\0')
                {
                    RtlCopyRawStringN(SafeName, "Shortcut", sizeof(SafeName) - 1);
                }

                RtlStringCbPrintfA(VsFullPath, sizeof(VsFullPath), "%s/%s.vs",
                                   DesktopDir, SafeName);

                if (!ShSaveShortcutA(VsFullPath, &ScInfo))
                {
                    MessageBoxA(hWnd, "Failed to save shortcut (.vs).",
                                "New Shortcut", MB_OK | MB_ICONERROR);
                    return 0;
                }

                DestroyWindow(hWnd);

                if (ghProgmanWnd != NULL)
                {
                    ExpProgmanRefreshItems(ghProgmanWnd);
                }
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            DestroyWindow(hWnd);
            return 0;

        case WM_DESTROY:
            ghNewScDlg = NULL;
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

static VOID
ExpProgmanOpenNewShortcutDialog(
    IN HWND hOwner
)
{
    if (ghNewScDlg != NULL)
    {
        SetForegroundWindow(ghNewScDlg);
        return;
    }

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = ExpNewShortcutWndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = NEW_SC_CLASS_NAME;

    RegisterClassExA(&wc);

    INT DlgW = 380;
    INT DlgH = 235;
    INT PosX = (GetSystemMetrics(SM_CXSCREEN) - DlgW) / 2;
    INT PosY = (GetSystemMetrics(SM_CYSCREEN) - DlgH) / 2;

    ghNewScDlg = CreateWindowExA(
        WS_EX_TOPMOST,
        NEW_SC_CLASS_NAME,
        "Create Shortcut",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        PosX, PosY, DlgW, DlgH,
        hOwner, NULL, hInst, NULL
    );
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
            ghProgmanWnd = hWnd;
            ExpProgmanReloadWallpaper(hWnd);
            ExpProgmanRefreshItems(hWnd);
            return 0;

        case WM_LBUTTONDOWN:
        {
            POINT Pt = {
                (LONG)(SHORT)(lParam & 0xFFFF),
                (LONG)(SHORT)(((ULONG_PTR)lParam >> 16) & 0xFFFF)
            };
            INT Hit = ExpProgmanHitTest(Pt);
            if (Hit != gSelectedItem)
            {
                gSelectedItem = Hit;
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK:
        {
            POINT Pt = {
                (LONG)(SHORT)(lParam & 0xFFFF),
                (LONG)(SHORT)(((ULONG_PTR)lParam >> 16) & 0xFFFF)
            };
            INT Hit = ExpProgmanHitTest(Pt);
            if (Hit >= 0)
            {
                gSelectedItem = Hit;
                InvalidateRect(hWnd, NULL, FALSE);
                ExpProgmanExecuteItem(&gDesktopItems[Hit]);
            }
            return 0;
        }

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
                    ExpProgmanLayoutItems(hWnd);
                    InvalidateRect(hWnd, NULL, TRUE);
                    break;

                case IDM_DESK_REFRESH:
                    ExpProgmanReloadWallpaper(hWnd);
                    ExpProgmanRefreshItems(hWnd);
                    break;

                case IDM_DESK_SORT_NAME:
                case IDM_DESK_SORT_SIZE:
                case IDM_DESK_SORT_TYPE:
                    gSortMode = CmdId;
                    InvalidateRect(hWnd, NULL, TRUE);
                    break;

                case IDM_DESK_NEW_SHORTCUT:
                    ExpProgmanOpenNewShortcutDialog(hWnd);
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

            ExpProgmanPaintItems(hDC);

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