/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : startmenu.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Start Menu Popup Window
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <explorer.h>
#include "advapi.h"

/* VARIABLE ***************************************************************/

#define EXP_STARTMENU_CLASS     "VeaStartMenuWnd"
#define EXP_STARTMENU_WIDTH     320
#define EXP_STARTMENU_HEIGHT    380
#define EXP_STARTMENU_HEADER_H  46
#define EXP_STARTMENU_FOOTER_H  36

typedef struct _EXP_STARTMENU_STATE {
    HWND           hWnd;
    HWND           hTrayWnd;
    BOOL           IsOpen;
    ULONGLONG      LastCloseTick;
    INT            HoverIndex;
    HBRUSH         hHeaderBrush;
    HBRUSH         hLeftPaneBrush;
    HBRUSH         hRightPaneBrush;
    HBRUSH         hFooterBrush;
    HBRUSH         hHoverBrush;
    HBRUSH         hIconStubBrush;
    HPEN           hOuterBorderPen;
    HPEN           hDividerPen;
    HPEN           hOrangeAccentPen;
    INT            ItemCount;
    EXP_START_ITEM Items[EXP_MAX_START_ITEMS];
} EXP_STARTMENU_STATE, *PEXP_STARTMENU_STATE;

static EXP_STARTMENU_STATE gStartState;

/* PRIVATE ****************************************************************/

static VOID
ExpStartMenuInitGdi(
    IN PEXP_STARTMENU_STATE State
)
{
    State->hHeaderBrush     = CreateSolidBrush(RGB(25, 82, 185));
    State->hLeftPaneBrush   = CreateSolidBrush(RGB(255, 255, 255));
    State->hRightPaneBrush  = CreateSolidBrush(RGB(211, 229, 250));
    State->hFooterBrush     = CreateSolidBrush(RGB(36, 93, 219));
    State->hOuterBorderPen  = CreatePen(PS_SOLID, 1, RGB(12, 89, 185));
    State->hDividerPen      = CreatePen(PS_SOLID, 1, RGB(149, 184, 232));
    State->hOrangeAccentPen = CreatePen(PS_SOLID, 2, RGB(255, 136, 17));
    State->HoverIndex       = -1;
    State->hHoverBrush      = CreateSolidBrush(RGB(49, 106, 197));
    State->hIconStubBrush   = CreateSolidBrush(RGB(255, 152, 36));
}

static VOID
ExpStartMenuCleanupGdi(
    IN PEXP_STARTMENU_STATE State
)
{
    if (State->hHeaderBrush)     DeleteObject(State->hHeaderBrush);
    if (State->hLeftPaneBrush)   DeleteObject(State->hLeftPaneBrush);
    if (State->hRightPaneBrush)  DeleteObject(State->hRightPaneBrush);
    if (State->hFooterBrush)     DeleteObject(State->hFooterBrush);
    if (State->hOuterBorderPen)  DeleteObject(State->hOuterBorderPen);
    if (State->hDividerPen)      DeleteObject(State->hDividerPen);
    if (State->hOrangeAccentPen) DeleteObject(State->hOrangeAccentPen);
    if (State->hHoverBrush)      DeleteObject(State->hHoverBrush);
    if (State->hIconStubBrush)   DeleteObject(State->hIconStubBrush);

    RtlZeroMemory(State, sizeof(*State));
}

static BOOL
ExpStartMenuGetItemRect(
    IN  INT         Index,
    IN  const RECT *pClientRc,
    OUT RECT       *pItemRc
)
{
    if (!pClientRc || !pItemRc || Index < 0 || Index >= gStartState.ItemCount)
    {
        return FALSE;
    }

    INT MidX  = (pClientRc->right * 55) / 100;
    INT BodyT = EXP_STARTMENU_HEADER_H;
    INT BodyB = pClientRc->bottom - EXP_STARTMENU_FOOTER_H;

    INT TopY  = BodyT + 6 + (Index * EXP_START_ITEM_HEIGHT);
    INT BotY  = TopY + EXP_START_ITEM_HEIGHT - 2;

    if (BotY > BodyB - 4)
    {
        return FALSE;
    }

    pItemRc->left   = 5;
    pItemRc->right  = MidX - 5;
    pItemRc->top    = TopY;
    pItemRc->bottom = BotY;
    return TRUE;
}

static VOID
ExpStartMenuDrawItems(
    IN HDC         hdc,
    IN const RECT *pClientRc
)
{
    SetBkMode(hdc, TRANSPARENT);

    for (INT i = 0; i < gStartState.ItemCount; i++)
    {
        RECT ItemRc;
        if (!ExpStartMenuGetItemRect(i, pClientRc, &ItemRc))
        {
            break;
        }

        BOOL IsHover = (i == gStartState.HoverIndex);

        /* 1. Background highlight saat hover */
        if (IsHover)
        {
            FillRect(hdc, &ItemRc, gStartState.hHoverBrush);
            SetTextColor(hdc, RGB(255, 255, 255));
        }
        else
        {
            SetTextColor(hdc, RGB(24, 24, 24));
        }

        /* 2. Kotak ikon placeholder 16x16 (sampai DrawIconEx siap) */
        INT IconY = ItemRc.top + ((ItemRc.bottom - ItemRc.top - 16) / 2);
        RECT IconRc = { ItemRc.left + 6, IconY, ItemRc.left + 22, IconY + 16 };
        FillRect(hdc, &IconRc, gStartState.hIconStubBrush);

        /* 3. Label DisplayName dari file .vs */
        RECT TextRc = ItemRc;
        TextRc.left  += 28;
        TextRc.right -= 4;
        DrawTextA(
            hdc,
            gStartState.Items[i].DisplayName,
            -1,
            &TextRc,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE
        );
    }
}

static VOID
ExpStartMenuOnPaint(
    IN HWND hWnd
)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hWnd, &ps);
    if (!hdc)
    {
        return;
    }

    RECT rc;
    GetClientRect(hWnd, &rc);

    INT MidX   = (rc.right * 55) / 100; /* 55% panel kiri, 45% panel kanan */
    INT BodyT  = EXP_STARTMENU_HEADER_H;
    INT BodyB  = rc.bottom - EXP_STARTMENU_FOOTER_H;

    /* 1. Header Banner (Atas) */
    RECT HeaderRc = { 0, 0, rc.right, BodyT };
    FillRect(hdc, &HeaderRc, gStartState.hHeaderBrush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT UserTextRc = { 14, 0, rc.right - 12, BodyT };
    DrawTextA(hdc, "Rasya (VeaOS)", -1, &UserTextRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 2. Panel Kiri (Putih - Programs / Pinned) */
    RECT LeftRc = { 1, BodyT, MidX, BodyB };
    FillRect(hdc, &LeftRc, gStartState.hLeftPaneBrush);

    ExpStartMenuDrawItems(hdc, &rc);

    /* 3. Panel Kanan (Biru Muda - System / D1P1:) */
    RECT RightRc = { MidX, BodyT, rc.right - 1, BodyB };
    FillRect(hdc, &RightRc, gStartState.hRightPaneBrush);

    /* 4. Footer Bar (Bawah - Log Off / Turn Off) */
    RECT FooterRc = { 0, BodyB, rc.right, rc.bottom };
    FillRect(hdc, &FooterRc, gStartState.hFooterBrush);

    /* 5. Garis Aksen & Border */
    HPEN hOldPen = (HPEN)SelectObject(hdc, gStartState.hOrangeAccentPen);
    MoveToEx(hdc, 1, BodyT, NULL);
    LineTo(hdc, rc.right - 1, BodyT);

    SelectObject(hdc, gStartState.hDividerPen);
    MoveToEx(hdc, MidX, BodyT + 2, NULL);
    LineTo(hdc, MidX, BodyB);

    SelectObject(hdc, gStartState.hOuterBorderPen);
    MoveToEx(hdc, 0, 0, NULL);
    LineTo(hdc, rc.right - 1, 0);
    LineTo(hdc, rc.right - 1, rc.bottom - 1);
    LineTo(hdc, 0, rc.bottom - 1);
    LineTo(hdc, 0, 0);

    SelectObject(hdc, hOldPen);
    EndPaint(hWnd, &ps);
}

static
BOOL
ExpLoadVeaShortcut(
    IN  PCSTR         pszFilePath,
    OUT PVEA_SHORTCUT pShortcut,
    OUT PCHAR         pIconPathOut OPTIONAL,
    IN  SIZE_T        IconPathSize OPTIONAL
)
{
    HANDLE hFile;
    DWORD  BytesRead = 0;

    if (!pszFilePath || !pShortcut)
    {
        return FALSE;
    }

    RtlZeroMemory(pShortcut, sizeof(VEA_SHORTCUT));
    if (pIconPathOut && IconPathSize > 0)
    {
        pIconPathOut[0] = '\0';
    }

    hFile = CreateFileA(
        pszFilePath,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE)
    {
        return FALSE;
    }

    if (!ReadFile(hFile, pShortcut, sizeof(VEA_SHORTCUT), &BytesRead, NULL) ||
        BytesRead < sizeof(VEA_SHORTCUT))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    /* Validasi Magic & HeaderSize */
    if (pShortcut->Magic != VEA_SHORTCUT_MAGIC ||
        pShortcut->HeaderSize < sizeof(VEA_SHORTCUT))
    {
        CloseHandle(hFile);
        return FALSE;
    }

    /* Pastikan string selalu aman null-terminated */
    pShortcut->DisplayName[sizeof(pShortcut->DisplayName) - 1] = '\0';
    pShortcut->TargetPath[sizeof(pShortcut->TargetPath) - 1]   = '\0';
    pShortcut->WorkingDir[sizeof(pShortcut->WorkingDir) - 1]   = '\0';
    pShortcut->Arguments[sizeof(pShortcut->Arguments) - 1]     = '\0';

    /* Loop ekstensi (jika ada): aman melompati tag masa depan yang belum dikenal */
    if (pShortcut->ExtensionOffset >= sizeof(VEA_SHORTCUT) &&
        pShortcut->ExtensionCount > 0)
    {
        SetFilePointer(hFile, (LONG)pShortcut->ExtensionOffset, NULL, FILE_BEGIN);

        for (ULONG i = 0; i < pShortcut->ExtensionCount; i++)
        {
            VS_EXTENSION ExtHdr;
            DWORD ExtRead = 0;

            if (!ReadFile(hFile, &ExtHdr, sizeof(ExtHdr), &ExtRead, NULL) ||
                ExtRead < sizeof(ExtHdr) ||
                ExtHdr.Size < sizeof(VS_EXTENSION))
            {
                break;
            }

            ULONG PayloadSize = ExtHdr.Size - sizeof(VS_EXTENSION);

            if (ExtHdr.Tag == VS_EXT_TAG_ICON &&
                pIconPathOut != NULL &&
                ExtHdr.Size >= sizeof(VS_EXT_ICON_DATA))
            {
                INT IconIdx = 0;
                ReadFile(hFile, &IconIdx, sizeof(IconIdx), &ExtRead, NULL);

                SIZE_T ToRead = (IconPathSize - 1 < MAX_PATH) ? (IconPathSize - 1) : MAX_PATH;
                ReadFile(hFile, pIconPathOut, (DWORD)ToRead, &ExtRead, NULL);
                pIconPathOut[ToRead] = '\0';

                /* Jika masih ada sisa byte di blok ini, lewati */
                ULONG Consumed = sizeof(IconIdx) + (ULONG)ToRead;
                if (PayloadSize > Consumed)
                {
                    SetFilePointer(hFile, (LONG)(PayloadSize - Consumed), NULL, FILE_CURRENT);
                }
            }
            else if (PayloadSize > 0)
            {
                /* Tag tidak dikenal (versi masa depan): skip aman! */
                SetFilePointer(hFile, (LONG)PayloadSize, NULL, FILE_CURRENT);
            }
        }
    }

    CloseHandle(hFile);
    return (pShortcut->TargetPath[0] != '\0');
}

static VOID
ExpStartMenuRefreshItems(VOID)
{
    CHAR ProgramsDir[MAX_PATH] = "D1P1:/VeaOS/All Users/Start Menu/Programs";
    CHAR SearchPattern[MAX_PATH];
    WIN32_FIND_DATAA FindData;
    HANDLE hFind;
    HKEY hKey = NULL;

    gStartState.ItemCount = 0;

    if (RegOpenKeyExA(
        HKEY_LOCAL_MACHINE,
        "SOFTWARE/VeaTeam/VeaOS/CurrentVersion/Explorer/Shell Folders",
        0,
        KEY_READ,
        &hKey
    ) == ERROR_SUCCESS)
    {
        DWORD Size = sizeof(ProgramsDir);
        RegQueryValueExA(hKey, "Common Programs", NULL, NULL, (PBYTE)ProgramsDir, &Size);
        RegCloseKey(hKey);
    }

    RtlStringCbPrintfA(SearchPattern, sizeof(SearchPattern), "%s/*.vs", ProgramsDir);

    hFind = FindFirstFileA(SearchPattern, &FindData);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return;
    }

    do
    {
        if (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            continue;
        }

        if (gStartState.ItemCount >= EXP_MAX_START_ITEMS)
        {
            break;
        }

        CHAR FullVsPath[MAX_PATH];
        RtlStringCbPrintfA(FullVsPath, sizeof(FullVsPath), "%s/%s", ProgramsDir, FindData.cFileName);

        VEA_SHORTCUT Sc;
        if (ExpLoadVeaShortcut(FullVsPath, &Sc, NULL, 0))
        {
            PEXP_START_ITEM pItem = &gStartState.Items[gStartState.ItemCount++];

            RtlCopyMemory(pItem->DisplayName,
                          (Sc.DisplayName[0] != '\0') ? Sc.DisplayName : FindData.cFileName,
                          sizeof(pItem->DisplayName));
            RtlCopyMemory(pItem->TargetPath, Sc.TargetPath, sizeof(pItem->TargetPath));
            RtlCopyMemory(pItem->WorkingDir, Sc.WorkingDir, sizeof(pItem->WorkingDir));
            RtlCopyMemory(pItem->Arguments,  Sc.Arguments,  sizeof(pItem->Arguments));
        }
    }
    while (FindNextFileA(hFind, &FindData));

    FindClose(hFind);
}

static VOID
ExpStartMenuLaunchItem(
    IN INT Index
)
{
    if (Index < 0 || Index >= gStartState.ItemCount)
    {
        return;
    }

    EXP_START_ITEM Item = gStartState.Items[Index];
    ExpStartMenuHide();

    CHAR CmdLine[MAX_PATH + 196];
    if (Item.Arguments[0] != '\0')
    {
        RtlStringCbPrintfA(CmdLine, sizeof(CmdLine), "%s %s", Item.TargetPath, Item.Arguments);
    }
    else
    {
        RtlStringCbPrintfA(CmdLine, sizeof(CmdLine), "%s", Item.TargetPath);
    }

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    RtlZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    RtlZeroMemory(&pi, sizeof(pi));

    if (CreateProcessA(
            Item.TargetPath,
            CmdLine,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            (Item.WorkingDir[0] != '\0') ? Item.WorkingDir : NULL,
            &si,
            &pi))
    {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static
LRESULT
CALLBACK
ExpStartMenuWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_PAINT:
            ExpStartMenuOnPaint(hWnd);
            return 0;

        case WM_ACTIVATE:
            /* Otomatis nutup kalau user klik area desktop atau window lain */
            if (LOWORD(wParam) == WA_INACTIVE && gStartState.IsOpen)
            {
                ExpStartMenuHide();
            }
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE && gStartState.IsOpen)
            {
                ExpStartMenuHide();
                return 0;
            }
            else if (wParam == VK_LWIN || wParam == VK_RWIN)
            {
                ExpStartMenuToggle(hWnd);
            }
            break;

        case WM_MOUSEMOVE:
        {
            POINT pt;
            pt.x = (SHORT)LOWORD(lParam);
            pt.y = (SHORT)HIWORD(lParam);

            RECT rc;
            GetClientRect(hWnd, &rc);

            INT NewHover = -1;
            for (INT i = 0; i < gStartState.ItemCount; i++)
            {
                RECT ItemRc;
                if (ExpStartMenuGetItemRect(i, &rc, &ItemRc) && PtInRect(&ItemRc, pt))
                {
                    NewHover = i;
                    break;
                }
            }

            if (NewHover != gStartState.HoverIndex)
            {
                gStartState.HoverIndex = NewHover;
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDOWN:
        {
            POINT pt;
            pt.x = (SHORT)LOWORD(lParam);
            pt.y = (SHORT)HIWORD(lParam);

            RECT rc;
            GetClientRect(hWnd, &rc);

            for (INT i = 0; i < gStartState.ItemCount; i++)
            {
                RECT ItemRc;
                if (ExpStartMenuGetItemRect(i, &rc, &ItemRc) && PtInRect(&ItemRc, pt))
                {
                    ExpStartMenuLaunchItem(i);
                    break;
                }
            }
            return 0;
        }

        case WM_CLOSE:
            ExpStartMenuHide();
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* PUBLIC *****************************************************************/

BOOL
ExpStartMenuInit(
    IN HINSTANCE hInstance,
    IN HWND      hTrayWnd
)
{
    RtlZeroMemory(&gStartState, sizeof(gStartState));
    gStartState.hTrayWnd = hTrayWnd;

    WNDCLASSEXA wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = ExpStartMenuWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = EXP_STARTMENU_CLASS;

    if (!RegisterClassExA(&wc))
    {
        return FALSE;
    }

    ExpStartMenuInitGdi(&gStartState);
    ExpStartMenuRefreshItems();

    /* Buat dalam keadaan tersembunyi (tanpa WS_VISIBLE), owner = hTrayWnd */
    gStartState.hWnd = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        EXP_STARTMENU_CLASS,
        "",
        WS_POPUP,
        0,
        0,
        EXP_STARTMENU_WIDTH,
        EXP_STARTMENU_HEIGHT,
        hTrayWnd,
        NULL,
        hInstance,
        NULL
    );

    return (gStartState.hWnd != NULL);
}

VOID
ExpStartMenuCleanup(
    VOID
)
{
    if (gStartState.hWnd)
    {
        DestroyWindow(gStartState.hWnd);
    }
    ExpStartMenuCleanupGdi(&gStartState);
}

VOID
ExpStartMenuHide(
    VOID
)
{
    if (!gStartState.hWnd || !gStartState.IsOpen)
    {
        return;
    }

    gStartState.IsOpen        = FALSE;
    gStartState.LastCloseTick = GetTickCount64();
    gStartState.HoverIndex    = -1;
    ShowWindow(gStartState.hWnd, SW_HIDE);
}

VOID
ExpStartMenuToggle(
    IN HWND hTrayWnd
)
{
    if (!gStartState.hWnd)
    {
        return;
    }

    /* Cegah langsung kebuka lagi kalau baru saja ketutup oleh klik tombol START */
    if (!gStartState.IsOpen && (GetTickCount64() - gStartState.LastCloseTick) < 150)
    {
        return;
    }

    if (gStartState.IsOpen)
    {
        ExpStartMenuHide();
        return;
    }

    RECT TrayRc;
    GetWindowRect(hTrayWnd, &TrayRc);

    INT PosX = 0;
    INT PosY = TrayRc.top - EXP_STARTMENU_HEIGHT;
    if (PosY < 0) PosY = 0;

    gStartState.IsOpen = TRUE;
    SetWindowPos(
        gStartState.hWnd,
        HWND_TOPMOST,
        PosX,
        PosY,
        EXP_STARTMENU_WIDTH,
        EXP_STARTMENU_HEIGHT,
        SWP_SHOWWINDOW
    );
    SetForegroundWindow(gStartState.hWnd);
    ExpStartMenuRefreshItems();
    InvalidateRect(gStartState.hWnd, NULL, FALSE);
}

/* EOF */