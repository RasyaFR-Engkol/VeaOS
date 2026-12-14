/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : menu.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : HMENU
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include <userapi_priv.h>
#include "gdiapi.h"

/* Revision History ------------------------------------------------------
 * DATE       : 11-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file menu.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define CLR_MENU_BG             RGB(212, 208, 200)
#define CLR_MENU_HILITE         RGB(10, 36, 106)
#define CLR_MENU_TEXT           RGB(0, 0, 0)
#define CLR_MENU_HILITE_TEXT    RGB(255, 255, 255)
#define CLR_MENU_GRAY_TEXT      RGB(128, 128, 128)
#define CLR_3D_LIGHT            RGB(255, 255, 255)
#define CLR_3D_SHADOW           RGB(128, 128, 128)
#define CLR_3D_DKSHADOW         RGB(64, 64, 64)

typedef struct _MENU_POPUP_STATE
{
    HMENU       hMenu;
    HWND        hWndOwner;
    HWND        hParentPopup;
    RECT        ParentItemRect;
    INT         SelectedIndex;
    INT         ItemCount;
    MENU_ITEM   Items[64];          /* Cache item + ItemRect hasil hitung layout */
    CHAR        TextPool[64][128];  /* Buffer teks lokal per item */
    BOOL        Done;
    BOOL        DismissedOutside;
    UINT        ChosenCmd;
} MENU_POPUP_STATE, *PMENU_POPUP_STATE;

static HMENU gActiveBarMenu  = NULL;
static INT   gActiveBarIndex = -1;

static
BOOL
MenupTrackPopupMenu(
    IN HMENU        hMenu,
    IN UINT         uFlags,
    IN INT          x,
    IN INT          y,
    IN HWND         hWndOwner,
    IN HWND         hParentPopup,
    IN const RECT  *ParentItemRect,
    OUT BOOL       *DismissedOutside
);

/* PRIVATE ****************************************************************/

static VOID
MenupDrawRaisedFrame(
    IN HDC         hdc,
    IN const RECT *rc
)
{
    HPEN hLight  = CreatePen(PS_SOLID, 1, CLR_3D_LIGHT);
    HPEN hShadow = CreatePen(PS_SOLID, 1, CLR_3D_SHADOW);
    HPEN hDark   = CreatePen(PS_SOLID, 1, CLR_3D_DKSHADOW);
    HPEN hOld    = (HPEN)SelectObject(hdc, hLight);

    /* Outer top-left (putih) */
    MoveToEx(hdc, rc->left, rc->bottom - 1, NULL);
    LineTo(hdc, rc->left, rc->top);
    LineTo(hdc, rc->right - 1, rc->top);

    /* Outer bottom-right (dark shadow) */
    SelectObject(hdc, hDark);
    MoveToEx(hdc, rc->right - 1, rc->top, NULL);
    LineTo(hdc, rc->right - 1, rc->bottom - 1);
    LineTo(hdc, rc->left, rc->bottom - 1);

    /* Inner bottom-right (shadow) */
    SelectObject(hdc, hShadow);
    MoveToEx(hdc, rc->right - 2, rc->top + 1, NULL);
    LineTo(hdc, rc->right - 2, rc->bottom - 2);
    LineTo(hdc, rc->left + 1, rc->bottom - 2);

    SelectObject(hdc, hOld);
    DeleteObject(hLight);
    DeleteObject(hShadow);
    DeleteObject(hDark);
}

static VOID
MenupPaint(
    IN HWND              hWnd,
    IN PMENU_POPUP_STATE State
)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hWnd, &ps);

    RECT rcClient;
    GetClientRect(hWnd, &rcClient);

    /* 1. Background abu-abu klasik + frame 3D */
    HBRUSH hBgBrush = CreateSolidBrush(CLR_MENU_BG);
    FillRect(hdc, &rcClient, hBgBrush);
    DeleteObject(hBgBrush);
    MenupDrawRaisedFrame(hdc, &rcClient);

    if (!State)
    {
        EndPaint(hWnd, &ps);
        return;
    }

    HBRUSH hSelBrush = CreateSolidBrush(CLR_MENU_HILITE);
    HPEN   hSepDark  = CreatePen(PS_SOLID, 1, CLR_3D_SHADOW);
    HPEN   hSepLight = CreatePen(PS_SOLID, 1, CLR_3D_LIGHT);

    SetBkMode(hdc, TRANSPARENT);

    for (INT i = 0; i < State->ItemCount; i++)
    {
        PMENU_ITEM Item = &State->Items[i];
        RECT rcItem = Item->ItemRect;

        /* Separator horizontal 3D etched */
        if (Item->Flags & MF_SEPARATOR)
        {
            INT midY = (rcItem.top + rcItem.bottom) / 2;
            HPEN hOldPen = (HPEN)SelectObject(hdc, hSepDark);
            MoveToEx(hdc, rcItem.left + 2, midY - 1, NULL);
            LineTo(hdc, rcItem.right - 2, midY - 1);

            SelectObject(hdc, hSepLight);
            MoveToEx(hdc, rcItem.left + 2, midY, NULL);
            LineTo(hdc, rcItem.right - 2, midY);
            SelectObject(hdc, hOldPen);
            continue;
        }

        BOOL IsDisabled = ((Item->Flags & (MF_GRAYED | MF_DISABLED)) != 0);
        BOOL IsSelected = (i == State->SelectedIndex) && !IsDisabled;

        if (IsSelected)
        {
            FillRect(hdc, &rcItem, hSelBrush);
            SetTextColor(hdc, CLR_MENU_HILITE_TEXT);
        }
        else if (IsDisabled)
        {
            SetTextColor(hdc, CLR_MENU_GRAY_TEXT);
        }
        else
        {
            SetTextColor(hdc, CLR_MENU_TEXT);
        }

        /* Gutter kiri: Ikon atau tanda centang (MF_CHECKED) */
        if (Item->hIcon)
        {
            DrawIcon(hdc, rcItem.left + 3, rcItem.top + 2, Item->hIcon);
        }
        else if (Item->Flags & MF_CHECKED)
        {
            RECT rcChk = { rcItem.left + 4, rcItem.top, rcItem.left + MENU_GUTTER_W, rcItem.bottom };
            DrawTextA(hdc, "v", 1, &rcChk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        /* Label teks item */
        if (Item->Text && Item->TextLen > 0)
        {
            RECT rcTxt = {
                rcItem.left + MENU_GUTTER_W,
                rcItem.top,
                rcItem.right - MENU_ARROW_W,
                rcItem.bottom
            };
            DrawTextA(hdc, Item->Text, (INT)Item->TextLen, &rcTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        /* Panah submenu di sisi kanan */
        if (Item->Flags & MF_POPUP)
        {
            RECT rcArr = { rcItem.right - MENU_ARROW_W, rcItem.top, rcItem.right - 4, rcItem.bottom };
            DrawTextA(hdc, ">", 1, &rcArr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    DeleteObject(hSelBrush);
    DeleteObject(hSepDark);
    DeleteObject(hSepLight);
    EndPaint(hWnd, &ps);
}

static INT
MenupCalcBarItemRects(
    IN  HMENU       hMenu,
    IN  INT         BarLeft,
    IN  INT         BarTop,
    IN  INT         BarRight,
    OUT PMENU_ITEM  OutItems,
    OUT CHAR        TextPool[][64],
    IN  INT         MaxItems
)
{
    ULONG Count = VeaUserGetMenuItemCount(hMenu);
    if (Count == (ULONG)-1 || Count == 0)
    {
        return 0;
    }

    INT ItemCount = (Count > (ULONG)MaxItems) ? MaxItems : (INT)Count;
    INT CurX      = BarLeft + 2;

    for (INT i = 0; i < ItemCount; i++)
    {
        PMENU_ITEM Item = &OutItems[i];
        RtlZeroMemory(Item, sizeof(MENU_ITEM));
        Item->Text    = TextPool[i];
        Item->TextLen = 64;

        if (!VeaUserGetMenuItemData(hMenu, (ULONG)i, Item))
        {
            return i;
        }

        INT TextW = (Item->TextLen > 0) ? ((INT)Item->TextLen * 7) : 16;
        INT ItemW = TextW + (MENUBAR_ITEM_PAD_X * 2);

        Item->ItemRect.left   = CurX;
        Item->ItemRect.top    = BarTop + 1;
        Item->ItemRect.right  = (CurX + ItemW < BarRight) ? (CurX + ItemW) : BarRight;
        Item->ItemRect.bottom = BarTop + MENUBAR_HEIGHT - 2;

        CurX += ItemW;
    }

    return ItemCount;
}

static VOID
MenupOpenSubMenu(
    IN HWND              hWnd,
    IN PMENU_POPUP_STATE State,
    IN PMENU_ITEM        Item
)
{
    if (!State || !Item || !(Item->Flags & MF_POPUP) || !Item->hSubMenu)
    {
        return;
    }

    RECT rcPopup;
    if (!GetWindowRect(hWnd, &rcPopup))
    {
        return;
    }

    BOOL DismissedOutside = FALSE;
    BOOL ChosenCmd = MenupTrackPopupMenu(
        Item->hSubMenu,
        TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
        rcPopup.right - 2,
        rcPopup.top + Item->ItemRect.top,
        State->hWndOwner,
        hWnd,
        &Item->ItemRect,
        &DismissedOutside
    );

    SetCapture(hWnd);

    if (ChosenCmd != 0)
    {
        State->ChosenCmd = (UINT)ChosenCmd;
        State->Done = TRUE;
    }
    else if (DismissedOutside)
    {
        State->DismissedOutside = TRUE;
        State->Done = TRUE;
    }
    else
    {
        POINT Cursor;
        if (GetCursorPos(&Cursor) && ScreenToClient(hWnd, &Cursor))
        {
            SendMessageA(
                hWnd,
                WM_MOUSEMOVE,
                0,
                MAKELPARAM((SHORT)Cursor.x, (SHORT)Cursor.y)
            );
        }
    }
}

VOID
WINAPI
UserDrawMenuBar(
    IN HWND hWnd,
    IN HDC  hdcWindow,
    IN INT  BarLeft,
    IN INT  BarTop,
    IN INT  BarRight
)
{
    HMENU hMenu = GetMenu(hWnd);
    if (!hMenu || !hdcWindow)
    {
        return;
    }

    RECT rcBar = { BarLeft, BarTop, BarRight, BarTop + MENUBAR_HEIGHT };
    HBRUSH hBg = CreateSolidBrush(CLR_MENU_BG);
    FillRect(hdcWindow, &rcBar, hBg);
    DeleteObject(hBg);

    /* Garis pemisah tipis di bawah Menu Bar */
    HPEN hShadow = CreatePen(PS_SOLID, 1, CLR_3D_SHADOW);
    HPEN hOldPen = (HPEN)SelectObject(hdcWindow, hShadow);
    MoveToEx(hdcWindow, BarLeft, rcBar.bottom - 1, NULL);
    LineTo(hdcWindow, BarRight, rcBar.bottom - 1);
    SelectObject(hdcWindow, hOldPen);
    DeleteObject(hShadow);

    MENU_ITEM Items[16];
    CHAR TextPool[16][64];
    INT Count = MenupCalcBarItemRects(hMenu, BarLeft, BarTop, BarRight, Items, TextPool, 16);

    HBRUSH hSelBrush = CreateSolidBrush(CLR_MENU_HILITE);
    SetBkMode(hdcWindow, TRANSPARENT);

    for (INT i = 0; i < Count; i++)
    {
        BOOL IsDisabled = ((Items[i].Flags & (MF_GRAYED | MF_DISABLED)) != 0);
        BOOL IsActive   = (hMenu == gActiveBarMenu && i == gActiveBarIndex) && !IsDisabled;

        if (IsActive)
        {
            FillRect(hdcWindow, &Items[i].ItemRect, hSelBrush);
            SetTextColor(hdcWindow, CLR_MENU_HILITE_TEXT);
        }
        else if (IsDisabled)
        {
            SetTextColor(hdcWindow, CLR_MENU_GRAY_TEXT);
        }
        else
        {
            SetTextColor(hdcWindow, CLR_MENU_TEXT);
        }

        if (Items[i].Text && Items[i].TextLen > 0)
        {
            DrawTextA(
                hdcWindow,
                Items[i].Text,
                (INT)Items[i].TextLen,
                &Items[i].ItemRect,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE
            );
        }
    }

    DeleteObject(hSelBrush);
}

BOOL
WINAPI
UserHandleMenuBarClick(
    IN HWND  hWnd,
    IN POINT ScreenPt
)
{
    HMENU hMenu = GetMenu(hWnd);
    if (!hMenu)
    {
        return FALSE;
    }

    RECT rcWin;
    GetWindowRect(hWnd, &rcWin);

    INT BorderX  = GetSystemMetrics(SM_CXBORDER);
    INT BarTop   = GetSystemMetrics(SM_CYCAPTION);
    INT BarLeft  = BorderX;
    INT BarRight = (rcWin.right - rcWin.left) - BorderX;

    POINT LocalPt = { ScreenPt.x - rcWin.left, ScreenPt.y - rcWin.top };
    RECT rcBar    = { BarLeft, BarTop, BarRight, BarTop + MENUBAR_HEIGHT };

    if (!PtInRect(&rcBar, LocalPt))
    {
        return FALSE;
    }

    MENU_ITEM Items[16];
    CHAR TextPool[16][64];
    INT Count = MenupCalcBarItemRects(hMenu, BarLeft, BarTop, BarRight, Items, TextPool, 16);

    for (INT i = 0; i < Count; i++)
    {
        if (PtInRect(&Items[i].ItemRect, LocalPt))
        {
            if (GetForegroundWindow() != hWnd && !SetForegroundWindow(hWnd))
            {
                return FALSE;
            }

            if (Items[i].Flags & (MF_GRAYED | MF_DISABLED))
            {
                return TRUE;
            }

            /* Highlight item di Menu Bar */
            gActiveBarMenu  = hMenu;
            gActiveBarIndex = i;

            HDC hdcWin = GetDCEx(hWnd, NULL, DCX_WINDOW | DCX_CACHE);
            if (hdcWin)
            {
                UserDrawMenuBar(hWnd, hdcWin, BarLeft, BarTop, BarRight);
                ReleaseDC(hWnd, hdcWin);
            }

            if ((Items[i].Flags & MF_POPUP) && Items[i].hSubMenu)
            {
                /* Buka dropdown persis di bawah item yang diklik */
                INT DropX = rcWin.left + Items[i].ItemRect.left;
                INT DropY = rcWin.top  + BarTop + MENUBAR_HEIGHT;

                TrackPopupMenu(
                    Items[i].hSubMenu,
                    TPM_LEFTALIGN | TPM_TOPALIGN,
                    DropX,
                    DropY,
                    0,
                    hWnd,
                    NULL
                );
            }
            else if (Items[i].Id != 0)
            {
                PostMessageA(hWnd, WM_COMMAND, MAKEWPARAM(Items[i].Id, 0), 0);
            }

            /* Kembalikan highlight Menu Bar ke normal setelah dropdown ditutup */
            gActiveBarMenu  = NULL;
            gActiveBarIndex = -1;

            hdcWin = GetDCEx(hWnd, NULL, DCX_WINDOW | DCX_CACHE);
            if (hdcWin)
            {
                UserDrawMenuBar(hWnd, hdcWin, BarLeft, BarTop, BarRight);
                ReleaseDC(hWnd, hdcWin);
            }
            return TRUE;
        }
    }

    return TRUE;
}

LRESULT
CALLBACK
MenuWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    PMENU_POPUP_STATE State = (PMENU_POPUP_STATE)GetWindowLongA(hWnd, GWL_USERDATA);

    switch (Msg)
    {
        case WM_CREATE:
        {
            LPCREATESTRUCTA cs = (LPCREATESTRUCTA)lParam;
            if (cs && cs->lpCreateParams)
            {
                SetWindowLongA(hWnd, GWL_USERDATA, (LONG)(ULONG_PTR)cs->lpCreateParams);
            }
            return 0;
        }

        case WM_PAINT:
            MenupPaint(hWnd, State);
            return 0;

        case WM_MOUSEMOVE:
        {
            if (!State) return 0;

            POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            if (State->hParentPopup && !PtInRect(&rcClient, pt))
            {
                POINT ParentPt = pt;
                if (ClientToScreen(hWnd, &ParentPt) &&
                    ScreenToClient(State->hParentPopup, &ParentPt) &&
                    PtInRect(&State->ParentItemRect, ParentPt))
                {
                    return 0;
                }

                State->Done = TRUE;
                return 0;
            }

            INT NewSel = -1;

            for (INT i = 0; i < State->ItemCount; i++)
            {
                if (PtInRect(&State->Items[i].ItemRect, pt))
                {
                    if (!(State->Items[i].Flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED)))
                    {
                        NewSel = i;
                    }
                    break;
                }
            }

            if (NewSel != State->SelectedIndex)
            {
                State->SelectedIndex = NewSel;
                InvalidateRect(hWnd, NULL, FALSE);

                if (NewSel >= 0)
                {
                    MenupOpenSubMenu(hWnd, State, &State->Items[NewSel]);
                }
            }
            return 0;
        }

        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        {
            if (!State) return 0;

            POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            /* Klik di luar kotak menu -> tutup menu tanpa eksekusi command */
            if (!PtInRect(&rcClient, pt))
            {
                if (Msg == WM_LBUTTONDOWN)
                {
                    State->Done = TRUE;
                    State->DismissedOutside = TRUE;
                }
                return 0;
            }

            INT HitIndex = -1;
            for (INT i = 0; i < State->ItemCount; i++)
            {
                if (PtInRect(&State->Items[i].ItemRect, pt))
                {
                    HitIndex = i;
                    break;
                }
            }

            if (HitIndex < 0)
            {
                return 0;
            }

            State->SelectedIndex = HitIndex;
            InvalidateRect(hWnd, NULL, FALSE);

            if (Msg == WM_LBUTTONUP)
            {
                PMENU_ITEM Item = &State->Items[HitIndex];
                if (Item->Flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED))
                {
                    return 0;
                }

                if (Item->Flags & MF_POPUP)
                {
                    MenupOpenSubMenu(hWnd, State, Item);
                }
                else
                {
                    State->ChosenCmd = (UINT)Item->Id;
                    State->Done = TRUE;
                }
            }
            return 0;
        }

        case WM_KEYDOWN:
        {
            if (!State) return 0;

            if (wParam == VK_ESCAPE)
            {
                State->Done = TRUE;
                return 0;
            }
            else if (wParam == VK_RETURN && State->SelectedIndex >= 0)
            {
                PMENU_ITEM Item = &State->Items[State->SelectedIndex];
                if (Item->Flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED))
                {
                    return 0;
                }

                if (Item->Flags & MF_POPUP)
                {
                    MenupOpenSubMenu(hWnd, State, Item);
                }
                else
                {
                    State->ChosenCmd = (UINT)Item->Id;
                    State->Done = TRUE;
                }
                return 0;
            }
            else if ((wParam == VK_DOWN || wParam == VK_UP) && State->ItemCount > 0)
            {
                INT Step = (wParam == VK_DOWN) ? 1 : -1;
                INT Idx  = State->SelectedIndex;

                for (INT Try = 0; Try < State->ItemCount; Try++)
                {
                    Idx = (Idx + Step + State->ItemCount) % State->ItemCount;
                    if (!(State->Items[Idx].Flags & (MF_SEPARATOR | MF_GRAYED | MF_DISABLED)))
                    {
                        State->SelectedIndex = Idx;
                        InvalidateRect(hWnd, NULL, FALSE);
                        break;
                    }
                }
                return 0;
            }
            break;
        }
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* PUBLIC *****************************************************************/

HMENU
WINAPI
CreateMenu(VOID)
{
    return VeaUserCreateMenu(FALSE);
}

HMENU
WINAPI
CreatePopupMenu(VOID)
{
    return VeaUserCreateMenu(TRUE);
}

BOOL
WINAPI
DestroyMenu(
    IN HMENU hMenu
)
{
    if (!hMenu)
    {
        return FALSE;
    }
    return VeaUserDestroyMenu(hMenu) ? TRUE : FALSE;
}

BOOL
WINAPI
AppendMenuA(
    IN HMENU    hMenu,
    IN UINT     uFlags,
    IN UINT_PTR uIDNewItem,
    IN PSTR   lpNewItem
)
{
    if (!hMenu)
    {
        return FALSE;
    }

    /* Position = (ULONG)-1 artinya sisipkan di paling akhir */
    return VeaUserInsertMenuItemA(
        hMenu,
        (ULONG)-1,
        TRUE,
        (ULONG)uFlags,
        uIDNewItem,
        lpNewItem,
        NULL
    ) ? TRUE : FALSE;
}

BOOL
WINAPI
InsertMenuA(
    IN HMENU    hMenu,
    IN UINT     uPosition,
    IN UINT     uFlags,
    IN UINT_PTR uIDNewItem,
    IN PSTR   lpNewItem
)
{
    if (!hMenu)
    {
        return FALSE;
    }

    BOOLEAN ByPosition = ((uFlags & MF_BYPOSITION) != 0);
    ULONG CleanFlags   = (ULONG)(uFlags & ~MF_BYPOSITION);

    return VeaUserInsertMenuItemA(
        hMenu,
        (ULONG)uPosition,
        ByPosition,
        CleanFlags,
        uIDNewItem,
        lpNewItem,
        NULL
    ) ? TRUE : FALSE;
}

BOOL
WINAPI
EnableMenuItem(
    IN HMENU hMenu,
    IN UINT  uIDEnableItem,
    IN UINT  uEnable
)
{
    if (!hMenu)
    {
        return FALSE;
    }

    BOOLEAN ByPosition = ((uEnable & MF_BYPOSITION) != 0);
    ULONG ClearMask    = MF_GRAYED | MF_DISABLED;
    ULONG SetMask      = 0;

    if (uEnable & MF_GRAYED)
    {
        SetMask |= MF_GRAYED;
    }
    if (uEnable & MF_DISABLED)
    {
        SetMask |= MF_DISABLED;
    }

    return VeaUserModifyMenuFlags(
        hMenu,
        uIDEnableItem,
        ByPosition,
        ClearMask,
        SetMask
    ) ? TRUE : FALSE;
}

DWORD
WINAPI
CheckMenuItem(
    IN HMENU hMenu,
    IN UINT  uIDCheckItem,
    IN UINT  uCheck
)
{
    if (!hMenu)
    {
        return (DWORD)-1;
    }

    BOOLEAN ByPosition = ((uCheck & MF_BYPOSITION) != 0);
    ULONG SetMask      = (uCheck & MF_CHECKED) ? MF_CHECKED : 0;

    if (!VeaUserModifyMenuFlags(
            hMenu,
            uIDCheckItem,
            ByPosition,
            MF_CHECKED,
            SetMask))
    {
        return (DWORD)-1;
    }

    return 0;
}

INT
WINAPI
GetMenuItemCount(
    IN HMENU hMenu
)
{
    if (!hMenu)
    {
        return -1;
    }
    return (INT)VeaUserGetMenuItemCount(hMenu);
}

BOOL
WINAPI
SetMenu(
    IN HWND  hWnd,
    IN HMENU hMenu
)
{
    if (!hWnd)
    {
        return FALSE;
    }

    if (!VeaUserSetMenu(hWnd, hMenu))
    {
        return FALSE;
    }

    SendMessageA(hWnd, WM_NCPAINT, 1, 0);
    return TRUE;
}

HMENU
WINAPI
GetMenu(
    IN HWND hWnd
)
{
    if (!hWnd || (GetWindowLongA(hWnd, GWL_STYLE) & WS_CHILD))
    {
        return NULL;
    }
    return (HMENU)(ULONG_PTR)GetWindowLongA(hWnd, GWL_ID);
}

static
BOOL
MenupTrackPopupMenu(
    IN HMENU        hMenu,
    IN UINT         uFlags,
    IN INT          x,
    IN INT          y,
    IN HWND         hWndOwner,
    IN HWND         hParentPopup,
    IN const RECT  *ParentItemRect,
    OUT BOOL       *OutDismissedOutside
)
{
    if (OutDismissedOutside)
    {
        *OutDismissedOutside = FALSE;
    }

    ULONG Count = VeaUserGetMenuItemCount(hMenu);
    if (Count == (ULONG)-1 || Count == 0)
    {
        return FALSE;
    }

    BOOL ActivateOwner = hWndOwner &&
                         !(GetWindowLongA(hWndOwner, GWL_EXSTYLE) & WS_EX_NOACTIVATE);

    if (ActivateOwner && !SetForegroundWindow(hWndOwner))
    {
        return FALSE;
    }

    MENU_POPUP_STATE State;
    RtlZeroMemory(&State, sizeof(State));
    State.hMenu           = hMenu;
    State.hWndOwner       = hWndOwner;
    State.hParentPopup    = hParentPopup;
    State.SelectedIndex   = -1;
    State.ItemCount       = (Count > 64) ? 64 : (INT)Count;
    if (ParentItemRect)
    {
        State.ParentItemRect = *ParentItemRect;
    }

    /* 1. Ambil seluruh item dari kernel & hitung ukuran jendela popup */
    INT MaxWidth = MENU_MIN_WIDTH;
    INT CurY     = MENU_BORDER_PAD;

    for (INT i = 0; i < State.ItemCount; i++)
    {
        PMENU_ITEM Item = &State.Items[i];
        Item->Text    = State.TextPool[i];
        Item->TextLen = sizeof(State.TextPool[i]);

        if (!VeaUserGetMenuItemData(hMenu, (ULONG)i, Item))
        {
            break;
        }

        INT RowH = (Item->Flags & MF_SEPARATOR) ? MENU_SEP_HEIGHT : MENU_ITEM_HEIGHT;
        Item->ItemRect.top    = CurY;
        Item->ItemRect.bottom = CurY + RowH;
        CurY += RowH;

        if (!(Item->Flags & MF_SEPARATOR) && Item->TextLen > 0)
        {
            /* Estimasi lebar 7px/char + gutter + panah kanan */
            INT EstW = MENU_GUTTER_W + ((INT)Item->TextLen * 7) + MENU_ARROW_W + 12;
            if (EstW > MaxWidth) MaxWidth = EstW;
        }
    }

    INT TotalW = MaxWidth + (MENU_BORDER_PAD * 2);
    INT TotalH = CurY + MENU_BORDER_PAD;

    for (INT i = 0; i < State.ItemCount; i++)
    {
        State.Items[i].ItemRect.left  = MENU_BORDER_PAD;
        State.Items[i].ItemRect.right = TotalW - MENU_BORDER_PAD;
    }

    /* 2. Spawn jendela #32768 + tangkap mouse (SetCapture) supaya klik luar terdeteksi */
    HWND hPopup = CreateWindowExA(
        WS_EX_TOPMOST,
        "#32768",
        "",
        WS_POPUP | WS_VISIBLE,
        x, y, TotalW, TotalH,
        hWndOwner,
        NULL,
        NULL,
        &State
    );

    if (!hPopup)
    {
        return FALSE;
    }

    if (ActivateOwner && !SetForegroundWindow(hWndOwner))
    {
        DestroyWindow(hPopup);
        return FALSE;
    }

    SetCapture(hPopup);

    /* 3. Modal tracking loop */
    MSG msg;
    while (!State.Done && GetMessageA(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    ReleaseCapture();
    DestroyWindow(hPopup);

    if (OutDismissedOutside)
    {
        *OutDismissedOutside = State.DismissedOutside;
    }

    if (State.ChosenCmd != 0)
    {
        if (uFlags & TPM_RETURNCMD)
        {
            return (BOOL)State.ChosenCmd;
        }
        if (hWndOwner)
        {
            PostMessageA(hWndOwner, WM_COMMAND, MAKEWPARAM(State.ChosenCmd, 0), 0);
        }
        return TRUE;
    }

    return (uFlags & TPM_RETURNCMD) ? 0 : TRUE;
}

BOOL
WINAPI
TrackPopupMenu(
    IN HMENU       hMenu,
    IN UINT        uFlags,
    IN INT         x,
    IN INT         y,
    IN INT         nReserved,
    IN HWND        hWnd,
    IN const RECT *prcRect
)
{
    UNREFERENCED_PARAMETER(nReserved);
    UNREFERENCED_PARAMETER(prcRect);

    return MenupTrackPopupMenu(
        hMenu,
        uFlags,
        x,
        y,
        hWnd,
        NULL,
        NULL,
        NULL
    );
}

/* EOF */