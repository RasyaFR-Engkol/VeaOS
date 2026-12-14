/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : uiprotocol.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : UI Window Proc
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <psdk/userapi.h>
#include <psdk/gdiapi.h>
#include <userapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 21-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file uiprotocol.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static LIST_ENTRY gCtrlListHead;
static BOOLEAN    gCtrlListInitialized = FALSE;

/* PRIVATE ****************************************************************/

static VOID
CtrlEnsureListInitialized(VOID)
{
    if (!gCtrlListInitialized)
    {
        InitializeListHead(&gCtrlListHead);
        gCtrlListInitialized = TRUE;
    }
}

/* PUBLIC *****************************************************************/

PCTRL_STATE
CtrlFindState(
    IN HWND hWnd
)
{
    PLIST_ENTRY Entry;

    if (!hWnd)
    {
        return NULL;
    }

    CtrlEnsureListInitialized();

    for (Entry = gCtrlListHead.Flink;
         Entry != &gCtrlListHead;
         Entry = Entry->Flink)
    {
        PCTRL_STATE St = CONTAINING_RECORD(Entry, CTRL_STATE, ListEntry);
        if (St->hWnd == hWnd)
        {
            return St;
        }
    }

    return NULL;
}

BOOLEAN
CtrlEnsureCapacity(
    IN PCTRL_STATE St,
    IN ULONG       NeededBytes
)
{
    if (!St)
    {
        return FALSE;
    }

    if (NeededBytes <= St->TextCapacity && St->Text != NULL)
    {
        return TRUE;
    }

    ULONG NewCap = (NeededBytes + 63) & ~63U;
    PSTR NewBuf = (PSTR)CTRL_ALLOC(NewCap);
    if (!NewBuf)
    {
        return FALSE;
    }

    if (St->Text && St->TextLen > 0)
    {
        RtlCopyMemory(NewBuf, St->Text, St->TextLen);
    }
    NewBuf[St->TextLen] = '\0';

    if (St->Text)
    {
        CTRL_FREE(St->Text);
    }

    St->Text         = NewBuf;
    St->TextCapacity = NewCap;
    return TRUE;
}

VOID
CtrlSetText(
    IN PCTRL_STATE St,
    IN CONST CHAR *NewText
)
{
    ULONG Len = 0;

    if (!St)
    {
        return;
    }

    if (NewText)
    {
        while (NewText[Len] != '\0')
        {
            Len++;
        }
    }

    if (Len == 0)
    {
        if (St->Text && St->TextCapacity > 0)
        {
            St->Text[0] = '\0';
        }
        St->TextLen = 0;
        return;
    }

    if (!CtrlEnsureCapacity(St, Len + 1))
    {
        return;
    }

    RtlCopyMemory(St->Text, (PVOID)NewText, Len);
    St->Text[Len] = '\0';
    St->TextLen   = Len;
}

PCTRL_STATE
CtrlCreateState(
    IN HWND   hWnd,
    IN LPARAM lParamCreate
)
{
    PCTRL_STATE Existing = CtrlFindState(hWnd);
    if (Existing)
    {
        return Existing;
    }

    PCTRL_STATE St = (PCTRL_STATE)CTRL_ALLOC(sizeof(CTRL_STATE));
    if (!St)
    {
        return NULL;
    }

    RtlZeroMemory(St, sizeof(CTRL_STATE));
    St->hWnd = hWnd;

    if (lParamCreate != 0)
    {
        LPCREATESTRUCTA cs = (LPCREATESTRUCTA)lParamCreate;
        St->hParent = cs->hwndParent;
        St->CtrlId  = (USHORT)(ULONG_PTR)cs->hMenu;
        St->Style   = (ULONG)cs->style;

        if (cs->lpszName)
        {
            CtrlSetText(St, cs->lpszName);
        }
    }

    InsertTailList(&gCtrlListHead, &St->ListEntry);
    return St;
}

VOID
CtrlFreeState(
    IN HWND hWnd
)
{
    PCTRL_STATE St = CtrlFindState(hWnd);
    if (!St)
    {
        return;
    }

    RemoveEntryList(&St->ListEntry);

    if (St->Text)
    {
        CTRL_FREE(St->Text);
    }

    CTRL_FREE(St);
}

VOID
UserDefTrackScrollBar(
    IN HWND  hWnd,
    IN INT   HitTest,
    IN POINT ClickPt
)
{
    BOOLEAN IsVert = (HitTest == HTVSCROLL);
    INT     fnBar  = IsVert ? SB_VERT : SB_HORZ;
    UINT    MsgId  = IsVert ? WM_VSCROLL : WM_HSCROLL;

    RECT Rc;
    if (!GetWindowRect(hWnd, &Rc))
    {
        return;
    }

    LONG Style = GetWindowLongA(hWnd, GWL_STYLE);
    BOOLEAN IsChild    = ((Style & WS_CHILD) != 0);
    BOOLEAN Borderless = ((Style & WS_POPUP) && ((Style & WS_CAPTION) != WS_CAPTION));

    LONG ClientL = Rc.left;
    LONG ClientT = Rc.top;
    LONG ClientR = Rc.right;
    LONG ClientB = Rc.bottom;

    if (!IsChild && !Borderless)
    {
        LONG TopInset = VEA_TITLE_HEIGHT + (GetMenu(hWnd) != NULL ? MENUBAR_HEIGHT : 0);
        ClientL += VEA_BORDER_GRAB;
        ClientT += TopInset;
        ClientR -= VEA_BORDER_GRAB;
        ClientB -= VEA_BORDER_GRAB;
    }

    if (Style & WS_VSCROLL) ClientR -= WND_SCROLLBAR_SIZE;
    if (Style & WS_HSCROLL) ClientB -= WND_SCROLLBAR_SIZE;

    LONG BarStart = IsVert ? ClientT : ClientL;
    LONG BarEnd   = IsVert ? ClientB : ClientR;
    LONG BarLen   = BarEnd - BarStart;
    LONG ClickPos = IsVert ? ClickPt.y : ClickPt.x;

    LONG BtnLen = WND_SCROLLBAR_SIZE;
    if (BtnLen * 2 > BarLen) BtnLen = BarLen / 2;
    if (BtnLen <= 0) return;

    SCROLLINFO si;
    RtlZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask  = SIF_ALL;
    if (!GetScrollInfo(hWnd, fnBar, &si) || si.nMax <= si.nMin)
    {
        return;
    }

    /* 1. Klik panah atas / kiri */
    if (ClickPos < BarStart + BtnLen)
    {
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_LINEUP, 0), 0);
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
        return;
    }

    /* 2. Klik panah bawah / kanan */
    if (ClickPos >= BarEnd - BtnLen)
    {
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_LINEDOWN, 0), 0);
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
        return;
    }

    /* 3. Hitung geometri thumb (harus sama persis dengan WndDrawSingleScrollBar) */
    LONG TrackStart = BarStart + BtnLen;
    LONG TrackLen   = BarLen - (2 * BtnLen);
    LONG Range      = si.nMax - si.nMin + 1;
    LONG Page       = (si.nPage > 0) ? (LONG)si.nPage : 1;
    if (Page >= Range || TrackLen < 8)
    {
        return;
    }

    LONG ThumbLen = (TrackLen * Page) / Range;
    if (ThumbLen < 12) ThumbLen = 12;
    if (ThumbLen > TrackLen) ThumbLen = TrackLen;

    LONG MaxPos = (si.nMax - Page + 1 > si.nMin) ? (si.nMax - Page + 1 - si.nMin) : 1;
    LONG CurPos = si.nPos - si.nMin;
    if (CurPos < 0)      CurPos = 0;
    if (CurPos > MaxPos) CurPos = MaxPos;

    LONG FreeTrack = TrackLen - ThumbLen;
    LONG ThumbPos  = TrackStart + ((FreeTrack > 0) ? ((FreeTrack * CurPos) / MaxPos) : 0);

    /* 4. Klik track di atas/kiri thumb */
    if (ClickPos < ThumbPos)
    {
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_PAGEUP, 0), 0);
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
        return;
    }

    /* 5. Klik track di bawah/kanan thumb */
    if (ClickPos >= ThumbPos + ThumbLen)
    {
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_PAGEDOWN, 0), 0);
        SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
        return;
    }

    /* 6. Klik tepat di THUMB -> masuk modal drag loop */
    LONG GrabOffset = ClickPos - ThumbPos;
    INT  LastTrack  = si.nPos;

    SetCapture(hWnd);

    MSG Msg;
    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_MOUSEMOVE)
        {
            /* lParam di WM_MOUSEMOVE adalah client coords -> konversi ke screen coords */
            LONG CurScreen = IsVert
                ? (ClientT + (LONG)(SHORT)(((ULONG_PTR)Msg.lParam >> 16) & 0xFFFF))
                : (ClientL + (LONG)(SHORT)(Msg.lParam & 0xFFFF));

            LONG NewThumbPx = (CurScreen - GrabOffset) - TrackStart;
            if (NewThumbPx < 0) NewThumbPx = 0;
            if (NewThumbPx > FreeTrack) NewThumbPx = FreeTrack;

            INT NewTrack = si.nMin;
            if (FreeTrack > 0)
            {
                NewTrack += (INT)((NewThumbPx * MaxPos) / FreeTrack);
            }

            if (NewTrack != LastTrack)
            {
                LastTrack = NewTrack;
                SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_THUMBTRACK, (USHORT)NewTrack), 0);
            }
        }
        else if (Msg.message == WM_LBUTTONUP)
        {
            SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_THUMBPOSITION, (USHORT)LastTrack), 0);
            SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
            break;
        }
        else if (Msg.message == WM_CAPTURECHANGED || Msg.message == WM_CANCELMODE)
        {
            SendMessageA(hWnd, MsgId, MAKEWPARAM(SB_ENDSCROLL, 0), 0);
            break;
        }
        else
        {
            TranslateMessage(&Msg);
            DispatchMessageA(&Msg);
        }
    }

    if (GetCapture() == hWnd)
    {
        ReleaseCapture();
    }
}

LRESULT
UserDefNcHitTest(
    IN HWND hWnd,
    IN LONG ScreenX,
    IN LONG ScreenY
)
{
    RECT Rc;
    if (!GetWindowRect(hWnd, &Rc))
    {
        return HTNOWHERE;
    }

    if (ScreenX < Rc.left || ScreenX >= Rc.right ||
        ScreenY < Rc.top  || ScreenY >= Rc.bottom)
    {
        return HTNOWHERE;
    }

    LONG Style = GetWindowLongA(hWnd, GWL_STYLE);
    BOOLEAN IsChild    = ((Style & WS_CHILD) != 0);
    BOOLEAN Borderless = ((Style & WS_POPUP) && ((Style & WS_CAPTION) != WS_CAPTION));

    LONG ClientL = Rc.left;
    LONG ClientT = Rc.top;
    LONG ClientR = Rc.right;
    LONG ClientB = Rc.bottom;

    if (!IsChild && !Borderless)
    {
        BOOLEAN IsMaximized = ((Style & WS_MAXIMIZE) != 0);
        BOOLEAN CanResize   = ((Style & WS_THICKFRAME) != 0) && !IsMaximized;

        /* 1. Cek 8 sisi/sudut resize border */
        if (CanResize)
        {
            BOOLEAN OnLeft   = (ScreenX <  Rc.left   + VEA_BORDER_GRAB);
            BOOLEAN OnRight  = (ScreenX >= Rc.right  - VEA_BORDER_GRAB);
            BOOLEAN OnTop    = (ScreenY <  Rc.top    + VEA_BORDER_GRAB);
            BOOLEAN OnBottom = (ScreenY >= Rc.bottom - VEA_BORDER_GRAB);

            if (OnTop && OnLeft)     return HTTOPLEFT;
            if (OnTop && OnRight)    return HTTOPRIGHT;
            if (OnBottom && OnLeft)  return HTBOTTOMLEFT;
            if (OnBottom && OnRight) return HTBOTTOMRIGHT;
            if (OnLeft)              return HTLEFT;
            if (OnRight)             return HTRIGHT;
            if (OnTop)               return HTTOP;
            if (OnBottom)            return HTBOTTOM;
        }

        /* 2. Cek area Titlebar & 3 tombol pojok kanan atas */
        if (ScreenY >= Rc.top + VEA_BORDER_GRAB && ScreenY < Rc.top + VEA_TITLE_HEIGHT)
        {
            LONG BtnTop = Rc.top + (VEA_TITLE_HEIGHT - VEA_CAP_BTN_SIZE) / 2;
            if (ScreenY >= BtnTop && ScreenY < BtnTop + VEA_CAP_BTN_SIZE)
            {
                LONG CloseLeft = Rc.right - VEA_BORDER_GRAB - 4 - VEA_CAP_BTN_SIZE;
                LONG MaxLeft   = CloseLeft - VEA_CAP_BTN_GAP - VEA_CAP_BTN_SIZE;
                LONG MinLeft   = MaxLeft   - VEA_CAP_BTN_GAP - VEA_CAP_BTN_SIZE;

                if (ScreenX >= CloseLeft && ScreenX < CloseLeft + VEA_CAP_BTN_SIZE)
                    return HTCLOSE;
                if (ScreenX >= MaxLeft && ScreenX < MaxLeft + VEA_CAP_BTN_SIZE)
                    return HTMAXBUTTON;
                if (ScreenX >= MinLeft && ScreenX < MinLeft + VEA_CAP_BTN_SIZE)
                    return HTMINBUTTON;
            }

            return HTCAPTION;
        }

        /* 3. Cek Menu Bar */
        LONG TopInset = VEA_TITLE_HEIGHT;
        if (GetMenu(hWnd) != NULL)
        {
            LONG MenuLeft   = Rc.left + VEA_BORDER_GRAB;
            LONG MenuRight  = Rc.right - VEA_BORDER_GRAB;
            LONG MenuTop    = Rc.top + VEA_TITLE_HEIGHT;
            LONG MenuBottom = MenuTop + MENUBAR_HEIGHT;

            if (ScreenX >= MenuLeft && ScreenX < MenuRight &&
                ScreenY >= MenuTop  && ScreenY < MenuBottom)
            {
                return HTMENU;
            }
            TopInset += MENUBAR_HEIGHT;
        }

        ClientL += VEA_BORDER_GRAB;
        ClientT += TopInset;
        ClientR -= VEA_BORDER_GRAB;
        ClientB -= VEA_BORDER_GRAB;
    }

    /* 4. Potong batas dalam dengan scrollbar aktif, lalu hit-test HTVSCROLL / HTHSCROLL */
    LONG SbRight  = (Style & WS_VSCROLL) ? WND_SCROLLBAR_SIZE : 0;
    LONG SbBottom = (Style & WS_HSCROLL) ? WND_SCROLLBAR_SIZE : 0;
    ClientR -= SbRight;
    ClientB -= SbBottom;

    if (SbRight > 0 &&
        ScreenX >= ClientR && ScreenX < (ClientR + SbRight) &&
        ScreenY >= ClientT && ScreenY < ClientB)
    {
        return HTVSCROLL;
    }

    if (SbBottom > 0 &&
        ScreenX >= ClientL && ScreenX < ClientR &&
        ScreenY >= ClientB && ScreenY < (ClientB + SbBottom))
    {
        return HTHSCROLL;
    }

    if (SbRight > 0 && SbBottom > 0 &&
        ScreenX >= ClientR && ScreenX < (ClientR + SbRight) &&
        ScreenY >= ClientB && ScreenY < (ClientB + SbBottom))
    {
        return HTBORDER;
    }

    return HTCLIENT;
}

VOID
UserDefTrackCaptionButton(
    IN HWND   hWnd,
    IN WPARAM HitCode
)
{
    ULONG BtnId = CAPTION_BTN_NONE;
    if (HitCode == HTMINBUTTON) BtnId = CAPTION_BTN_MIN;
    if (HitCode == HTMAXBUTTON) BtnId = CAPTION_BTN_MAX;
    if (HitCode == HTCLOSE)     BtnId = CAPTION_BTN_CLOSE;
    if (BtnId == CAPTION_BTN_NONE) return;

    SetCapture(hWnd);
    VeaUserSetCaptionButtonState(hWnd, BtnId, BtnId);

    BOOLEAN Inside = TRUE;
    MSG Msg;

    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_MOUSEMOVE)
        {
            POINT Pt = { (SHORT)(Msg.lParam & 0xFFFF), (SHORT)((Msg.lParam >> 16) & 0xFFFF) };
            ClientToScreen(hWnd, &Pt);
            Inside = (UserDefNcHitTest(hWnd, Pt.x, Pt.y) == (LRESULT)HitCode);
            VeaUserSetCaptionButtonState(hWnd, Inside ? BtnId : CAPTION_BTN_NONE, BtnId);
        }
        else if (Msg.message == WM_LBUTTONUP)
        {
            break;
        }
        else
        {
            TranslateMessage(&Msg);
            DispatchMessageA(&Msg);
        }
    }

    VeaUserSetCaptionButtonState(hWnd, CAPTION_BTN_NONE, CAPTION_BTN_NONE);
    ReleaseCapture();

    if (Inside)
    {
        LONG Style = GetWindowLongA(hWnd, GWL_STYLE);
        if (HitCode == HTCLOSE)
            SendMessageA(hWnd, WM_SYSCOMMAND, SC_CLOSE, 0);
        else if (HitCode == HTMAXBUTTON)
            SendMessageA(hWnd, WM_SYSCOMMAND, (Style & WS_MAXIMIZE) ? SC_RESTORE : SC_MAXIMIZE, 0);
        else if (HitCode == HTMINBUTTON)
            SendMessageA(hWnd, WM_SYSCOMMAND, (Style & WS_MINIMIZE) ? SC_RESTORE : SC_MINIMIZE, 0);
    }
}

static BOOLEAN
UserDefToggleMoveOutline(
    IN CONST RECT *Rect
)
{
    HDC hdc = GetDC(NULL);
    if (!hdc)
    {
        return FALSE;
    }

    BOOL Drawn = DrawFocusRect(hdc, Rect);
    INT Released = ReleaseDC(NULL, hdc);
    return Drawn && Released != 0;
}

VOID
UserDefDoSizeMoveLoop(
    IN HWND   hWnd,
    IN WPARAM SysCmd,
    IN LPARAM lParam
)
{
    ULONG Cmd     = (ULONG)(SysCmd & 0xFFF0);
    ULONG HitEdge = (ULONG)(SysCmd & 0x000F);
    LONG  Style   = GetWindowLongA(hWnd, GWL_STYLE);

    if ((Style & WS_CHILD) || (Style & WS_MAXIMIZE) || (Style & WS_MINIMIZE))
    {
        return;
    }

    RECT StartRect;
    if (!GetWindowRect(hWnd, &StartRect))
    {
        return;
    }

    POINT StartPt = {
        (SHORT)(lParam & 0xFFFF),
        (SHORT)((lParam >> 16) & 0xFFFF)
    };

    BOOLEAN IsMove = (Cmd == SC_MOVE);
    BOOLEAN CommitMove = FALSE;
    BOOLEAN OutlineVisible = FALSE;
    RECT MoveRect = StartRect;

    SetCapture(hWnd);
    SendMessageA(hWnd, WM_ENTERSIZEMOVE, 0, 0);

    MSG Msg;
    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_LBUTTONUP)
        {
            CommitMove = IsMove;
            break;
        }

        if (Msg.message == WM_CANCELMODE)
        {
            break;
        }

        if (Msg.message == WM_KEYDOWN && Msg.wParam == VK_ESCAPE)
        {
            if (!IsMove)
            {
                MoveWindow(hWnd, StartRect.left, StartRect.top,
                           StartRect.right - StartRect.left,
                           StartRect.bottom - StartRect.top, TRUE);
            }
            break;
        }

        if (Msg.message == WM_MOUSEMOVE)
        {
            if (OutlineVisible)
            {
                UserDefToggleMoveOutline(&MoveRect);
                OutlineVisible = FALSE;
            }

            POINT CurPt = {
                (SHORT)(Msg.lParam & 0xFFFF),
                (SHORT)((Msg.lParam >> 16) & 0xFFFF)
            };
            ClientToScreen(hWnd, &CurPt);

            LONG Dx = CurPt.x - StartPt.x;
            LONG Dy = CurPt.y - StartPt.y;
            RECT NewRect = StartRect;

            if (Cmd == SC_MOVE)
            {
                NewRect.left   += Dx;
                NewRect.right  += Dx;
                NewRect.top    += Dy;
                NewRect.bottom += Dy;

                if (NewRect.top < 0)
                {
                    LONG Shift = -NewRect.top;
                    NewRect.top    += Shift;
                    NewRect.bottom += Shift;
                }

                SendMessageA(hWnd, WM_MOVING, 0, (LPARAM)&NewRect);
                MoveRect = NewRect;
                OutlineVisible = UserDefToggleMoveOutline(&MoveRect);
            }
            else if (Cmd == SC_SIZE)
            {
                const LONG MinW = 140;
                const LONG MinH = 48;

                /* HitEdge: 1=Left, 2=Right, 3=Top, 4=TopLeft, 5=TopRight, 6=Bottom, 7=BottomLeft, 8=BottomRight */
                if (HitEdge == 1 || HitEdge == 4 || HitEdge == 7)
                {
                    NewRect.left += Dx;
                    if (NewRect.right - NewRect.left < MinW) NewRect.left = NewRect.right - MinW;
                }
                if (HitEdge == 2 || HitEdge == 5 || HitEdge == 8)
                {
                    NewRect.right += Dx;
                    if (NewRect.right - NewRect.left < MinW) NewRect.right = NewRect.left + MinW;
                }
                if (HitEdge == 3 || HitEdge == 4 || HitEdge == 5)
                {
                    NewRect.top += Dy;
                    if (NewRect.bottom - NewRect.top < MinH) NewRect.top = NewRect.bottom - MinH;
                }
                if (HitEdge == 6 || HitEdge == 7 || HitEdge == 8)
                {
                    NewRect.bottom += Dy;
                    if (NewRect.bottom - NewRect.top < MinH) NewRect.bottom = NewRect.top + MinH;
                }

                SendMessageA(hWnd, WM_SIZING, HitEdge, (LPARAM)&NewRect);
                MoveRect = NewRect;
                MoveWindow(hWnd, NewRect.left, NewRect.top,
                           NewRect.right - NewRect.left,
                           NewRect.bottom - NewRect.top, TRUE);
            }
        }
        else
        {
            if (OutlineVisible)
            {
                UserDefToggleMoveOutline(&MoveRect);
                OutlineVisible = FALSE;
            }
            TranslateMessage(&Msg);
            DispatchMessageA(&Msg);
            if (IsMove && (MoveRect.left != StartRect.left ||
                           MoveRect.top != StartRect.top ||
                           MoveRect.right != StartRect.right ||
                           MoveRect.bottom != StartRect.bottom) &&
                UserDefToggleMoveOutline(&MoveRect))
            {
                OutlineVisible = TRUE;
            }
        }
    }

    if (OutlineVisible)
    {
        UserDefToggleMoveOutline(&MoveRect);
    }

    ReleaseCapture();
    if (CommitMove &&
        (MoveRect.left != StartRect.left || MoveRect.top != StartRect.top ||
         MoveRect.right != StartRect.right || MoveRect.bottom != StartRect.bottom))
    {
        MoveWindow(hWnd, MoveRect.left, MoveRect.top,
                   MoveRect.right - MoveRect.left,
                   MoveRect.bottom - MoveRect.top, TRUE);
    }
    SendMessageA(hWnd, WM_EXITSIZEMOVE, 0, 0);
}

static VOID
ButtonPaintOwnerDraw(
    IN HWND        hWnd,
    IN HDC         hdc,
    IN LPCRECT     prcPaint,
    IN PCTRL_STATE St
)
{
    DRAWITEMSTRUCT dis;
    RtlZeroMemory(&dis, sizeof(dis));
    dis.CtlType    = ODT_BUTTON;
    dis.CtlID      = St->CtrlId;
    dis.itemID     = 0;
    dis.itemAction = ODA_DRAWENTIRE;
    dis.itemState  = 0;

    if (St->IsPressed && St->IsHovered) dis.itemState |= ODS_SELECTED;
    if (St->IsHovered)                 dis.itemState |= ODS_HOTLIGHT;
    if (St->IsFocused)                 dis.itemState |= ODS_FOCUS;
    if (St->Style & WS_DISABLED)       dis.itemState |= ODS_DISABLED;

    dis.hwndItem = hWnd;
    dis.hDC      = hdc;
    dis.rcItem   = *prcPaint;

    if (St->hParent)
    {
        SendMessageA(
            St->hParent,
            WM_DRAWITEM,
            (WPARAM)St->CtrlId,
            (LPARAM)&dis
        );
    }
}

static VOID
ButtonPaintCheckBox(
    IN HWND        hWnd,
    IN HDC         hdc,
    IN PCTRL_STATE St
)
{
    RECT rcClient;
    GetClientRect(hWnd, &rcClient);

    /* 1. Isi background mengikuti parent (dialog / window) */
    HWND hParent = (HWND)GetWindowLongA(hWnd, GWL_HWNDPARENT);
    HBRUSH hBgBrush = NULL;
    if (hParent)
    {
        hBgBrush = (HBRUSH)SendMessageA(
            hParent,
            WM_CTLCOLORSTATIC,
            (WPARAM)hdc,
            (LPARAM)hWnd
        );
        if (!hBgBrush)
        {
            hBgBrush = (HBRUSH)(ULONG_PTR)GetClassLongA(hParent, GCL_HBRBACKGROUND);
        }
    }
    if (!hBgBrush)
    {
        hBgBrush = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    }
    FillRect(hdc, &rcClient, hBgBrush);

    BOOLEAN Pressed  = (St && St->IsPressed && St->IsHovered);
    BOOLEAN Hovered  = (St && St->IsHovered && !Pressed);
    BOOLEAN Disabled = (St && (St->Style & WS_DISABLED));
    BOOLEAN LeftText = (St && (St->Style & BS_LEFTTEXT));
    ULONG   State    = St ? St->CheckState : BST_UNCHECKED;

    /* 2. Posisi kotak centang 13x13 */
    INT BoxSize = 13;
    INT BoxX = LeftText ? (rcClient.right - BoxSize - 2) : 2;
    INT BoxY = (rcClient.bottom - BoxSize) / 2;
    if (BoxY < 1) BoxY = 1;

    INT BoxR = BoxX + BoxSize - 1;
    INT BoxB = BoxY + BoxSize - 1;

    RECT rcBox = { BoxX + 1, BoxY + 1, BoxR, BoxB };
    ULONG FillCol = Disabled ? 0xFFE4E4E4 : (Pressed ? 0xFFDCEBFA : 0xFFFFFFFF);
    VeaGdiGradientFill(hdc, &rcBox, FillCol, FillCol, TRUE);

    ULONG BoxBorder = Disabled ? 0xFF999999 :
                      Pressed  ? 0xFF2C628B :
                      Hovered  ? 0xFF3C7FB1 : 0xFF707070;
    VeaGdiLineTo(hdc, BoxX, BoxY, BoxR, BoxY, BoxBorder);
    VeaGdiLineTo(hdc, BoxX, BoxB, BoxR, BoxB, BoxBorder);
    VeaGdiLineTo(hdc, BoxX, BoxY, BoxX, BoxB, BoxBorder);
    VeaGdiLineTo(hdc, BoxR, BoxY, BoxR, BoxB, BoxBorder);

    /* 3. Gambar tanda centang atau indeterminate */
    if (State == BST_CHECKED)
    {
        ULONG TickCol = Disabled ? 0xFF808080 : 0xFF1B5E20;
        VeaGdiLineTo(hdc, BoxX + 3, BoxY + 6, BoxX + 5, BoxY + 8, TickCol);
        VeaGdiLineTo(hdc, BoxX + 3, BoxY + 7, BoxX + 5, BoxY + 9, TickCol);
        VeaGdiLineTo(hdc, BoxX + 5, BoxY + 8, BoxX + 9, BoxY + 4, TickCol);
        VeaGdiLineTo(hdc, BoxX + 5, BoxY + 9, BoxX + 9, BoxY + 5, TickCol);
    }
    else if (State == BST_INDETERMINATE)
    {
        ULONG IndCol = Disabled ? 0xFF808080 : 0xFF3C7FB1;
        RECT rcInd = { BoxX + 3, BoxY + 3, BoxR - 2, BoxB - 2 };
        VeaGdiGradientFill(hdc, &rcInd, IndCol, IndCol, TRUE);
    }

    /* 4. Render caption di samping kotak */
    if (St && St->TextLen > 0)
    {
        ULONG TextW = 0, TextH = 0;
        VeaGdiGetTextExtent(St->Text, &TextW, &TextH);

        INT TextX = LeftText ? 2 : (BoxX + BoxSize + 6);
        INT TextY = (rcClient.bottom - (INT)TextH) / 2;
        if (TextY < 1) TextY = 1;

        ULONG TextCol = Disabled ? 0xFF808080 : 0xFF000000;
        VeaGdiDrawText(hdc, TextX, TextY, St->Text, TextCol);
    }
}

static VOID
ButtonPaintPushButton(
    IN HDC         hdc,
    IN LPCRECT     prcPaint,
    IN PCTRL_STATE St
)
{
    INT R = prcPaint->right - 1;
    INT B = prcPaint->bottom - 1;
    BOOLEAN Pressed = (St && St->IsPressed && St->IsHovered);
    BOOLEAN Hovered = (St && St->IsHovered && !Pressed);

    /* 1. Isi gradasi permukaan tombol (Aqua/Silver tint) */
    RECT rcFace = { 1, 1, R, B };
    if (Pressed)
    {
        VeaGdiGradientFill(hdc, &rcFace, 0xFFBDD3E8, 0xFFE3EEF8, TRUE);
    }
    else if (Hovered)
    {
        VeaGdiGradientFill(hdc, &rcFace, 0xFFFAFDFF, 0xFFDFECFA, TRUE);
    }
    else
    {
        VeaGdiGradientFill(hdc, &rcFace, 0xFFF7FAFD, 0xFFD6E2EE, TRUE);
    }

    /* 2. Border luar tombol */
    ULONG BorderCol = Pressed ? 0xFF2C628B : (Hovered ? 0xFF3C7FB1 : 0xFF707070);
    VeaGdiLineTo(hdc, 0, 0, R, 0, BorderCol);
    VeaGdiLineTo(hdc, 0, B, R, B, BorderCol);
    VeaGdiLineTo(hdc, 0, 0, 0, B, BorderCol);
    VeaGdiLineTo(hdc, R, 0, R, B, BorderCol);

    /* 3. Inner specular highlight di sisi atas */
    if (!Pressed && R > 2 && B > 2)
    {
        VeaGdiLineTo(hdc, 1, 1, R - 1, 1, 0xFFFFFFFF);
    }

    /* 4. Render konten tombol: BS_BITMAP / BS_ICON atau teks caption */
    if (St && (St->Style & BS_BITMAP) && St->hImage != NULL)
    {
        HDC hdcMem = CreateCompatibleDC(hdc);
        if (hdcMem)
        {
            HGDIOBJ hOld = SelectObject(hdcMem, (HGDIOBJ)St->hImage);

            INT ImgW = 16, ImgH = 16;
            BITMAP bm;
            if (GetObjectA((HGDIOBJ)St->hImage, sizeof(BITMAP), &bm) > 0)
            {
                ImgW = bm.bmWidth;
                ImgH = bm.bmHeight;
            }

            INT DrawX = ((INT)prcPaint->right - ImgW) / 2;
            INT DrawY = ((INT)prcPaint->bottom - ImgH) / 2;
            if (Pressed)
            {
                DrawX += 1;
                DrawY += 1;
            }

            BitBlt(hdc, DrawX, DrawY, ImgW, ImgH, hdcMem, 0, 0, SRCCOPY);

            SelectObject(hdcMem, hOld);
            DeleteDC(hdcMem);
        }
    }
    else if (St && (St->Style & BS_ICON) && St->hImage != NULL)
    {
        /* TODO: DrawIconEx rata tengah saat HICON siap */
    }
    else if (St && St->TextLen > 0)
    {
        ULONG TextW = 0, TextH = 0;
        VeaGdiGetTextExtent(St->Text, &TextW, &TextH);

        INT TextX = ((INT)prcPaint->right - (INT)TextW) / 2;
        INT TextY = ((INT)prcPaint->bottom - (INT)TextH) / 2;
        if (TextX < 4) TextX = 4;
        if (TextY < 2) TextY = 2;

        if (Pressed)
        {
            TextX += 1;
            TextY += 1;
        }

        VeaGdiDrawText(hdc, TextX, TextY, St->Text, 0xFF000000);
    }
}

LRESULT
CALLBACK
ButtonWndProc(
    HWND hWnd,
    UINT Msg,
    WPARAM wParam,
    LPARAM lParam
)
{
    PCTRL_STATE St = (Msg == WM_CREATE)
                     ? CtrlCreateState(hWnd, lParam)
                     : CtrlFindState(hWnd);

    switch (Msg)
    {
        case WM_CREATE:
            return 0;

        case WM_SETTEXT:
            CtrlSetText(St, (PSTR)lParam);
            InvalidateRect(hWnd, NULL, TRUE);
            return TRUE;

        case WM_MOUSEMOVE:
        {
            if (St)
            {
                RECT rc;
                GetClientRect(hWnd, &rc);

                INT Mx = (SHORT)(lParam & 0xFFFF);
                INT My = (SHORT)((lParam >> 16) & 0xFFFF);
                BOOLEAN NowHovered = (Mx >= rc.left && Mx < rc.right &&
                                      My >= rc.top  && My < rc.bottom);

                if (St->IsHovered != NowHovered)
                {
                    St->IsHovered = NowHovered;
                    if (NowHovered && !St->IsPressed)
                    {
                        SetTimer(hWnd, BTN_HOVER_TIMER_ID, BTN_HOVER_CHECK_MS, NULL);
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
            return 0;
        }

        case WM_TIMER:
        {
            if (wParam == BTN_HOVER_TIMER_ID)
            {
                if (St && !St->IsPressed)
                {
                    POINT pt;
                    RECT rc;
                    GetCursorPos(&pt);
                    ScreenToClient(hWnd, &pt);
                    GetClientRect(hWnd, &rc);

                    if (pt.x < rc.left || pt.x >= rc.right ||
                        pt.y < rc.top  || pt.y >= rc.bottom)
                    {
                        St->IsHovered = FALSE;
                        KillTimer(hWnd, BTN_HOVER_TIMER_ID);
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                }
                else if (!St)
                {
                    KillTimer(hWnd, BTN_HOVER_TIMER_ID);
                }
                return 0;
            }
            break;
        }

        case BM_GETCHECK:
            return St ? (LRESULT)St->CheckState : BST_UNCHECKED;

        case BM_SETCHECK:
        {
            if (!St) return 0;

            ULONG OldState = St->CheckState;

            if (wParam == BST_CHECKED || wParam == BST_INDETERMINATE)
            {
                St->CheckState = (ULONG)wParam;
            }
            else
            {
                St->CheckState = BST_UNCHECKED;
            }

            InvalidateRect(hWnd, NULL, FALSE);
            return (LRESULT)OldState;
        }

        case WM_LBUTTONDOWN:
            if (St)
            {
                St->IsPressed = TRUE;
                St->IsHovered = TRUE;
                SetCapture(hWnd);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_LBUTTONUP:
            if (St && St->IsPressed)
            {
                BOOLEAN ShouldClick = St->IsHovered;
                St->IsPressed = FALSE;
                ReleaseCapture();

                if (ShouldClick)
                {
                    ULONG BtnType = (St->Style & BS_TYPEMASK);
                    if (BtnType == BS_AUTOCHECKBOX)
                    {
                        St->CheckState = (St->CheckState == BST_CHECKED)
                                         ? BST_UNCHECKED
                                         : BST_CHECKED;
                    }
                    else if (BtnType == BS_AUTO3STATE)
                    {
                        St->CheckState = (St->CheckState + 1) % 3;
                    }
                }

                InvalidateRect(hWnd, NULL, FALSE);

                if (ShouldClick && St->hParent)
                {
                    SendMessageA(
                        St->hParent,
                        WM_COMMAND,
                        MAKEWPARAM(St->CtrlId, BN_CLICKED),
                        (LPARAM)hWnd
                    );
                }
            }

            return 0;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            if (hdc)
            {
                ULONG BtnType = St ? (St->Style & BS_TYPEMASK) : BS_PUSHBUTTON;

                if (St && BtnType == BS_OWNERDRAW)
                {
                    ButtonPaintOwnerDraw(hWnd, hdc, &ps.rcPaint, St);
                }
                else if (BtnType == BS_CHECKBOX || BtnType == BS_AUTOCHECKBOX ||
                         BtnType == BS_3STATE   || BtnType == BS_AUTO3STATE)
                {
                    ButtonPaintCheckBox(hWnd, hdc, St);
                }
                else
                {
                    ButtonPaintPushButton(hdc, &ps.rcPaint, St);
                }

                EndPaint(hWnd, &ps);
            }
            return 0;
        }

        case BM_SETIMAGE:
        {
            if (!St) return 0;
            HANDLE OldImg = St->hImage;
            St->ImageType = (ULONG)wParam;
            St->hImage    = (HANDLE)lParam;
            InvalidateRect(hWnd, NULL, FALSE);
            return (LRESULT)OldImg;
        }

        case BM_GETIMAGE:
            if (!St || St->ImageType != (ULONG)wParam) return 0;
            return (LRESULT)St->hImage;

        case WM_NCDESTROY:
            KillTimer(hWnd, BTN_HOVER_TIMER_ID);
            CtrlFreeState(hWnd);
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* EOF */