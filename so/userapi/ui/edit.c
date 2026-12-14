/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : edit.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : EDIT WndProc
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi_priv.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file edit.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static ULONG
EditBuildDisplayString(
    IN  PCTRL_STATE St,
    OUT PSTR        OutBuf,
    IN  ULONG       MaxOut
)
{
    OutBuf[0] = '\0';
    if (!St || !St->Text || St->TextLen == 0 || MaxOut <= 1)
    {
        return 0;
    }

    ULONG Len = St->TextLen;
    if (Len >= MaxOut)
    {
        Len = MaxOut - 1;
    }

    if (St->Style & ES_PASSWORD)
    {
        for (ULONG i = 0; i < Len; i++) OutBuf[i] = '*';
    }
    else
    {
        RtlCopyMemory(OutBuf, St->Text, Len);
    }
    OutBuf[Len] = '\0';
    return Len;
}

static INT
EditMeasurePrefixWidth(
    IN PCSTR DispBuf,
    IN ULONG DispLen,
    IN ULONG CharIndex
)
{
    if (CharIndex == 0 || DispLen == 0)
    {
        return 0;
    }
    if (CharIndex > DispLen)
    {
        CharIndex = DispLen;
    }

    CHAR Temp[MAX_CTRL_TEXT];
    RtlCopyMemory(Temp, DispBuf, CharIndex);
    Temp[CharIndex] = '\0';

    ULONG W = 0, H = 0;
    VeaGdiGetTextExtent(Temp, &W, &H);
    return (INT)W;
}

static VOID
EditEnsureCaretVisible(
    IN HWND        hWnd,
    IN PCTRL_STATE St
)
{
    if (!St) return;

    RECT rc;
    GetClientRect(hWnd, &rc);
    INT ViewW = (rc.right - rc.left) - (EDIT_PAD_X * 2);
    if (ViewW <= 4) return;

    CHAR DispBuf[MAX_CTRL_TEXT];
    ULONG DispLen = EditBuildDisplayString(St, DispBuf, sizeof(DispBuf));

    if (St->CaretPos > DispLen)
    {
        St->CaretPos = DispLen;
    }

    INT CaretPx = EditMeasurePrefixWidth(DispBuf, DispLen, St->CaretPos);
    INT TotalPx = EditMeasurePrefixWidth(DispBuf, DispLen, DispLen);

    /* Jika caret keluar ke kiri viewport, tarik ScrollX ke kiri */
    if (CaretPx < St->ScrollX)
    {
        St->ScrollX = CaretPx;
    }
    /* Jika caret keluar ke kanan viewport, dorong ScrollX ke kanan */
    else if (CaretPx > St->ScrollX + ViewW)
    {
        St->ScrollX = CaretPx - ViewW;
    }

    /* Jika teks dihapus dan menyisakan ruang kosong di kanan, rapatkan kembali */
    if (TotalPx <= ViewW)
    {
        St->ScrollX = 0;
    }
    else if (St->ScrollX > TotalPx - ViewW)
    {
        St->ScrollX = TotalPx - ViewW;
    }

    if (St->ScrollX < 0)
    {
        St->ScrollX = 0;
    }
}

static ULONG
EditHitTestCaret(
    IN PCTRL_STATE St,
    IN INT         ClickX
)
{
    if (!St || !St->Text || St->TextLen == 0)
    {
        return 0;
    }

    CHAR DispBuf[MAX_CTRL_TEXT];
    ULONG DispLen = EditBuildDisplayString(St, DispBuf, sizeof(DispBuf));

    INT TargetPx = (ClickX - EDIT_PAD_X) + St->ScrollX;
    if (TargetPx <= 0)
    {
        return 0;
    }

    INT PrevPx = 0;
    for (ULONG i = 1; i <= DispLen; i++)
    {
        INT CurPx = EditMeasurePrefixWidth(DispBuf, DispLen, i);
        INT MidPx = (PrevPx + CurPx) / 2;
        if (TargetPx < MidPx)
        {
            return i - 1;
        }
        PrevPx = CurPx;
    }

    return DispLen;
}

static VOID
EditGetSelectionRange(
    IN  PCTRL_STATE St,
    OUT PULONG      OutStart,
    OUT PULONG      OutEnd
)
{
    if (!St)
    {
        *OutStart = 0;
        *OutEnd   = 0;
        return;
    }

    ULONG A = (St->SelAnchor > St->TextLen) ? St->TextLen : St->SelAnchor;
    ULONG B = (St->CaretPos  > St->TextLen) ? St->TextLen : St->CaretPos;

    if (A <= B)
    {
        *OutStart = A;
        *OutEnd   = B;
    }
    else
    {
        *OutStart = B;
        *OutEnd   = A;
    }
}

static BOOLEAN
EditHasSelection(
    IN PCTRL_STATE St
)
{
    ULONG S, E;
    EditGetSelectionRange(St, &S, &E);
    return (E > S);
}

static BOOLEAN
EditDeleteSelection(
    IN PCTRL_STATE St
)
{
    ULONG S, E;
    EditGetSelectionRange(St, &S, &E);
    if (!St || !St->Text || E <= S)
    {
        return FALSE;
    }

    ULONG DelLen = E - S;
    for (ULONG i = S; i + DelLen <= St->TextLen; i++)
    {
        St->Text[i] = St->Text[i + DelLen];
    }

    St->TextLen  -= DelLen;
    St->CaretPos  = S;
    St->SelAnchor = S;
    return TRUE;
}

static BOOLEAN
EditCopySelectionToClipboard(
    IN HWND        hWnd,
    IN PCTRL_STATE St
)
{
    if (!St || !St->Text || !EditHasSelection(St))
    {
        return FALSE;
    }

    /* Standar Win32: melarang copy/cut dari kotak password (ES_PASSWORD) */
    if (GetWindowLongA(hWnd, GWL_STYLE) & ES_PASSWORD)
    {
        return FALSE;
    }

    ULONG S = 0, E = 0;
    EditGetSelectionRange(St, &S, &E);
    if (E <= S || E > St->TextLen)
    {
        return FALSE;
    }

    SIZE_T CopyLen = (SIZE_T)(E - S);
    if (!OpenClipboard(hWnd))
    {
        return FALSE;
    }

    EmptyClipboard();

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, CopyLen + 1);
    if (!hMem)
    {
        CloseClipboard();
        return FALSE;
    }

    PSTR pDst = (PSTR)GlobalLock(hMem);
    if (pDst)
    {
        RtlCopyMemory(pDst, &St->Text[S], CopyLen);
        pDst[CopyLen] = '\0';
        GlobalUnlock(hMem);
        SetClipboardData(CF_TEXT, hMem);
    }
    else
    {
        GlobalFree(hMem);
    }

    CloseClipboard();
    return TRUE;
}

/* PUBLIC *****************************************************************/

LRESULT
CALLBACK
EditWndProc(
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
            if (St)
            {
                St->CaretPos    = St->TextLen;
                St->SelAnchor   = St->TextLen;
                St->ScrollX     = 0;
                St->IsSelecting = FALSE;
            }
            return 0;

        case WM_SETTEXT:
            CtrlSetText(St, (PSTR)lParam);
            if (St)
            {
                St->CaretPos  = St->TextLen;
                St->SelAnchor = St->TextLen;
                St->ScrollX   = 0;
                EditEnsureCaretVisible(hWnd, St);
            }
            InvalidateRect(hWnd, NULL, TRUE);
            return TRUE;

        case WM_GETTEXT:
        {
            INT MaxCount = (INT)wParam;
            PSTR Dst = (PSTR)lParam;
            if (!St || !Dst || MaxCount <= 0) return 0;

            INT CopyLen = (INT)St->TextLen;
            if (CopyLen >= MaxCount) CopyLen = MaxCount - 1;
            if (CopyLen > 0 && St->Text)
            {
                RtlCopyMemory(Dst, St->Text, (SIZE_T)CopyLen);
            }
            Dst[CopyLen] = '\0';
            return CopyLen;
        }

        case WM_GETTEXTLENGTH:
            return St ? (LRESULT)St->TextLen : 0;

        case EM_GETSEL:
        {
            ULONG S = 0, E = 0;
            EditGetSelectionRange(St, &S, &E);
            if (wParam) *(PULONG)wParam = S;
            if (lParam) *(PULONG)lParam = E;
            return MAKELRESULT((WORD)S, (WORD)E);
        }

        case EM_SETSEL:
        {
            if (!St) return 0;
            LONG Start = (LONG)wParam;
            LONG End   = (LONG)lParam;

            if (Start == -1)
            {
                /* Hapus seleksi */
                St->SelAnchor = St->CaretPos;
            }
            else
            {
                if (Start < 0) Start = 0;
                if ((ULONG)Start > St->TextLen) Start = (LONG)St->TextLen;

                if (End < 0 || (ULONG)End > St->TextLen)
                {
                    End = (LONG)St->TextLen;
                }

                St->SelAnchor = (ULONG)Start;
                St->CaretPos  = (ULONG)End;
            }

            EditEnsureCaretVisible(hWnd, St);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN:
            SetFocus(hWnd);
            if (St)
            {
                INT ClickX = (SHORT)(lParam & 0xFFFF);
                ULONG HitIdx = EditHitTestCaret(St, ClickX);

                /* Jika tahan Shift saat klik, perluas seleksi dari SelAnchor lama */
                if ((GetKeyState(VK_SHIFT) & 0x8000) == 0)
                {
                    St->SelAnchor = HitIdx;
                }

                St->CaretPos     = HitIdx;
                St->IsSelecting  = TRUE;
                St->CaretVisible = TRUE;
                SetCapture(hWnd);

                EditEnsureCaretVisible(hWnd, St);
                SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_MOUSEMOVE:
            if (St && St->IsSelecting)
            {
                INT MoveX = (SHORT)(lParam & 0xFFFF);
                ULONG HitIdx = EditHitTestCaret(St, MoveX);

                if (St->CaretPos != HitIdx)
                {
                    St->CaretPos = HitIdx;
                    EditEnsureCaretVisible(hWnd, St);
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_LBUTTONUP:
            if (St && St->IsSelecting)
            {
                St->IsSelecting = FALSE;
                ReleaseCapture();
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_SETFOCUS:
            if (St)
            {
                St->IsFocused    = TRUE;
                St->CaretVisible = TRUE;
                EditEnsureCaretVisible(hWnd, St);
                SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_KILLFOCUS:
            if (St)
            {
                if (St->IsSelecting)
                {
                    St->IsSelecting = FALSE;
                    ReleaseCapture();
                }
                St->IsFocused    = FALSE;
                St->CaretVisible = FALSE;
                KillTimer(hWnd, EDIT_CARET_TIMER_ID);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_TIMER:
            if (wParam == EDIT_CARET_TIMER_ID)
            {
                if (St && St->IsFocused)
                {
                    St->CaretVisible = !St->CaretVisible;
                    InvalidateRect(hWnd, NULL, FALSE);
                }
                return 0;
            }
            break;

        case WM_KEYDOWN:
        {
            if (!St) return 0;
            BOOLEAN CtrlDown  = ((GetKeyState(VK_CONTROL) & 0x8000) != 0);
            BOOLEAN ShiftDown = ((GetKeyState(VK_SHIFT)   & 0x8000) != 0);
            BOOLEAN Moved     = FALSE;
            BOOLEAN Changed   = FALSE;

            if (St->CaretPos > St->TextLen)
            {
                St->CaretPos = St->TextLen;
            }

            /* Ctrl+A -> Select All */
            if (CtrlDown && (wParam == 'A' || wParam == 'a'))
            {
                SendMessageA(hWnd, EM_SETSEL, 0, (LPARAM)-1);
                return 0;
            }

            /* Ctrl+C atau Ctrl+Insert -> Copy */
            if ((CtrlDown && (wParam == 'C' || wParam == 'c')) ||
                (CtrlDown && wParam == VK_INSERT))
            {
                SendMessageA(hWnd, WM_COPY, 0, 0);
                return 0;
            }

            /* Ctrl+X atau Shift+Delete -> Cut */
            if ((CtrlDown && (wParam == 'X' || wParam == 'x')) ||
                (ShiftDown && wParam == VK_DELETE))
            {
                SendMessageA(hWnd, WM_CUT, 0, 0);
                return 0;
            }

            /* Ctrl+V atau Shift+Insert -> Paste */
            if ((CtrlDown && (wParam == 'V' || wParam == 'v')) ||
                (ShiftDown && wParam == VK_INSERT))
            {
                SendMessageA(hWnd, WM_PASTE, 0, 0);
                return 0;
            }

            switch (wParam)
            {
                case VK_LEFT:
                    if (!ShiftDown && EditHasSelection(St))
                    {
                        ULONG S, E;
                        EditGetSelectionRange(St, &S, &E);
                        St->CaretPos  = S;
                        St->SelAnchor = S;
                        Moved = TRUE;
                    }
                    else if (St->CaretPos > 0)
                    {
                        St->CaretPos--;
                        if (!ShiftDown) St->SelAnchor = St->CaretPos;
                        Moved = TRUE;
                    }
                    else if (!ShiftDown && St->SelAnchor != St->CaretPos)
                    {
                        St->SelAnchor = St->CaretPos;
                        Moved = TRUE;
                    }
                    break;

                case VK_RIGHT:
                    if (!ShiftDown && EditHasSelection(St))
                    {
                        ULONG S, E;
                        EditGetSelectionRange(St, &S, &E);
                        St->CaretPos  = E;
                        St->SelAnchor = E;
                        Moved = TRUE;
                    }
                    else if (St->CaretPos < St->TextLen)
                    {
                        St->CaretPos++;
                        if (!ShiftDown) St->SelAnchor = St->CaretPos;
                        Moved = TRUE;
                    }
                    else if (!ShiftDown && St->SelAnchor != St->CaretPos)
                    {
                        St->SelAnchor = St->CaretPos;
                        Moved = TRUE;
                    }
                    break;

                case VK_HOME:
                    St->CaretPos = 0;
                    if (!ShiftDown) St->SelAnchor = 0;
                    Moved = TRUE;
                    break;

                case VK_END:
                    St->CaretPos = St->TextLen;
                    if (!ShiftDown) St->SelAnchor = St->TextLen;
                    Moved = TRUE;
                    break;

                case VK_DELETE:
                    if (EditHasSelection(St))
                    {
                        EditDeleteSelection(St);
                        Moved   = TRUE;
                        Changed = TRUE;
                    }
                    else if (St->Text && St->CaretPos < St->TextLen)
                    {
                        for (ULONG i = St->CaretPos; i < St->TextLen; i++)
                        {
                            St->Text[i] = St->Text[i + 1];
                        }
                        St->TextLen--;
                        St->SelAnchor = St->CaretPos;
                        Moved   = TRUE;
                        Changed = TRUE;
                    }
                    break;
            }

            if (Moved)
            {
                St->CaretVisible = TRUE;
                EditEnsureCaretVisible(hWnd, St);
                SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                InvalidateRect(hWnd, NULL, FALSE);
            }

            if (Changed && St->hParent)
            {
                SendMessageA(St->hParent, WM_COMMAND, MAKEWPARAM(St->CtrlId, EN_CHANGE), (LPARAM)hWnd);
            }
            return 0;
        }

        case WM_COPY:
            EditCopySelectionToClipboard(hWnd, St);
            return 0;

        case WM_CUT:
            if (EditCopySelectionToClipboard(hWnd, St))
            {
                SendMessageA(hWnd, WM_CLEAR, 0, 0);
            }
            return 0;

        case WM_CLEAR:
            if (St && !(GetWindowLongA(hWnd, GWL_STYLE) & ES_READONLY) && EditHasSelection(St))
            {
                EditDeleteSelection(St);
                St->CaretVisible = TRUE;
                EditEnsureCaretVisible(hWnd, St);
                SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                InvalidateRect(hWnd, NULL, FALSE);

                if (St->hParent)
                {
                    SendMessageA(St->hParent, WM_COMMAND, MAKEWPARAM(St->CtrlId, EN_CHANGE), (LPARAM)hWnd);
                }
            }
            return 0;

        case WM_PASTE:
        {
            if (!St || (GetWindowLongA(hWnd, GWL_STYLE) & ES_READONLY))
            {
                return 0;
            }

            if (!IsClipboardFormatAvailable(CF_TEXT) || !OpenClipboard(hWnd))
            {
                return 0;
            }

            HANDLE hData = GetClipboardData(CF_TEXT);
            if (hData)
            {
                PCSTR pSrc = (PCSTR)GlobalLock(hData);
                if (pSrc)
                {
                    /* Hitung karakter printable yang valid untuk single-line EDIT */
                    ULONG InsertLen = 0;
                    for (ULONG i = 0; pSrc[i] != '\0'; i++)
                    {
                        UCHAR Ch = (UCHAR)pSrc[i];
                        if (Ch >= 32 && Ch <= 126)
                        {
                            InsertLen++;
                        }
                    }

                    if (InsertLen > 0)
                    {
                        if (EditHasSelection(St))
                        {
                            EditDeleteSelection(St);
                        }

                        if (St->CaretPos > St->TextLen)
                        {
                            St->CaretPos = St->TextLen;
                        }

                        if (CtrlEnsureCapacity(St, St->TextLen + InsertLen + 1))
                        {
                            /* Geser teks di kanan kursor sejauh InsertLen */
                            for (LONG i = (LONG)St->TextLen; i >= (LONG)St->CaretPos; i--)
                            {
                                St->Text[i + (LONG)InsertLen] = St->Text[i];
                            }

                            /* Salin karakter valid dari clipboard ke posisi kursor */
                            ULONG WritePos = St->CaretPos;
                            for (ULONG i = 0; pSrc[i] != '\0'; i++)
                            {
                                UCHAR Ch = (UCHAR)pSrc[i];
                                if (Ch >= 32 && Ch <= 126)
                                {
                                    St->Text[WritePos++] = (CHAR)Ch;
                                }
                            }

                            St->CaretPos += InsertLen;
                            St->TextLen  += InsertLen;
                            St->SelAnchor = St->CaretPos;

                            St->CaretVisible = TRUE;
                            EditEnsureCaretVisible(hWnd, St);
                            SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                            InvalidateRect(hWnd, NULL, FALSE);

                            if (St->hParent)
                            {
                                SendMessageA(St->hParent, WM_COMMAND, MAKEWPARAM(St->CtrlId, EN_CHANGE), (LPARAM)hWnd);
                            }
                        }
                    }

                    GlobalUnlock(hData);
                }
            }

            CloseClipboard();
            return 0;
        }

        case WM_CHAR:
        {
            if (!St) return 0;
            CHAR Ch = (CHAR)wParam;
            BOOLEAN TextChanged = FALSE;

            /* Abaikan control char Ctrl+A (0x01) agar tidak dianggap karakter aneh */
            if (Ch == 0x01)
            {
                return 0;
            }

            if (St->CaretPos > St->TextLen)
            {
                St->CaretPos = St->TextLen;
            }

            if (Ch == '\b' || Ch == 0x08)
            {
                if (EditHasSelection(St))
                {
                    EditDeleteSelection(St);
                    TextChanged = TRUE;
                }
                else if (St->Text && St->CaretPos > 0 && St->TextLen > 0)
                {
                    for (ULONG i = St->CaretPos - 1; i < St->TextLen; i++)
                    {
                        St->Text[i] = St->Text[i + 1];
                    }
                    St->CaretPos--;
                    St->TextLen--;
                    St->SelAnchor = St->CaretPos;
                    TextChanged = TRUE;
                }
            }
            else if (Ch >= 32 && Ch <= 126)
            {
                /* Jika ada teks ke-blok, hapus dulu sebelum menyisipkan karakter baru */
                if (EditHasSelection(St))
                {
                    EditDeleteSelection(St);
                }

                if (CtrlEnsureCapacity(St, St->TextLen + 2))
                {
                    for (ULONG i = St->TextLen + 1; i > St->CaretPos; i--)
                    {
                        St->Text[i] = St->Text[i - 1];
                    }
                    St->Text[St->CaretPos] = Ch;
                    St->CaretPos++;
                    St->TextLen++;
                    St->SelAnchor = St->CaretPos;
                    TextChanged = TRUE;
                }
            }

            if (TextChanged)
            {
                St->CaretVisible = TRUE;
                EditEnsureCaretVisible(hWnd, St);
                SetTimer(hWnd, EDIT_CARET_TIMER_ID, EDIT_CARET_BLINK_MS, NULL);
                InvalidateRect(hWnd, NULL, FALSE);

                if (St->hParent)
                {
                    SendMessageA(St->hParent, WM_COMMAND, MAKEWPARAM(St->CtrlId, EN_CHANGE), (LPARAM)hWnd);
                }
            }
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            if (hdc)
            {
                INT R = ps.rcPaint.right - 1;
                INT B = ps.rcPaint.bottom - 1;

                /* 1. Latar belakang putih TextBox */
                FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(WHITE_BRUSH));

                /* 2. Siapkan teks tampilan */
                CHAR DispBuf[MAX_CTRL_TEXT];
                ULONG DispLen = EditBuildDisplayString(St, DispBuf, sizeof(DispBuf));
                ULONG TextW = 0, TextH = 0;

                if (DispLen > 0)
                {
                    VeaGdiGetTextExtent(DispBuf, &TextW, &TextH);

                    INT TextY = ((INT)ps.rcPaint.bottom - (INT)TextH) / 2;
                    if (TextY < 3) TextY = 3;

                    INT BaseX = EDIT_PAD_X - (St ? St->ScrollX : 0);

                    ULONG SelStart = 0, SelEnd = 0;
                    EditGetSelectionRange(St, &SelStart, &SelEnd);
                    if (SelStart > DispLen) SelStart = DispLen;
                    if (SelEnd   > DispLen) SelEnd   = DispLen;

                    /* Gambar seluruh teks hitam lebih dulu */
                    VeaGdiDrawText(hdc, BaseX, TextY, DispBuf, 0xFF000000);

                    /* Jika ada blok seleksi, gambar kotak highlight biru + teks putih di atasnya */
                    if (SelEnd > SelStart)
                    {
                        INT SelStartPx = EditMeasurePrefixWidth(DispBuf, DispLen, SelStart);
                        INT SelEndPx   = EditMeasurePrefixWidth(DispBuf, DispLen, SelEnd);

                        RECT rcSel;
                        rcSel.left   = BaseX + SelStartPx;
                        rcSel.right  = BaseX + SelEndPx;
                        rcSel.top    = 3;
                        rcSel.bottom = B - 2;

                        if (rcSel.left < 1)     rcSel.left = 1;
                        if (rcSel.right > R)    rcSel.right = R;

                        if (rcSel.right > rcSel.left && rcSel.bottom > rcSel.top)
                        {
                            /* Biru seleksi standar Windows (#3399FF) */
                            VeaGdiGradientFill(hdc, &rcSel, 0xFF3399FF, 0xFF3399FF, TRUE);

                            CHAR SelText[MAX_CTRL_TEXT];
                            ULONG SelLen = SelEnd - SelStart;
                            RtlCopyMemory(SelText, &DispBuf[SelStart], SelLen);
                            SelText[SelLen] = '\0';

                            VeaGdiDrawText(hdc, BaseX + SelStartPx, TextY, SelText, 0xFFFFFFFF);
                        }
                    }
                }

                /* 3. Gambar caret berkedip */
                if (St && St->IsFocused && St->CaretVisible)
                {
                    INT CaretPx = EditMeasurePrefixWidth(DispBuf, DispLen, St->CaretPos);
                    INT CaretX  = EDIT_PAD_X + CaretPx - St->ScrollX;

                    if (CaretX >= EDIT_PAD_X - 1 && CaretX <= R - 3 && B > 8)
                    {
                        VeaGdiLineTo(hdc, CaretX, 4, CaretX, B - 4, 0xFF000000);
                    }
                }

                /* 4. Border 3D luar */
                ULONG TopLeftCol = (St && St->IsFocused) ? 0xFF3D7BAD : 0xFF7A7A7A;
                VeaGdiLineTo(hdc, 0, 0, R, 0, TopLeftCol);
                VeaGdiLineTo(hdc, 0, 0, 0, B, TopLeftCol);
                VeaGdiLineTo(hdc, 0, B, R, B, 0xFFD8E4F0);
                VeaGdiLineTo(hdc, R, 0, R, B, 0xFFD8E4F0);

                EndPaint(hWnd, &ps);
            }
            return 0;
        }

        case WM_NCDESTROY:
            KillTimer(hWnd, EDIT_CARET_TIMER_ID);
            CtrlFreeState(hWnd);
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* EOF */