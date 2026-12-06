/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : dialog.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Dialog code
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi_priv.h>
#include <psdk/kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file dialog.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define MAX_ACTIVE_DIALOGS  32

#define DLG_POOL_TAG        0x676C6455  /* 'Udlg' */

#define DLG_ALLOC(Size)     HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (Size))
#define DLG_FREE(Ptr)       HeapFree(GetProcessHeap(), 0, (Ptr))

typedef struct _DIALOG_STATE
{
    LIST_ENTRY ListEntry;
    HWND       hDlg;
    DLGPROC    lpfnDlgProc;
    INT_PTR    MsgResult;
    INT_PTR    EndResult;
    BOOLEAN    Ended;
    BOOLEAN    IsModal;
    WORD       DefId;
    LONG_PTR   UserData;
} DIALOG_STATE, *PDIALOG_STATE;

static LIST_ENTRY gDialogListHead;
static BOOLEAN    gDialogListInitialized = FALSE;

/* PRIVATE ****************************************************************/

static HWND
DlgGetNextTabItem(
    IN HWND    hDlg,
    IN HWND    hCurrent,
    IN BOOLEAN Previous
)
{
    HWND Items[64];
    INT  Count = 0;
    INT  CurIdx = -1;

    HWND hChild = GetWindow(hDlg, GW_CHILD);
    while (hChild && Count < 64)
    {
        LONG Style = GetWindowLongA(hChild, GWL_STYLE);
        if ((Style & WS_TABSTOP) && (Style & WS_VISIBLE) && !(Style & WS_DISABLED))
        {
            if (hChild == hCurrent) CurIdx = Count;
            Items[Count++] = hChild;
        }
        hChild = GetWindow(hChild, GW_HWNDNEXT);
    }

    if (Count == 0) return NULL;
    if (CurIdx < 0) return Previous ? Items[Count - 1] : Items[0];

    if (Previous)
    {
        return Items[(CurIdx - 1 + Count) % Count];
    }
    return Items[(CurIdx + 1) % Count];
}

static VOID
DlgEnsureListInitialized(VOID)
{
    if (!gDialogListInitialized)
    {
        InitializeListHead(&gDialogListHead);
        gDialogListInitialized = TRUE;
    }
}

static PDIALOG_STATE
DlgAllocateState(
    IN HWND hDlg
)
{
    DlgEnsureListInitialized();

    PDIALOG_STATE St = (PDIALOG_STATE)DLG_ALLOC(sizeof(DIALOG_STATE));
    if (!St)
    {
        return NULL;
    }

    RtlZeroMemory(St, sizeof(DIALOG_STATE));
    St->hDlg  = hDlg;
    St->DefId = IDOK;

    InsertTailList(&gDialogListHead, &St->ListEntry);
    return St;
}

static PDIALOG_STATE
DlgFindState(
    IN HWND hDlg
)
{
    if (!hDlg || !gDialogListInitialized)
    {
        return NULL;
    }

    for (PLIST_ENTRY Entry = gDialogListHead.Flink;
         Entry != &gDialogListHead;
         Entry = Entry->Flink)
    {
        PDIALOG_STATE St = CONTAINING_RECORD(Entry, DIALOG_STATE, ListEntry);
        if (St->hDlg == hDlg)
        {
            return St;
        }
    }

    return NULL;
}

static VOID
DlgFreeState(
    IN HWND hDlg
)
{
    PDIALOG_STATE St = DlgFindState(hDlg);
    if (St)
    {
        RemoveEntryList(&St->ListEntry);
        DLG_FREE(St);
    }
}

static VOID
DlgGetBaseUnits(
    OUT PINT OutBaseX,
    OUT PINT OutBaseY
)
{
    ULONG W = 0, H = 0;
    VeaGdiGetTextExtent("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", &W, &H);
    *OutBaseX = (W > 0) ? (INT)((W / 26 + 1) / 2) : 6;
    *OutBaseY = (H > 0) ? (INT)H : 14;
}

static CONST WORD *
DlgReadSzOrOrd(
    IN  CONST WORD *Ptr,
    OUT PSTR        OutAnsi,
    IN  ULONG       MaxOut,
    OUT PWORD       OutOrdinal
)
{
    if (OutAnsi && MaxOut > 0) OutAnsi[0] = '\0';
    if (OutOrdinal) *OutOrdinal = 0;

    if (*Ptr == 0x0000)
    {
        return Ptr + 1;
    }

    if (*Ptr == 0xFFFF)
    {
        Ptr++;
        if (OutOrdinal) *OutOrdinal = *Ptr;
        return Ptr + 1;
    }

    ULONG Len = 0;
    while (*Ptr != 0x0000)
    {
        if (OutAnsi && Len + 1 < MaxOut)
        {
            OutAnsi[Len++] = (CHAR)(*Ptr & 0xFF);
        }
        Ptr++;
    }
    if (OutAnsi && MaxOut > 0)
    {
        OutAnsi[Len] = '\0';
    }
    return Ptr + 1;
}

static PCSTR
DlgResolveAtomClass(
    IN WORD Ordinal
)
{
    switch (Ordinal)
    {
        case 0x0080: return "BUTTON";
        case 0x0081: return "EDIT";
        case 0x0082: return "STATIC";
        case 0x0083: return "LISTBOX";
        case 0x0084: return "SCROLLBAR";
        case 0x0085: return "COMBOBOX";
        default:     return "STATIC";
    }
}

/* PUBLIC *****************************************************************/

BOOL
MapDialogRect(
    IN     HWND   hDlg,
    IN OUT LPRECT lpRect
)
{
    UNREFERENCED_PARAMETER(hDlg);
    if (!lpRect) return FALSE;

    INT BaseX = 6, BaseY = 14;
    DlgGetBaseUnits(&BaseX, &BaseY);

    lpRect->left   = (lpRect->left   * BaseX) / 4;
    lpRect->right  = (lpRect->right  * BaseX) / 4;
    lpRect->top    = (lpRect->top    * BaseY) / 8;
    lpRect->bottom = (lpRect->bottom * BaseY) / 8;
    return TRUE;
}

BOOL
EndDialog(
    HWND    hDlg,
    INT_PTR nResult
)
{
    PDIALOG_STATE St = DlgFindState(hDlg);
    if (!St)
    {
        return FALSE;
    }

    St->EndResult = nResult;
    St->Ended     = TRUE;

    if (!St->IsModal)
    {
        DestroyWindow(hDlg);
    }
    else
    {
        PostMessageA(hDlg, WM_NULL, 0, 0);
    }

    return TRUE;
}

INT
GetDlgCtrlID(
    IN HWND hWnd
)
{
    if (!hWnd)
    {
        return 0;
    }
    return (INT)GetWindowLongA(hWnd, GWL_ID);
}

HWND
GetDlgItem(
    IN HWND hDlg,
    IN INT  nIDDlgItem
)
{
    if (!hDlg)
    {
        return NULL;
    }

    HWND hChild = GetWindow(hDlg, GW_CHILD);
    while (hChild != NULL)
    {
        if ((INT)GetWindowLongA(hChild, GWL_ID) == nIDDlgItem)
        {
            return hChild;
        }
        hChild = GetWindow(hChild, GW_HWNDNEXT);
    }

    return NULL;
}

LRESULT
SendDlgItemMessageA(
    IN HWND   hDlg,
    IN INT    nIDDlgItem,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    HWND hCtrl = GetDlgItem(hDlg, nIDDlgItem);
    if (!hCtrl)
    {
        return 0;
    }
    return SendMessageA(hCtrl, Msg, wParam, lParam);
}

BOOL
SetDlgItemTextA(
    IN HWND  hDlg,
    IN INT   nIDDlgItem,
    IN PCSTR lpString
)
{
    HWND hCtrl = GetDlgItem(hDlg, nIDDlgItem);
    if (!hCtrl)
    {
        return FALSE;
    }
    return SetWindowTextA(hCtrl, (PSTR)lpString);
}

UINT
GetDlgItemTextA(
    IN  HWND hDlg,
    IN  INT  nIDDlgItem,
    OUT PSTR lpString,
    IN  INT  cchMax
)
{
    if (!lpString || cchMax <= 0)
    {
        return 0;
    }

    HWND hCtrl = GetDlgItem(hDlg, nIDDlgItem);
    if (!hCtrl)
    {
        lpString[0] = '\0';
        return 0;
    }

    return (UINT)GetWindowTextA(hCtrl, lpString, cchMax);
}

BOOL
SetDlgItemInt(
    IN HWND hDlg,
    IN INT  nIDDlgItem,
    IN UINT uValue,
    IN BOOL bSigned
)
{
    CHAR Buf[32];
    if (bSigned)
    {
        RtlStringCbPrintfA(Buf, sizeof(Buf), "%d", (INT)uValue);
    }
    else
    {
        RtlStringCbPrintfA(Buf, sizeof(Buf), "%u", uValue);
    }
    return SetDlgItemTextA(hDlg, nIDDlgItem, Buf);
}

UINT
GetDlgItemInt(
    IN  HWND  hDlg,
    IN  INT   nIDDlgItem,
    OUT PBOOL lpTranslated,
    IN  BOOL  bSigned
)
{
    if (lpTranslated)
    {
        *lpTranslated = FALSE;
    }

    CHAR Buf[64];
    if (GetDlgItemTextA(hDlg, nIDDlgItem, Buf, sizeof(Buf)) == 0)
    {
        return 0;
    }

    PCSTR p = Buf;
    while (*p == ' ' || *p == '\t') p++;

    BOOLEAN Neg = FALSE;
    if (*p == '-')
    {
        if (!bSigned) return 0;
        Neg = TRUE;
        p++;
    }
    else if (*p == '+')
    {
        p++;
    }

    if (*p < '0' || *p > '9')
    {
        return 0;
    }

    UINT Val = 0;
    while (*p >= '0' && *p <= '9')
    {
        Val = (Val * 10) + (UINT)(*p - '0');
        p++;
    }

    if (lpTranslated)
    {
        *lpTranslated = TRUE;
    }

    return Neg ? (UINT)(-(INT)Val) : Val;
}

BOOL
IsDialogMessageA(
    IN HWND  hDlg,
    IN LPMSG lpMsg
)
{
    if (!hDlg || !lpMsg)
    {
        return FALSE;
    }

    if (lpMsg->hwnd != hDlg && !IsChild(hDlg, lpMsg->hwnd))
    {
        return FALSE;
    }

    if (lpMsg->message == WM_KEYDOWN)
    {
        switch (lpMsg->wParam)
        {
            case VK_TAB:
            {
                BOOLEAN ShiftDown = ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                HWND hNext = DlgGetNextTabItem(hDlg, GetFocus(), ShiftDown);
                if (hNext)
                {
                    SetFocus(hNext);
                }
                return TRUE;
            }

            case VK_RETURN:
            {
                LRESULT DefRes = SendMessageA(hDlg, DM_GETDEFID, 0, 0);
                WORD DefId = (HIWORD(DefRes) == DC_HASDEFID) ? LOWORD(DefRes) : IDOK;
                HWND hDefBtn = GetDlgItem(hDlg, DefId);
                if (hDefBtn && !(GetWindowLongA(hDefBtn, GWL_STYLE) & WS_DISABLED))
                {
                    SendMessageA(hDlg, WM_COMMAND, MAKEWPARAM(DefId, BN_CLICKED), (LPARAM)hDefBtn);
                }
                return TRUE;
            }

            case VK_ESCAPE:
            {
                HWND hCancel = GetDlgItem(hDlg, IDCANCEL);
                if (hCancel && !(GetWindowLongA(hCancel, GWL_STYLE) & WS_DISABLED))
                {
                    SendMessageA(hDlg, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)hCancel);
                }
                else
                {
                    SendMessageA(hDlg, WM_CLOSE, 0, 0);
                }
                return TRUE;
            }
        }
    }

    TranslateMessage(lpMsg);
    DispatchMessageA(lpMsg);
    return TRUE;
}

BOOL
CheckDlgButton(
    IN HWND hDlg,
    IN INT  nIDButton,
    IN UINT uCheck
)
{
    HWND hCtrl = GetDlgItem(hDlg, nIDButton);
    if (!hCtrl) return FALSE;
    SendMessageA(hCtrl, BM_SETCHECK, (WPARAM)uCheck, 0);
    return TRUE;
}

UINT
IsDlgButtonChecked(
    IN HWND hDlg,
    IN INT  nIDButton
)
{
    HWND hCtrl = GetDlgItem(hDlg, nIDButton);
    if (!hCtrl) return 0;
    return (UINT)SendMessageA(hCtrl, BM_GETCHECK, 0, 0);
}

LRESULT
CALLBACK
DefDlgProcA(
    HWND   hDlg,
    UINT   Msg,
    WPARAM wParam,
    LPARAM lParam
)
{
    PDIALOG_STATE St = DlgFindState(hDlg);

    if (St && St->lpfnDlgProc && Msg != WM_NCCREATE && Msg != WM_CREATE && Msg != WM_NCDESTROY)
    {
        St->MsgResult = 0;
        INT_PTR Handled = St->lpfnDlgProc(hDlg, Msg, wParam, lParam);
        if (Handled)
        {
            /* Untuk pesan tertentu (misal WM_CTLCOLOR*), return value langsung dari DlgProc */
            if (Msg == WM_CTLCOLORSTATIC || Msg == WM_CTLCOLOREDIT ||
                Msg == WM_CTLCOLORBTN    || Msg == WM_CTLCOLORDLG  ||
                Msg == WM_INITDIALOG)
            {
                return (LRESULT)Handled;
            }
            return (LRESULT)St->MsgResult;
        }
    }

    switch (Msg)
    {
        case WM_ERASEBKGND:
        {
            RECT rc;
            GetClientRect(hDlg, &rc);
            /* Warna abu-abu klasik dialog (#D4D0C8 / LTGRAY_BRUSH) */
            FillRect((HDC)wParam, &rc, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
            return 1;
        }

        case WM_CLOSE:
        {
            HWND hCancel = GetDlgItem(hDlg, IDCANCEL);
            if (hCancel)
            {
                SendMessageA(hDlg, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)hCancel);
            }
            else
            {
                EndDialog(hDlg, IDCANCEL);
            }
            return 0;
        }

        case DM_GETDEFID:
            if (St && St->DefId != 0)
            {
                return MAKELRESULT(St->DefId, DC_HASDEFID);
            }
            return 0;

        case DM_SETDEFID:
            if (St)
            {
                St->DefId = (WORD)wParam;
                return TRUE;
            }
            return FALSE;

        case WM_NCDESTROY:
            DlgFreeState(hDlg);
            return 0;
    }

    return DefWindowProcA(hDlg, Msg, wParam, lParam);
}

HWND
CreateDialogIndirectParamA(
    IN HINSTANCE      hInstance,
    IN LPCDLGTEMPLATE lpTemplate,
    IN HWND           hWndParent,
    IN DLGPROC        lpDialogFunc,
    IN LPARAM         dwInitParam
)
{
    if (!lpTemplate)
    {
        return NULL;
    }

    INT BaseX = 6, BaseY = 14;
    DlgGetBaseUnits(&BaseX, &BaseY);

    CONST WORD *Ptr = (CONST WORD *)(lpTemplate + 1);
    CHAR ClassBuf[64];
    CHAR TitleBuf[256];
    WORD ClassOrd = 0;

    /* 1. Lewati Menu, baca Class & Title dialog */
    Ptr = DlgReadSzOrOrd(Ptr, NULL, 0, NULL);
    Ptr = DlgReadSzOrOrd(Ptr, ClassBuf, sizeof(ClassBuf), &ClassOrd);
    Ptr = DlgReadSzOrOrd(Ptr, TitleBuf, sizeof(TitleBuf), NULL);

    /* 2. Jika DS_SETFONT aktif, lewati pointsize (WORD) + typeface (WCHAR[]) */
    if (lpTemplate->style & DS_SETFONT)
    {
        Ptr++; /* pointsize */
        Ptr = DlgReadSzOrOrd(Ptr, NULL, 0, NULL);
    }

    PCSTR DlgClass = (ClassBuf[0] != '\0') ? ClassBuf : WC_DIALOG;

    INT ClientW = (lpTemplate->cx * BaseX) / 4;
    INT ClientH = (lpTemplate->cy * BaseY) / 8;
    INT WinW    = ClientW + 8;
    INT WinH    = (lpTemplate->style & WS_CAPTION) ? (ClientH + 30) : (ClientH + 8);
    INT PosX    = (lpTemplate->x * BaseX) / 4;
    INT PosY    = (lpTemplate->y * BaseY) / 8;

    if ((lpTemplate->style & DS_CENTER) && hWndParent)
    {
        RECT rcOwner;
        if (GetWindowRect(hWndParent, &rcOwner))
        {
            PosX = rcOwner.left + ((rcOwner.right - rcOwner.left) - WinW) / 2;
            PosY = rcOwner.top  + ((rcOwner.bottom - rcOwner.top) - WinH) / 2;
            if (PosX < 0) PosX = 0;
            if (PosY < 0) PosY = 0;
        }
    }

    /* Buat top-level dialog dalam keadaan hidden dulu sampai semua child selesai dibuat */
    DWORD CreateStyle = lpTemplate->style & ~WS_VISIBLE;

    HWND hDlg = CreateWindowExA(
        lpTemplate->dwExtendedStyle,
        DlgClass,
        TitleBuf,
        CreateStyle,
        PosX,
        PosY,
        WinW,
        WinH,
        hWndParent,
        NULL,
        hInstance,
        NULL
    );

    if (!hDlg)
    {
        return NULL;
    }

    PDIALOG_STATE St = DlgAllocateState(hDlg);
    if (!St)
    {
        DestroyWindow(hDlg);
        return NULL;
    }

    St->lpfnDlgProc = lpDialogFunc;

    /* 3. Spawn semua child control dari DLGITEMTEMPLATE */
    HWND hFirstTabStop = NULL;

    for (WORD i = 0; i < lpTemplate->cdit; i++)
    {
        /* Setiap DLGITEMTEMPLATE wajib aligned ke batas DWORD (4-byte) */
        ULONG_PTR Addr = (ULONG_PTR)Ptr;
        Addr = (Addr + 3) & ~(ULONG_PTR)3;
        LPCDLGITEMTEMPLATE Item = (LPCDLGITEMTEMPLATE)Addr;

        Ptr = (CONST WORD *)(Item + 1);

        CHAR ItemClass[64];
        CHAR ItemText[256];
        WORD ItemClassOrd = 0;
        WORD ItemTextOrd  = 0;

        Ptr = DlgReadSzOrOrd(Ptr, ItemClass, sizeof(ItemClass), &ItemClassOrd);
        Ptr = DlgReadSzOrOrd(Ptr, ItemText, sizeof(ItemText), &ItemTextOrd);

        /* Lewati creation data (WORD byte count + payload) */
        WORD ExtraBytes = *Ptr++;
        Ptr = (CONST WORD *)((CONST UCHAR *)Ptr + ExtraBytes);

        PCSTR CtrlClass = (ItemClass[0] != '\0')
                          ? ItemClass
                          : DlgResolveAtomClass(ItemClassOrd);

        INT Cx = (Item->x  * BaseX) / 4;
        INT Cy = (Item->y  * BaseY) / 8;
        INT Cw = (Item->cx * BaseX) / 4;
        INT Ch = (Item->cy * BaseY) / 8;

        HWND hCtrl = CreateWindowExA(
            Item->dwExtendedStyle,
            CtrlClass,
            ItemText,
            Item->style | WS_CHILD,
            Cx, Cy, Cw, Ch,
            hDlg,
            (HMENU)(ULONG_PTR)Item->id,
            hInstance,
            NULL
        );

        if (hCtrl && !hFirstTabStop && (Item->style & WS_TABSTOP))
        {
            hFirstTabStop = hCtrl;
        }
    }

    /* 4. Kirim WM_INITDIALOG; jika return TRUE, fokus otomatis ke kontrol WS_TABSTOP pertama */
    BOOL SetDefaultFocus = TRUE;
    if (lpDialogFunc)
    {
        SetDefaultFocus = (BOOL)lpDialogFunc(hDlg, WM_INITDIALOG, (WPARAM)hFirstTabStop, dwInitParam);
    }

    if (SetDefaultFocus && hFirstTabStop)
    {
        SetFocus(hFirstTabStop);
    }

    if (lpTemplate->style & WS_VISIBLE)
    {
        ShowWindow(hDlg, SW_SHOW);
        UpdateWindow(hDlg);
    }

    return hDlg;
}

INT_PTR
DialogBoxIndirectParamA(
    IN HINSTANCE      hInstance,
    IN LPCDLGTEMPLATE hDialogTemplate,
    IN HWND           hWndParent,
    IN DLGPROC        lpDialogFunc,
    IN LPARAM         dwInitParam
)
{
    HWND hDlg = CreateDialogIndirectParamA(
        hInstance,
        hDialogTemplate,
        hWndParent,
        lpDialogFunc,
        dwInitParam
    );

    if (!hDlg)
    {
        return -1;
    }

    PDIALOG_STATE St = DlgFindState(hDlg);
    if (!St)
    {
        DestroyWindow(hDlg);
        return -1;
    }

    St->IsModal = TRUE;

    BOOLEAN OwnerWasDisabled = FALSE;
    if (hWndParent)
    {
        OwnerWasDisabled = EnableWindow(hWndParent, FALSE);
    }

    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);

    MSG Msg;
    while (!St->Ended && GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        if (!IsDialogMessageA(hDlg, &Msg))
        {
            TranslateMessage(&Msg);
            DispatchMessageA(&Msg);
        }
    }

    INT_PTR Result = St->EndResult;

    if (hWndParent && !OwnerWasDisabled)
    {
        EnableWindow(hWndParent, TRUE);
    }

    DestroyWindow(hDlg);
    return Result;
}

/* EOF */