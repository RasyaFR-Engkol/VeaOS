/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : cabinet.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : File Explorer Browser Window (CabinetWClass)
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <explorer.h>


#define EXP_CABINET_CLASS       "CabinetWClass"
#define EXP_MAX_DIR_ENTRIES     64
#define EXP_ROW_HEIGHT          22
#define EXP_TOOLBAR_H           32
#define EXP_FILE_PREVIEW_MAX    16384

typedef struct _EXP_DIR_ITEM {
    CHAR  Name[MAX_PATH];
    BOOL  IsDirectory;
    ULONG FileSize;
} EXP_DIR_ITEM, *PEXP_DIR_ITEM;

typedef struct _EXP_CABINET_STATE {
    HWND         hWnd;
    CHAR         CurrentPath[MAX_PATH];
    INT          EntryCount;
    INT          SelectedIdx;
    EXP_DIR_ITEM Entries[EXP_MAX_DIR_ENTRIES];

    /* Buffer preview isi file */
    CHAR         PreviewTitle[MAX_PATH];
    CHAR         PreviewBuf[EXP_FILE_PREVIEW_MAX + 1];
    ULONG        PreviewLen;

    HBRUSH       hBgBrush;
    HBRUSH       hToolbarBrush;
    HBRUSH       hSelBrush;
    HBRUSH       hPreviewBgBrush;
    HPEN         hBorderPen;
} EXP_CABINET_STATE, *PEXP_CABINET_STATE;

static EXP_CABINET_STATE gCab;

/* PRIVATE ****************************************************************/

static VOID
ExpCabLoadFilePreview(
    IN PCSTR FullPath,
    IN PCSTR FileName
)
{
    RtlStringCchCopyA(gCab.PreviewTitle, sizeof(gCab.PreviewTitle), FileName);
    gCab.PreviewBuf[0] = '\0';
    gCab.PreviewLen    = 0;

    HANDLE hFile = CreateFileA(
        (PSTR)FullPath,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    if (hFile == INVALID_HANDLE_VALUE)
    {
        RtlStringCchCopyA(gCab.PreviewBuf, sizeof(gCab.PreviewBuf), "[Gagal membuka file]");
        gCab.PreviewLen = 20;
        return;
    }

    DWORD BytesRead = 0;
    if (ReadFile(hFile, gCab.PreviewBuf, EXP_FILE_PREVIEW_MAX, &BytesRead, NULL))
    {
        /* Sanitasi byte 0x00 (kalau file biner) supaya DrawTextA tetap tampil rapi */
        for (DWORD i = 0; i < BytesRead; i++)
        {
            if (gCab.PreviewBuf[i] == '\0')
            {
                gCab.PreviewBuf[i] = '.';
            }
        }
        gCab.PreviewBuf[BytesRead] = '\0';
        gCab.PreviewLen = BytesRead;
    }

    CloseHandle(hFile);
}

static VOID
ExpCabNavigateTo(
    IN PCSTR NewPath
)
{
    CHAR CleanPath[MAX_PATH];
    RtlStringCchCopyA(CleanPath, sizeof(CleanPath), NewPath);

    /* Pastikan diakhiri '/' (misal "D1P1:/VeaOS/") */
    SIZE_T Len = 0;
    while (CleanPath[Len] != '\0') Len++;
    if (Len > 0 && CleanPath[Len - 1] != '/' && Len + 1 < MAX_PATH)
    {
        CleanPath[Len]     = '/';
        CleanPath[Len + 1] = '\0';
    }

    RtlStringCchCopyA(gCab.CurrentPath, sizeof(gCab.CurrentPath), CleanPath);
    gCab.EntryCount  = 0;
    gCab.SelectedIdx = -1;

    /* Update Titlebar Window */
    CHAR WinTitle[MAX_PATH + 32];
    RtlStringCbPrintfA(WinTitle, sizeof(WinTitle), "File Explorer - %s", gCab.CurrentPath);
    SetWindowTextA(gCab.hWnd, WinTitle);

    /* Tambah entri "[..] Up" kalau bukan di root "D1P1:/" */
    if (Len > 6)
    {
        RtlStringCchCopyA(gCab.Entries[0].Name, MAX_PATH, "..");
        gCab.Entries[0].IsDirectory = TRUE;
        gCab.Entries[0].FileSize    = 0;
        gCab.EntryCount = 1;
    }

    CHAR Pattern[MAX_PATH];
    RtlStringCbPrintfA(Pattern, sizeof(Pattern), "%s*", gCab.CurrentPath);

    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(Pattern, &fd);
    if (hFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (fd.cFileName[0] == '\0') continue;
            if (fd.cFileName[0] == '.' && (fd.cFileName[1] == '\0' ||
               (fd.cFileName[1] == '.' && fd.cFileName[2] == '\0')))
            {
                continue;
            }

            if (gCab.EntryCount >= EXP_MAX_DIR_ENTRIES) break;

            PEXP_DIR_ITEM Item = &gCab.Entries[gCab.EntryCount++];
            RtlStringCchCopyA(Item->Name, MAX_PATH, fd.cFileName);
            Item->IsDirectory = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            Item->FileSize    = fd.nFileSizeLow;
        }
        while (FindNextFileA(hFind, &fd));

        FindClose(hFind);
    }

    InvalidateRect(gCab.hWnd, NULL, FALSE);
}

static VOID
ExpCabNavigateUp(VOID)
{
    CHAR Parent[MAX_PATH];
    RtlStringCchCopyA(Parent, sizeof(Parent), gCab.CurrentPath);

    SIZE_T Len = 0;
    while (Parent[Len] != '\0') Len++;

    /* Mundur melewati '/' terakhir, lalu cari '/' sebelumnya */
    if (Len <= 6) return; /* Sudah di "D1P1:/" */
    if (Parent[Len - 1] == '/') Len--;

    while (Len > 5 && Parent[Len - 1] != '/')
    {
        Len--;
    }
    Parent[Len] = '\0';
    ExpCabNavigateTo(Parent);
}

static VOID
ExpCabActivateEntry(
    IN INT Idx
)
{
    if (Idx < 0 || Idx >= gCab.EntryCount) return;

    PEXP_DIR_ITEM Item = &gCab.Entries[Idx];

    if (Item->IsDirectory)
    {
        if (Item->Name[0] == '.' && Item->Name[1] == '.' && Item->Name[2] == '\0')
        {
            ExpCabNavigateUp();
        }
        else
        {
            CHAR SubPath[MAX_PATH];
            RtlStringCbPrintfA(SubPath, sizeof(SubPath), "%s%s/", gCab.CurrentPath, Item->Name);
            ExpCabNavigateTo(SubPath);
        }
        return;
    }

    CHAR FullPath[MAX_PATH];
    RtlStringCbPrintfA(FullPath, sizeof(FullPath), "%s%s", gCab.CurrentPath, Item->Name);

    /* Jika .elf -> langsung eksekusi */
    SIZE_T NLen = 0;
    while (Item->Name[NLen] != '\0') NLen++;
    if (NLen >= 4 &&
        RtlUpperChar(Item->Name[NLen - 4]) == '.' &&
        RtlUpperChar(Item->Name[NLen - 3]) == 'E' &&
        RtlUpperChar(Item->Name[NLen - 2]) == 'L' &&
        RtlUpperChar(Item->Name[NLen - 1]) == 'F')
    {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        RtlZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        RtlZeroMemory(&pi, sizeof(pi));

        if (CreateProcessA(FullPath, FullPath, NULL, NULL, FALSE, 0, NULL, gCab.CurrentPath, &si, &pi))
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        return;
    }

    /* File lain (.txt, .c, .h, .ini, .vkey, dll) -> Baca & tampilkan di panel kanan! */
    ExpCabLoadFilePreview(FullPath, Item->Name);
    InvalidateRect(gCab.hWnd, NULL, FALSE);
}

static VOID
ExpCabOnPaint(
    IN HWND hWnd
)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hWnd, &ps);
    if (!hdc) return;

    RECT rc;
    GetClientRect(hWnd, &rc);

    INT SplitX = (rc.right * 45) / 100; /* Kiri 45% list file, Kanan 55% pembaca isi file */

    /* 1. Address Bar / Toolbar Atas */
    RECT BarRc = { 0, 0, rc.right, EXP_TOOLBAR_H };
    FillRect(hdc, &BarRc, gCab.hToolbarBrush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(20, 20, 20));
    RECT AddrRc = { 10, 4, rc.right - 10, EXP_TOOLBAR_H - 4 };
    DrawTextA(hdc, gCab.CurrentPath, -1, &AddrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 2. Panel Kiri: Daftar Folder & File */
    RECT LeftRc = { 0, EXP_TOOLBAR_H, SplitX, rc.bottom };
    FillRect(hdc, &LeftRc, gCab.hBgBrush);

    for (INT i = 0; i < gCab.EntryCount; i++)
    {
        INT Y0 = EXP_TOOLBAR_H + 4 + (i * EXP_ROW_HEIGHT);
        if (Y0 + EXP_ROW_HEIGHT > rc.bottom) break;

        RECT RowRc = { 4, Y0, SplitX - 4, Y0 + EXP_ROW_HEIGHT };
        if (i == gCab.SelectedIdx)
        {
            FillRect(hdc, &RowRc, gCab.hSelBrush);
            SetTextColor(hdc, RGB(255, 255, 255));
        }
        else
        {
            SetTextColor(hdc, gCab.Entries[i].IsDirectory ? RGB(18, 78, 180) : RGB(24, 24, 24));
        }

        CHAR Line[MAX_PATH + 32];
        if (gCab.Entries[i].IsDirectory)
        {
            RtlStringCbPrintfA(Line, sizeof(Line), "[DIR] %s", gCab.Entries[i].Name);
        }
        else
        {
            RtlStringCbPrintfA(Line, sizeof(Line), "      %s (%lu B)",
                               gCab.Entries[i].Name, gCab.Entries[i].FileSize);
        }

        RECT TextRc = RowRc;
        TextRc.left += 6;
        DrawTextA(hdc, Line, -1, &TextRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    /* 3. Panel Kanan: File Reader / Content Viewer */
    RECT RightRc = { SplitX, EXP_TOOLBAR_H, rc.right, rc.bottom };
    FillRect(hdc, &RightRc, gCab.hPreviewBgBrush);

    HPEN hOldPen = (HPEN)SelectObject(hdc, gCab.hBorderPen);
    MoveToEx(hdc, 0, EXP_TOOLBAR_H, NULL);
    LineTo(hdc, rc.right, EXP_TOOLBAR_H);
    MoveToEx(hdc, SplitX, EXP_TOOLBAR_H, NULL);
    LineTo(hdc, SplitX, rc.bottom);
    SelectObject(hdc, hOldPen);

    if (gCab.PreviewTitle[0] != '\0')
    {
        SetTextColor(hdc, RGB(25, 82, 185));
        RECT HeadRc = { SplitX + 10, EXP_TOOLBAR_H + 6, rc.right - 10, EXP_TOOLBAR_H + 26 };
        DrawTextA(hdc, gCab.PreviewTitle, -1, &HeadRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetTextColor(hdc, RGB(30, 30, 30));
        RECT BodyRc = { SplitX + 10, EXP_TOOLBAR_H + 30, rc.right - 10, rc.bottom - 8 };
        DrawTextA(hdc, gCab.PreviewBuf, -1, &BodyRc, DT_LEFT | DT_TOP | DT_WORDBREAK);
    }

    EndPaint(hWnd, &ps);
}

static
LRESULT
CALLBACK
ExpCabinetWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_PAINT:
            ExpCabOnPaint(hWnd);
            return 0;

        case WM_LBUTTONDOWN:
        {
            POINT pt;
            pt.x = (SHORT)LOWORD(lParam);
            pt.y = (SHORT)HIWORD(lParam);

            RECT rc;
            GetClientRect(hWnd, &rc);
            INT SplitX = (rc.right * 45) / 100;

            if (pt.x < SplitX && pt.y >= EXP_TOOLBAR_H + 4)
            {
                INT Idx = (pt.y - (EXP_TOOLBAR_H + 4)) / EXP_ROW_HEIGHT;
                if (Idx >= 0 && Idx < gCab.EntryCount)
                {
                    gCab.SelectedIdx = Idx;
                    ExpCabActivateEntry(Idx);
                }
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_BACK)
            {
                ExpCabNavigateUp();
                return 0;
            }
            break;

        case WM_DESTROY:
            if (gCab.hBgBrush)        DeleteObject(gCab.hBgBrush);
            if (gCab.hToolbarBrush)   DeleteObject(gCab.hToolbarBrush);
            if (gCab.hSelBrush)       DeleteObject(gCab.hSelBrush);
            if (gCab.hPreviewBgBrush) DeleteObject(gCab.hPreviewBgBrush);
            if (gCab.hBorderPen)      DeleteObject(gCab.hBorderPen);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* PUBLIC *****************************************************************/

HWND
VEAPI
ExpCreateBrowserWindow(
    IN HINSTANCE hInstance,
    IN PCSTR     pszInitialPath
)
{
    RtlZeroMemory(&gCab, sizeof(gCab));

    WNDCLASSEXA wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = ExpCabinetWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = EXP_CABINET_CLASS;

    if (!RegisterClassExA(&wc))
    {
        return NULL;
    }

    gCab.hBgBrush        = CreateSolidBrush(RGB(255, 255, 255));
    gCab.hToolbarBrush   = CreateSolidBrush(RGB(236, 233, 216));
    gCab.hSelBrush       = CreateSolidBrush(RGB(49, 106, 197));
    gCab.hPreviewBgBrush = CreateSolidBrush(RGB(248, 250, 253));
    gCab.hBorderPen      = CreatePen(PS_SOLID, 1, RGB(172, 168, 153));

    gCab.hWnd = CreateWindowExA(
        WS_EX_APPWINDOW,
        EXP_CABINET_CLASS,
        "File Explorer",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        80,
        50,
        640,
        420,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!gCab.hWnd)
    {
        return NULL;
    }

    ExpCabNavigateTo((pszInitialPath && pszInitialPath[0] != '\0') ? pszInitialPath : "D1P1:/");
    ShowWindow(gCab.hWnd, SW_SHOW);
    return gCab.hWnd;
}

/* EOF */