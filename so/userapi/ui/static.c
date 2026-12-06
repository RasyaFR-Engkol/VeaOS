/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : static.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Static Implementation
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi_priv.h>
#include <userapi.h>
#include <gdiapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 05-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file static.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static ULONG
StaticPrepareText(
    IN  PCSTR Src,
    IN  ULONG SrcLen,
    IN  ULONG Style,
    OUT PSTR  Dst,
    IN  ULONG MaxDst
)
{
    if (!Src || SrcLen == 0 || MaxDst <= 1)
    {
        if (Dst && MaxDst > 0) Dst[0] = '\0';
        return 0;
    }

    BOOLEAN NoPrefix = ((Style & SS_NOPREFIX) != 0);
    ULONG OutLen = 0;

    for (ULONG i = 0; i < SrcLen && OutLen < (MaxDst - 1); i++)
    {
        if (!NoPrefix && Src[i] == '&')
        {
            if (i + 1 < SrcLen && Src[i + 1] == '&')
            {
                Dst[OutLen++] = '&';
                i++;
            }
            /* Single '&' di-strip agar tidak muncul sebagai karakter literal */
            continue;
        }
        Dst[OutLen++] = Src[i];
    }

    Dst[OutLen] = '\0';
    return OutLen;
}

static VOID
StaticDrawWrappedText(
    IN HDC   hdc,
    IN PCSTR Text,
    IN ULONG TextLen,
    IN ULONG Style,
    IN INT   Width,
    IN INT   Height,
    IN ULONG ColorARGB
)
{
    ULONG Type = (Style & SS_TYPEMASK);
    BOOLEAN CanWrap = (Type != SS_LEFTNOWORDWRAP && Type != SS_SIMPLE);
    INT PadX = (Style & SS_SUNKEN) ? 3 : 0;
    INT MaxLineW = Width - (PadX * 2);
    if (MaxLineW <= 4) MaxLineW = Width;

    ULONG SampleW = 0, LineH = 0;
    VeaGdiGetTextExtent("Ag", &SampleW, &LineH);
    if (LineH == 0) LineH = 16;

    /* Pass 1: Pecah menjadi daftar baris (mendukung '\n' sekaligus word-wrap) */
    CHAR Lines[32][MAX_CTRL_TEXT];
    ULONG LineCount = 0;
    ULONG Pos = 0;

    while (Pos < TextLen && LineCount < 32)
    {
        if (Text[Pos] == '\r') { Pos++; continue; }
        if (Text[Pos] == '\n')
        {
            Lines[LineCount][0] = '\0';
            LineCount++;
            Pos++;
            continue;
        }

        ULONG LineLen = 0;
        ULONG LastSpaceIdx = (ULONG)-1;
        ULONG LastSpacePos = Pos;

        while (Pos < TextLen && Text[Pos] != '\n' && Text[Pos] != '\r' && LineLen < (MAX_CTRL_TEXT - 1))
        {
            CHAR Ch = Text[Pos];
            Lines[LineCount][LineLen] = Ch;
            Lines[LineCount][LineLen + 1] = '\0';

            if (Ch == ' ' || Ch == '\t')
            {
                LastSpaceIdx = LineLen;
                LastSpacePos = Pos;
            }

            if (CanWrap && LineLen > 0)
            {
                ULONG CurW = 0, CurH = 0;
                VeaGdiGetTextExtent(Lines[LineCount], &CurW, &CurH);
                if ((INT)CurW > MaxLineW)
                {
                    if (LastSpaceIdx != (ULONG)-1 && LastSpaceIdx > 0)
                    {
                        /* Potong mundur ke spasi terakhir */
                        Lines[LineCount][LastSpaceIdx] = '\0';
                        Pos = LastSpacePos + 1;
                    }
                    else
                    {
                        /* Kata terlalu panjang tanpa spasi: potong per karakter */
                        Lines[LineCount][LineLen] = '\0';
                    }
                    break;
                }
            }

            LineLen++;
            Pos++;
        }

        /* Lewati newline penutup paragraf jika ada */
        if (Pos < TextLen && Text[Pos] == '\r') Pos++;
        if (Pos < TextLen && Text[Pos] == '\n') Pos++;

        LineCount++;
    }

    /* Pass 2: Render tiap baris */
    INT TotalH = (INT)(LineCount * (LineH + 2));
    INT CurY = 2;
    if ((Style & SS_CENTERIMAGE) && TotalH < Height)
    {
        CurY = (Height - TotalH) / 2;
    }

    for (ULONG i = 0; i < LineCount; i++)
    {
        if (Lines[i][0] != '\0')
        {
            ULONG LineW = 0, DummyH = 0;
            VeaGdiGetTextExtent(Lines[i], &LineW, &DummyH);

            INT DrawX = PadX;
            if (Type == SS_CENTER)
            {
                DrawX = (Width - (INT)LineW) / 2;
            }
            else if (Type == SS_RIGHT)
            {
                DrawX = Width - (INT)LineW - PadX;
            }

            VeaGdiDrawText(hdc, DrawX, CurY, Lines[i], ColorARGB);
        }
        CurY += (INT)LineH + 2;
    }
}

/* PUBLIC *****************************************************************/

LRESULT
CALLBACK
StaticWndProc(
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

        case STM_SETIMAGE:
        {
            if (!St) return 0;
            HANDLE OldImg = St->hImage;
            St->ImageType = (ULONG)wParam;
            St->hImage    = (HANDLE)lParam;
            InvalidateRect(hWnd, NULL, TRUE);
            return (LRESULT)OldImg;
        }

        case STM_GETIMAGE:
            if (!St || St->ImageType != (ULONG)wParam) return 0;
            return (LRESULT)St->hImage;

        case WM_ENABLE:
            if (St)
            {
                if (wParam) St->Style &= ~WS_DISABLED;
                else        St->Style |= WS_DISABLED;
                InvalidateRect(hWnd, NULL, TRUE);
            }
            return 0;

        case WM_NCHITTEST:
            if (St && (St->Style & SS_NOTIFY))
            {
                return HTCLIENT;
            }
            return HTTRANSPARENT;

        case WM_LBUTTONUP:
            if (St && (St->Style & SS_NOTIFY) && St->hParent)
            {
                SendMessageA(
                    St->hParent,
                    WM_COMMAND,
                    MAKEWPARAM(St->CtrlId, STN_CLICKED),
                    (LPARAM)hWnd
                );
            }
            return 0;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            if (hdc)
            {
                RECT rcClient;
                GetClientRect(hWnd, &rcClient);
                INT W = rcClient.right - rcClient.left;
                INT H = rcClient.bottom - rcClient.top;
                INT R = W - 1;
                INT B = H - 1;
                ULONG Style = St ? St->Style : SS_LEFT;
                ULONG Type  = (Style & SS_TYPEMASK);

                /* 1. Jalur SS_OWNERDRAW */
                if (Type == SS_OWNERDRAW && St && St->hParent)
                {
                    DRAWITEMSTRUCT dis;
                    RtlZeroMemory(&dis, sizeof(dis));
                    dis.CtlType    = ODT_STATIC;
                    dis.CtlID      = St->CtrlId;
                    dis.itemAction = ODA_DRAWENTIRE;
                    dis.itemState  = (Style & WS_DISABLED) ? ODS_DISABLED : 0;
                    dis.hwndItem   = hWnd;
                    dis.hDC        = hdc;
                    dis.rcItem     = rcClient;

                    SendMessageA(St->hParent, WM_DRAWITEM, (WPARAM)St->CtrlId, (LPARAM)&dis);
                    EndPaint(hWnd, &ps);
                    return 0;
                }

                /* 2. Background brush dari parent */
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
                    hBgBrush = (HBRUSH)GetStockObject(WHITE_BRUSH);
                }

                FillRect(hdc, &ps.rcPaint, hBgBrush);

                /* 3. Render berdasarkan SS_TYPEMASK */
                if (Type == SS_BLACKRECT || Type == SS_GRAYRECT || Type == SS_WHITERECT)
                {
                    ULONG Col = (Type == SS_BLACKRECT) ? 0xFF000000 :
                                (Type == SS_GRAYRECT)  ? 0xFF808080 : 0xFFFFFFFF;
                    VeaGdiGradientFill(hdc, &rcClient, Col, Col, TRUE);
                }
                else if (Type == SS_BLACKFRAME || Type == SS_GRAYFRAME || Type == SS_WHITEFRAME)
                {
                    ULONG Col = (Type == SS_BLACKFRAME) ? 0xFF000000 :
                                (Type == SS_GRAYFRAME)  ? 0xFF808080 : 0xFFFFFFFF;
                    VeaGdiLineTo(hdc, 0, 0, R, 0, Col);
                    VeaGdiLineTo(hdc, 0, B, R, B, Col);
                    VeaGdiLineTo(hdc, 0, 0, 0, B, Col);
                    VeaGdiLineTo(hdc, R, 0, R, B, Col);
                }
                else if (Type == SS_ETCHEDHORZ)
                {
                    VeaGdiLineTo(hdc, 0, 0, R, 0, 0xFF808080);
                    VeaGdiLineTo(hdc, 0, 1, R, 1, 0xFFFFFFFF);
                }
                else if (Type == SS_ETCHEDVERT)
                {
                    VeaGdiLineTo(hdc, 0, 0, 0, B, 0xFF808080);
                    VeaGdiLineTo(hdc, 1, 0, 1, B, 0xFFFFFFFF);
                }
                else if (Type == SS_ETCHEDFRAME)
                {
                    VeaGdiLineTo(hdc, 0, 0, R - 1, 0, 0xFF808080);
                    VeaGdiLineTo(hdc, 0, 0, 0, B - 1, 0xFF808080);
                    VeaGdiLineTo(hdc, 1, B, R, B, 0xFFFFFFFF);
                    VeaGdiLineTo(hdc, R, 1, R, B, 0xFFFFFFFF);
                }
                else if (Type == SS_BITMAP && St && St->hImage != NULL)
                {
                    HDC hdcMem = CreateCompatibleDC(hdc);
                    if (hdcMem)
                    {
                        HGDIOBJ hOld = SelectObject(hdcMem, (HGDIOBJ)St->hImage);

                        INT DrawX = 0;
                        INT DrawY = 0;
                        INT BlitW = W;
                        INT BlitH = H;
                        BITMAP bm;
                        
                        if (GetObjectA((HGDIOBJ)St->hImage, sizeof(BITMAP), &bm) > 0)
                        {
                            BlitW = bm.bmWidth;
                            BlitH = bm.bmHeight;

                            if (Style & SS_CENTERIMAGE)
                            {
                                DrawX = (W - BlitW) / 2;
                                DrawY = (H - BlitH) / 2;
                            }
                        }

                        BitBlt(hdc, DrawX, DrawY, BlitW, BlitH, hdcMem, 0, 0, SRCCOPY);

                        SelectObject(hdcMem, hOld);
                        DeleteDC(hdcMem);
                    }
                }
                else if (Type == SS_ICON && St && St->hImage != NULL)
                {
                    // TODO: DrawIconEx(hdc, 0, 0, (HICON)St->hImage, 0, 0, 0, NULL, DI_NORMAL);
                }
                else if (St && St->Text && St->TextLen > 0)
                {
                    ULONG TextColorARGB;
                    if (Style & WS_DISABLED)
                    {
                        TextColorARGB = 0xFF808080;
                    }
                    else
                    {
                        COLORREF Cr = GetTextColor(hdc);
                        TextColorARGB = 0xFF000000 |
                                        ((Cr & 0x0000FF) << 16) |
                                        (Cr & 0x00FF00) |
                                        ((Cr & 0xFF0000) >> 16);
                    }

                    PSTR CleanBuf = (PSTR)CTRL_ALLOC(St->TextLen + 1);
                    if (CleanBuf)
                    {
                        ULONG CleanLen = StaticPrepareText(
                            St->Text, St->TextLen, Style, CleanBuf, St->TextLen + 1
                        );

                        if (CleanLen > 0)
                        {
                            StaticDrawWrappedText(
                                hdc, CleanBuf, CleanLen, Style, W, H, TextColorARGB
                            );
                        }
                        CTRL_FREE(CleanBuf);
                    }
                }

                /* 4. Border SS_SUNKEN */
                if ((Style & SS_SUNKEN) && R > 1 && B > 1)
                {
                    VeaGdiLineTo(hdc, 0, 0, R, 0, 0xFF808080);
                    VeaGdiLineTo(hdc, 0, 0, 0, B, 0xFF808080);
                    VeaGdiLineTo(hdc, 0, B, R, B, 0xFFFFFFFF);
                    VeaGdiLineTo(hdc, R, 0, R, B, 0xFFFFFFFF);
                }

                EndPaint(hWnd, &ps);
            }
            return 0;
        }

        case WM_NCDESTROY:
            CtrlFreeState(hWnd);
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

/* EOF */