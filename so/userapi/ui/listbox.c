/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : listbox.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Listbox
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi_priv.h>
#include <userapi.h>
#include <kernelapi.h>
#include <gdiapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 13-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file listbox.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _LISTBOX_ITEM {
    PSTR      Text;
    ULONG_PTR Data;
    BOOLEAN   Selected;
    INT       Height;
} LISTBOX_ITEM, *PLISTBOX_ITEM;

typedef struct _LISTBOX_STATE {
    HWND          hWnd;
    HWND          hParent;
    ULONG         Style;
    PLISTBOX_ITEM Items;
    INT           Count;
    INT           Capacity;
    INT           TopIndex;
    INT           CurSel;       /* Dipakai di single-select */
    INT           CaretIndex;
    INT           AnchorIndex;
    INT           ItemHeight;
    HFONT         hFont;
    BOOLEAN       Redraw;
    BOOLEAN       HasFocus;
} LISTBOX_STATE, *PLISTBOX_STATE;

/* PRIVATE ****************************************************************/

static INT
ListboxCompareStrings(
    IN PCSTR s1,
    IN PCSTR s2
)
{
    while (*s1 && *s2)
    {
        CHAR c1 = (*s1 >= 'A' && *s1 <= 'Z') ? (*s1 + 32) : *s1;
        CHAR c2 = (*s2 >= 'A' && *s2 <= 'Z') ? (*s2 + 32) : *s2;
        if (c1 != c2)
        {
            return (INT)(UCHAR)c1 - (INT)(UCHAR)c2;
        }
        s1++;
        s2++;
    }
    return (INT)(UCHAR)*s1 - (INT)(UCHAR)*s2;
}

static INT
ListboxGetVisibleRows(
    IN PLISTBOX_STATE State
)
{
    RECT rc;
    GetClientRect(State->hWnd, &rc);
    INT H = rc.bottom - rc.top;
    if (H <= 0 || State->ItemHeight <= 0)
    {
        return 1;
    }
    INT Rows = H / State->ItemHeight;
    return (Rows > 0) ? Rows : 1;
}

static VOID
ListboxUpdateScrollBar(
    IN PLISTBOX_STATE State
)
{
    if (!(State->Style & WS_VSCROLL))
    {
        return;
    }

    INT VisRows = ListboxGetVisibleRows(State);
    INT MaxTop  = (State->Count > VisRows) ? (State->Count - VisRows) : 0;

    if (State->TopIndex > MaxTop) State->TopIndex = MaxTop;
    if (State->TopIndex < 0)      State->TopIndex = 0;

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_ALL;
    si.nMin   = 0;
    si.nMax   = (State->Count > 0) ? (State->Count - 1) : 0;
    si.nPage  = (UINT)VisRows;
    si.nPos   = State->TopIndex;

    SetScrollInfo(State->hWnd, SB_VERT, &si, State->Redraw);
}

static PSTR
ListboxDupString(
    IN PCSTR Src
)
{
    if (!Src) return NULL;
    SIZE_T Len = RtlRawStringLength(Src);
    PSTR Dst = (PSTR)HeapAlloc(GetProcessHeap(), 0, Len + 1);
    if (Dst)
    {
        RtlCopyMemory(Dst, Src, Len + 1);
    }
    return Dst;
}

static VOID
ListboxClearAllItems(
    IN PLISTBOX_STATE State
)
{
    HANDLE hHeap = GetProcessHeap();
    for (INT i = 0; i < State->Count; i++)
    {
        if (State->Items[i].Text)
        {
            HeapFree(hHeap, 0, State->Items[i].Text);
        }
    }
    State->Count       = 0;
    State->TopIndex    = 0;
    State->CurSel      = LB_ERR;
    State->CaretIndex  = 0;
    State->AnchorIndex = 0;
}

static INT
ListboxInsertItem(
    IN PLISTBOX_STATE State,
    IN INT            Index,
    IN PCSTR          Text
)
{
    HANDLE hHeap = GetProcessHeap();

    if (State->Count >= State->Capacity)
    {
        INT NewCap = (State->Capacity == 0) ? 16 : (State->Capacity * 2);
        PLISTBOX_ITEM NewArr = (PLISTBOX_ITEM)HeapAlloc(
            hHeap,
            HEAP_ZERO_MEMORY,
            sizeof(LISTBOX_ITEM) * (SIZE_T)NewCap
        );
        if (!NewArr)
        {
            return LB_ERRSPACE;
        }
        if (State->Items)
        {
            RtlCopyMemory(NewArr, State->Items, sizeof(LISTBOX_ITEM) * (SIZE_T)State->Count);
            HeapFree(hHeap, 0, State->Items);
        }
        State->Items    = NewArr;
        State->Capacity = NewCap;
    }

    BOOLEAN HasStrings = ((State->Style & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE)) == 0) ||
                         ((State->Style & LBS_HASSTRINGS) != 0);

    PSTR CopyText = NULL;
    if (HasStrings && Text != NULL)
    {
        CopyText = ListboxDupString(Text);
        if (!CopyText)
        {
            return LB_ERRSPACE;
        }
    }

    /* Cari posisi sisip: urut abjad jika Index == -1 dan LBS_SORT aktif */
    INT Pos = Index;
    if (Pos < 0 || Pos > State->Count)
    {
        Pos = State->Count;
        if ((State->Style & LBS_SORT) && HasStrings && CopyText != NULL)
        {
            for (INT i = 0; i < State->Count; i++)
            {
                if (State->Items[i].Text && ListboxCompareStrings(CopyText, State->Items[i].Text) < 0)
                {
                    Pos = i;
                    break;
                }
            }
        }
    }

    /* Geser elemen ke kanan */
    for (INT i = State->Count; i > Pos; i--)
    {
        State->Items[i] = State->Items[i - 1];
    }

    RtlZeroMemory(&State->Items[Pos], sizeof(LISTBOX_ITEM));
    State->Items[Pos].Text   = CopyText;
    State->Items[Pos].Data   = HasStrings ? 0 : (ULONG_PTR)Text;
    State->Items[Pos].Height = State->ItemHeight;
    State->Count++;

    /* Sesuaikan indeks seleksi yang tergeser */
    if (State->CurSel >= Pos && State->CurSel != LB_ERR)
    {
        State->CurSel++;
    }

    ListboxUpdateScrollBar(State);
    if (State->Redraw)
    {
        InvalidateRect(State->hWnd, NULL, TRUE);
    }

    return Pos;
}

static VOID
ListboxNotifyParent(
    IN PLISTBOX_STATE State,
    IN WORD           NotifyCode
)
{
    if ((State->Style & LBS_NOTIFY) && State->hParent != NULL)
    {
        WORD CtrlId = (WORD)(UINT_PTR)GetMenu(State->hWnd);
        SendMessageA(
            State->hParent,
            WM_COMMAND,
            MAKEWPARAM(CtrlId, NotifyCode),
            (LPARAM)State->hWnd
        );
    }
}

static VOID
ListboxEnsureVisible(
    IN PLISTBOX_STATE State,
    IN INT            Index
)
{
    if (Index < 0 || Index >= State->Count)
    {
        return;
    }

    INT VisRows = ListboxGetVisibleRows(State);
    if (Index < State->TopIndex)
    {
        State->TopIndex = Index;
        ListboxUpdateScrollBar(State);
    }
    else if (Index >= State->TopIndex + VisRows)
    {
        State->TopIndex = Index - VisRows + 1;
        ListboxUpdateScrollBar(State);
    }
}

static BOOL
ListboxIsMultiSel(
    IN PLISTBOX_STATE State
)
{
    return ((State->Style & (LBS_MULTIPLESEL | LBS_EXTENDEDSEL)) != 0);
}

static VOID
ListboxSelectSingle(
    IN PLISTBOX_STATE State,
    IN INT            NewIndex,
    IN BOOL           Notify
)
{
    if (State->Style & LBS_NOSEL)
    {
        return;
    }

    if (NewIndex < -1 || NewIndex >= State->Count)
    {
        NewIndex = LB_ERR;
    }

    if (State->CurSel != NewIndex)
    {
        State->CurSel = NewIndex;
        if (NewIndex >= 0)
        {
            State->CaretIndex  = NewIndex;
            State->AnchorIndex = NewIndex;
            ListboxEnsureVisible(State, NewIndex);
        }

        if (State->Redraw)
        {
            InvalidateRect(State->hWnd, NULL, TRUE);
        }

        if (Notify)
        {
            ListboxNotifyParent(State, LBN_SELCHANGE);
        }
    }
}

/* PUBLIC *****************************************************************/

LRESULT
CALLBACK
ListBoxWndProc(
    IN HWND hWnd,
    IN UINT msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    PLISTBOX_STATE State = (PLISTBOX_STATE)GetWindowLongA(hWnd, 0);

    switch(msg)
    {
        case WM_NCCREATE:
        {
            LPCREATESTRUCTA cs = (LPCREATESTRUCTA)lParam;
            State = (PLISTBOX_STATE)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(LISTBOX_STATE));
            if (!State)
            {
                return FALSE;
            }

            State->hWnd        = hWnd;
            State->hParent     = cs->hwndParent;
            State->Style       = (ULONG)cs->style;
            State->CurSel      = LB_ERR;
            State->ItemHeight  = 16;
            State->Redraw      = ((State->Style & LBS_NOREDRAW) == 0);

            SetWindowLongA(hWnd, 0, (LONG_PTR)State);
            return DefWindowProcA(hWnd, msg, wParam, lParam);
        }

        case WM_NCDESTROY:
        {
            if (State)
            {
                ListboxClearAllItems(State);
                if (State->Items)
                {
                    HeapFree(GetProcessHeap(), 0, State->Items);
                }
                HeapFree(GetProcessHeap(), 0, State);
                SetWindowLongA(hWnd, 0, 0);
            }
            return 0;
        }

        case WM_SETREDRAW:
        {
            if (State)
            {
                State->Redraw = (wParam != FALSE);
                if (State->Redraw)
                {
                    ListboxUpdateScrollBar(State);
                    InvalidateRect(hWnd, NULL, TRUE);
                }
            }
            return 0;
        }

        case WM_SIZE:
        {
            if (State)
            {
                ListboxUpdateScrollBar(State);
                if (State->Redraw)
                {
                    InvalidateRect(hWnd, NULL, TRUE);
                }
            }
            return 0;
        }

        case LB_ADDSTRING:
            return State ? ListboxInsertItem(State, -1, (PCSTR)lParam) : LB_ERR;

        case LB_INSERTSTRING:
            return State ? ListboxInsertItem(State, (INT)wParam, (PCSTR)lParam) : LB_ERR;

        case LB_DELETESTRING:
        {
            INT Idx = (INT)wParam;
            if (!State || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }

            if (State->Items[Idx].Text)
            {
                HeapFree(GetProcessHeap(), 0, State->Items[Idx].Text);
            }

            for (INT i = Idx; i + 1 < State->Count; i++)
            {
                State->Items[i] = State->Items[i + 1];
            }
            State->Count--;

            if (State->CurSel == Idx)      State->CurSel = LB_ERR;
            else if (State->CurSel > Idx)  State->CurSel--;

            ListboxUpdateScrollBar(State);
            if (State->Redraw)
            {
                InvalidateRect(hWnd, NULL, TRUE);
            }
            return State->Count;
        }

        case LB_RESETCONTENT:
        {
            if (State)
            {
                ListboxClearAllItems(State);
                ListboxUpdateScrollBar(State);
                if (State->Redraw)
                {
                    InvalidateRect(hWnd, NULL, TRUE);
                }
            }
            return 0;
        }

        case LB_GETCOUNT:
            return State ? State->Count : LB_ERR;

        case LB_GETTEXTLEN:
        {
            INT Idx = (INT)wParam;
            if (!State || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            return State->Items[Idx].Text ? (LRESULT)RtlRawStringLength(State->Items[Idx].Text) : 0;
        }

        case LB_GETTEXT:
        {
            INT Idx = (INT)wParam;
            PSTR OutBuf = (PSTR)lParam;
            if (!State || !OutBuf || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            if (!State->Items[Idx].Text)
            {
                OutBuf[0] = '\0';
                return 0;
            }
            SIZE_T Len = RtlRawStringLength(State->Items[Idx].Text);
            RtlCopyMemory(OutBuf, State->Items[Idx].Text, Len + 1);
            return (LRESULT)Len;
        }

        case LB_GETITEMDATA:
        {
            INT Idx = (INT)wParam;
            if (!State || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            return (LRESULT)State->Items[Idx].Data;
        }

        case LB_SETITEMDATA:
        {
            INT Idx = (INT)wParam;
            if (!State || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            State->Items[Idx].Data = (ULONG_PTR)lParam;
            return LB_OKAY;
        }

        case LB_GETTOPINDEX:
            return State ? State->TopIndex : LB_ERR;

        case LB_SETTOPINDEX:
        {
            if (!State || (INT)wParam < 0 || (INT)wParam >= State->Count)
            {
                return LB_ERR;
            }
            State->TopIndex = (INT)wParam;
            ListboxUpdateScrollBar(State);
            if (State->Redraw)
            {
                InvalidateRect(hWnd, NULL, TRUE);
            }
            return LB_OKAY;
        }

        case WM_SETFOCUS:
        {
            if (State)
            {
                State->HasFocus = TRUE;
                if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
                ListboxNotifyParent(State, LBN_SETFOCUS);
            }
            return 0;
        }

        case WM_KILLFOCUS:
        {
            if (State)
            {
                State->HasFocus = FALSE;
                if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
                ListboxNotifyParent(State, LBN_KILLFOCUS);
            }
            return 0;
        }

        case WM_GETDLGCODE:
            return DLGC_WANTARROWS | DLGC_WANTCHARS;

        case LB_SETCURSEL:
        {
            if (!State || ListboxIsMultiSel(State))
            {
                return LB_ERR;
            }
            INT Idx = (INT)wParam;
            if (Idx < -1 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            ListboxSelectSingle(State, Idx, FALSE);
            return State->CurSel;
        }

        case LB_GETCURSEL:
        {
            if (!State) return LB_ERR;
            return ListboxIsMultiSel(State) ? State->CaretIndex : State->CurSel;
        }

        case LB_SETSEL:
        {
            if (!State || !ListboxIsMultiSel(State))
            {
                return LB_ERR;
            }
            BOOL Select = (wParam != FALSE);
            INT  Idx    = (INT)lParam;

            if (Idx == -1)
            {
                for (INT i = 0; i < State->Count; i++)
                {
                    State->Items[i].Selected = (BOOLEAN)Select;
                }
            }
            else if (Idx >= 0 && Idx < State->Count)
            {
                State->Items[Idx].Selected = (BOOLEAN)Select;
                State->CaretIndex = Idx;
            }
            else
            {
                return LB_ERR;
            }

            if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
            return LB_OKAY;
        }

        case LB_GETSEL:
        {
            INT Idx = (INT)wParam;
            if (!State || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            if (ListboxIsMultiSel(State))
            {
                return State->Items[Idx].Selected ? 1 : 0;
            }
            return (State->CurSel == Idx) ? 1 : 0;
        }

        case LB_GETSELCOUNT:
        {
            if (!State || !ListboxIsMultiSel(State))
            {
                return LB_ERR;
            }
            INT Total = 0;
            for (INT i = 0; i < State->Count; i++)
            {
                if (State->Items[i].Selected) Total++;
            }
            return Total;
        }

        case LB_GETITEMRECT:
        {
            INT   Idx = (INT)wParam;
            PRECT pRc = (PRECT)lParam;
            if (!State || !pRc || Idx < 0 || Idx >= State->Count)
            {
                return LB_ERR;
            }
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            pRc->left   = 0;
            pRc->right  = rcClient.right;
            pRc->top    = (Idx - State->TopIndex) * State->ItemHeight;
            pRc->bottom = pRc->top + State->ItemHeight;
            return LB_OKAY;
        }

        case LB_SETITEMHEIGHT:
        {
            INT H = (INT)lParam;
            if (!State || H <= 0) return LB_ERR;
            State->ItemHeight = H;
            ListboxUpdateScrollBar(State);
            if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
            return LB_OKAY;
        }

        case LB_GETITEMHEIGHT:
            return State ? State->ItemHeight : LB_ERR;

        case WM_LBUTTONDOWN:
        {
            if (!State) return 0;
            SetFocus(hWnd);

            INT ClickY = (INT)(SHORT)(((ULONG_PTR)lParam >> 16) & 0xFFFF);
            INT HitIdx = State->TopIndex + (ClickY / State->ItemHeight);

            if (HitIdx >= 0 && HitIdx < State->Count && !(State->Style & LBS_NOSEL))
            {
                if (ListboxIsMultiSel(State))
                {
                    State->Items[HitIdx].Selected = !State->Items[HitIdx].Selected;
                    State->CaretIndex  = HitIdx;
                    State->AnchorIndex = HitIdx;
                    if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
                    ListboxNotifyParent(State, LBN_SELCHANGE);
                }
                else
                {
                    ListboxSelectSingle(State, HitIdx, TRUE);
                }
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK:
        {
            if (!State) return 0;
            INT ClickY = (INT)(SHORT)(((ULONG_PTR)lParam >> 16) & 0xFFFF);
            INT HitIdx = State->TopIndex + (ClickY / State->ItemHeight);

            if (HitIdx >= 0 && HitIdx < State->Count)
            {
                ListboxNotifyParent(State, LBN_DBLCLK);
            }
            return 0;
        }

        case WM_KEYDOWN:
        {
            if (!State || State->Count == 0 || (State->Style & LBS_NOSEL))
            {
                return 0;
            }

            INT Cur  = ListboxIsMultiSel(State) ? State->CaretIndex : State->CurSel;
            if (Cur < 0) Cur = 0;

            INT Next    = Cur;
            INT VisRows = ListboxGetVisibleRows(State);

            switch ((UINT)wParam)
            {
                case VK_UP:    Next = Cur - 1;       break;
                case VK_DOWN:  Next = Cur + 1;       break;
                case VK_PRIOR: Next = Cur - VisRows; break;
                case VK_NEXT:  Next = Cur + VisRows; break;
                case VK_HOME:  Next = 0;             break;
                case VK_END:   Next = State->Count - 1; break;
                default:       return 0;
            }

            if (Next < 0) Next = 0;
            if (Next >= State->Count) Next = State->Count - 1;

            if (ListboxIsMultiSel(State))
            {
                State->CaretIndex = Next;
                ListboxEnsureVisible(State, Next);
                if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
            }
            else
            {
                ListboxSelectSingle(State, Next, TRUE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL:
        {
            if (!State || State->Count == 0) return 0;
            SHORT Delta   = GET_WHEEL_DELTA_WPARAM(wParam);
            INT   VisRows = ListboxGetVisibleRows(State);
            INT   MaxTop  = (State->Count > VisRows) ? (State->Count - VisRows) : 0;
            INT   Step    = (Delta > 0) ? -3 : 3;
            INT   NewTop  = State->TopIndex + Step;

            if (NewTop < 0)      NewTop = 0;
            if (NewTop > MaxTop) NewTop = MaxTop;

            if (NewTop != State->TopIndex)
            {
                State->TopIndex = NewTop;
                ListboxUpdateScrollBar(State);
                if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
            }
            return 0;
        }

        case WM_VSCROLL:
        {
            if (!State || State->Count == 0) return 0;
            WORD Code     = LOWORD(wParam);
            INT  TrackPos = (SHORT)HIWORD(wParam);
            INT  VisRows  = ListboxGetVisibleRows(State);
            INT  MaxTop   = (State->Count > VisRows) ? (State->Count - VisRows) : 0;
            INT  NewTop   = State->TopIndex;

            switch (Code)
            {
                case SB_LINEUP:        NewTop -= 1;        break;
                case SB_LINEDOWN:      NewTop += 1;        break;
                case SB_PAGEUP:        NewTop -= VisRows;  break;
                case SB_PAGEDOWN:      NewTop += VisRows;  break;
                case SB_TOP:           NewTop = 0;         break;
                case SB_BOTTOM:        NewTop = MaxTop;    break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: NewTop = TrackPos;  break;
                default:               break;
            }

            if (NewTop < 0)      NewTop = 0;
            if (NewTop > MaxTop) NewTop = MaxTop;

            if (NewTop != State->TopIndex)
            {
                State->TopIndex = NewTop;
                ListboxUpdateScrollBar(State);
                if (State->Redraw) InvalidateRect(hWnd, NULL, TRUE);
            }
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);

            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            HBRUSH hBgBrush  = CreateSolidBrush(RGB(255, 255, 255));
            HBRUSH hSelBrush = CreateSolidBrush(RGB(49, 106, 197)); /* Highlight klasik XP/Win32 */
            FillRect(hdc, &rcClient, hBgBrush);

            if (State && State->Count > 0)
            {
                SetBkMode(hdc, TRANSPARENT);
                INT y = 0;

                for (INT i = State->TopIndex; i < State->Count && y < rcClient.bottom; i++)
                {
                    RECT rcItem = { 0, y, rcClient.right, y + State->ItemHeight };
                    BOOL IsSelected = ListboxIsMultiSel(State)
                        ? (State->Items[i].Selected != FALSE)
                        : (State->CurSel == i);

                    if (State->Style & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE))
                    {
                        DRAWITEMSTRUCT dis;
                        RtlZeroMemory(&dis, sizeof(dis));
                        dis.CtlType    = ODT_LISTBOX;
                        dis.CtlID      = (UINT)(UINT_PTR)GetMenu(hWnd);
                        dis.itemID     = (UINT)i;
                        dis.itemAction = ODA_DRAWENTIRE;
                        dis.itemState  = (IsSelected ? ODS_SELECTED : 0) |
                                         ((State->HasFocus && State->CaretIndex == i) ? ODS_FOCUS : 0);
                        dis.hwndItem   = hWnd;
                        dis.hDC        = hdc;
                        dis.rcItem     = rcItem;
                        dis.itemData   = State->Items[i].Data;

                        if (State->hParent)
                        {
                            SendMessageA(State->hParent, WM_DRAWITEM, dis.CtlID, (LPARAM)&dis);
                        }
                    }
                    else
                    {
                        if (IsSelected)
                        {
                            FillRect(hdc, &rcItem, hSelBrush);
                            SetTextColor(hdc, RGB(255, 255, 255));
                        }
                        else
                        {
                            SetTextColor(hdc, RGB(0, 0, 0));
                        }

                        if (State->Items[i].Text)
                        {
                            RECT rcTxt = { rcItem.left + 4, rcItem.top, rcItem.right - 4, rcItem.bottom };
                            DrawTextA(
                                hdc,
                                State->Items[i].Text,
                                (INT)RtlRawStringLength(State->Items[i].Text),
                                &rcTxt,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE
                            );
                        }

                        if (State->HasFocus && State->CaretIndex == i)
                        {
                            DrawFocusRect(hdc, &rcItem);
                        }
                    }

                    y += State->ItemHeight;
                }
            }

            DeleteObject(hSelBrush);
            DeleteObject(hBgBrush);
            EndPaint(hWnd, &ps);
            return 0;
        }
    }

    return DefWindowProc(hWnd, msg, wParam, lParam);
}

/* EOF */