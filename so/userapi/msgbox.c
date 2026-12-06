/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : msgbox.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file msgbox.c
 * --------------------------------------------------------------------- */

#define MSGBOX_MAX_BUTTONS      3
#define MSGBOX_PAD_X            20
#define MSGBOX_PAD_Y            18
#define MSGBOX_ICON_SIZE        32
#define MSGBOX_ICON_GAP         14
#define MSGBOX_BTN_W            80
#define MSGBOX_BTN_H            26
#define MSGBOX_BTN_GAP          10
#define MSGBOX_FOOTER_H         48
#define MSGBOX_MIN_WIDTH        260
#define MSGBOX_LINE_GAP         4

typedef struct _MSGBOX_BTN_DEF
{
    INT   Id;
    PCSTR Label;
} MSGBOX_BTN_DEF;

typedef struct _MSGBOX_CONTEXT
{
    PCSTR          Text;
    UINT           Type;
    INT            CancelId;
    INT            DefaultId;
    INT            ButtonCount;
    MSGBOX_BTN_DEF Buttons[MSGBOX_MAX_BUTTONS];
    INT            TextX;
    INT            TextY;
    INT            LineHeight;
    INT            FooterY;
} MSGBOX_CONTEXT, *PMSGBOX_CONTEXT;

static VOID
MsgBoxSetupButtons(
    IN OUT PMSGBOX_CONTEXT Ctx
)
{
    UINT BtnType = Ctx->Type & MB_TYPEMASK;
    Ctx->CancelId = 0;

    switch (BtnType)
    {
        case MB_OKCANCEL:
            Ctx->ButtonCount = 2;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDOK,     "OK"     };
            Ctx->Buttons[1]  = (MSGBOX_BTN_DEF){ IDCANCEL, "Cancel" };
            Ctx->CancelId    = IDCANCEL;
            break;

        case MB_ABORTRETRYIGNORE:
            Ctx->ButtonCount = 3;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDABORT,  "Abort"  };
            Ctx->Buttons[1]  = (MSGBOX_BTN_DEF){ IDRETRY,  "Retry"  };
            Ctx->Buttons[2]  = (MSGBOX_BTN_DEF){ IDIGNORE, "Ignore" };
            break;

        case MB_YESNOCANCEL:
            Ctx->ButtonCount = 3;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDYES,    "Yes"    };
            Ctx->Buttons[1]  = (MSGBOX_BTN_DEF){ IDNO,     "No"     };
            Ctx->Buttons[2]  = (MSGBOX_BTN_DEF){ IDCANCEL, "Cancel" };
            Ctx->CancelId    = IDCANCEL;
            break;

        case MB_YESNO:
            Ctx->ButtonCount = 2;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDYES, "Yes" };
            Ctx->Buttons[1]  = (MSGBOX_BTN_DEF){ IDNO,  "No"  };
            break;

        case MB_RETRYCANCEL:
            Ctx->ButtonCount = 2;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDRETRY,  "Retry"  };
            Ctx->Buttons[1]  = (MSGBOX_BTN_DEF){ IDCANCEL, "Cancel" };
            Ctx->CancelId    = IDCANCEL;
            break;

        case MB_OK:
        default:
            Ctx->ButtonCount = 1;
            Ctx->Buttons[0]  = (MSGBOX_BTN_DEF){ IDOK, "OK" };
            Ctx->CancelId    = IDOK;
            break;
    }

    INT DefIdx = (INT)((Ctx->Type & MB_DEFMASK) >> 8);
    if (DefIdx < 0 || DefIdx >= Ctx->ButtonCount)
    {
        DefIdx = 0;
    }
    Ctx->DefaultId = Ctx->Buttons[DefIdx].Id;
}

static VOID
MsgBoxMeasureText(
    IN  PCSTR Text,
    OUT PINT  OutWidth,
    OUT PINT  OutHeight,
    OUT PINT  OutLineH
)
{
    ULONG MaxW  = 0;
    ULONG LineH = 16;
    INT   Lines = 0;

    if (!Text || Text[0] == '\0')
    {
        *OutWidth  = 0;
        *OutHeight = (INT)LineH;
        *OutLineH  = (INT)LineH;
        return;
    }

    CHAR  LineBuf[256];
    PCSTR Ptr = Text;

    while (*Ptr)
    {
        INT Len = 0;
        while (*Ptr && *Ptr != '\n' && Len < (INT)sizeof(LineBuf) - 1)
        {
            if (*Ptr != '\r') LineBuf[Len++] = *Ptr;
            Ptr++;
        }
        LineBuf[Len] = '\0';
        if (*Ptr == '\n') Ptr++;

        ULONG W = 0, H = 0;
        if (Len > 0)
        {
            VeaGdiGetTextExtent(LineBuf, &W, &H);
            if (W > MaxW) MaxW = W;
            if (H > LineH) LineH = H;
        }
        Lines++;
    }

    if (Lines < 1) Lines = 1;

    *OutWidth  = (INT)MaxW;
    *OutHeight = (Lines * (INT)LineH) + ((Lines - 1) * MSGBOX_LINE_GAP);
    *OutLineH  = (INT)LineH;
}

static VOID
MsgBoxDrawIcon(
    IN HDC  hdc,
    IN UINT IconType,
    IN INT  X,
    IN INT  Y
)
{
    ULONG BgTop = 0, BgBot = 0, Border = 0, Fg = 0xFFFFFFFF;
    PCSTR Glyph = NULL;

    switch (IconType)
    {
        case MB_ICONERROR:
            BgTop = 0xFFE55353; BgBot = 0xFFB81D1D; Border = 0xFF8A1414; Glyph = "X";
            break;
        case MB_ICONWARNING:
            BgTop = 0xFFF7D547; BgBot = 0xFFE0A800; Border = 0xFF9C7200; Fg = 0xFF202020; Glyph = "!";
            break;
        case MB_ICONQUESTION:
            BgTop = 0xFF5CA4E8; BgBot = 0xFF2B6CB0; Border = 0xFF1E4E8C; Glyph = "?";
            break;
        case MB_ICONINFORMATION:
            BgTop = 0xFF4FB3E8; BgBot = 0xFF1F78B4; Border = 0xFF155682; Glyph = "i";
            break;
        default:
            return;
    }

    INT R = X + MSGBOX_ICON_SIZE - 1;
    INT B = Y + MSGBOX_ICON_SIZE - 1;
    RECT rcIcon = { X + 1, Y + 1, R, B };

    VeaGdiGradientFill(hdc, &rcIcon, BgTop, BgBot, TRUE);
    VeaGdiLineTo(hdc, X, Y, R, Y, Border);
    VeaGdiLineTo(hdc, X, B, R, B, Border);
    VeaGdiLineTo(hdc, X, Y, X, B, Border);
    VeaGdiLineTo(hdc, R, Y, R, B, Border);

    ULONG Gw = 0, Gh = 0;
    VeaGdiGetTextExtent(Glyph, &Gw, &Gh);
    VeaGdiDrawText(hdc,
                   X + (MSGBOX_ICON_SIZE - (INT)Gw) / 2,
                   Y + (MSGBOX_ICON_SIZE - (INT)Gh) / 2,
                   Glyph,
                   Fg);
}

static INT_PTR
CALLBACK
MsgBoxDlgProc(
    HWND   hDlg,
    UINT   Msg,
    WPARAM wParam,
    LPARAM lParam
)
{
    PMSGBOX_CONTEXT Ctx = (PMSGBOX_CONTEXT)(ULONG_PTR)GetWindowLongA(hDlg, GWL_USERDATA);

    switch (Msg)
    {
        case WM_INITDIALOG:
        {
            Ctx = (PMSGBOX_CONTEXT)lParam;
            SetWindowLongA(hDlg, GWL_USERDATA, (LONG)(ULONG_PTR)Ctx);

            if (Ctx && Ctx->DefaultId != 0)
            {
                SendMessageA(hDlg, DM_SETDEFID, (WPARAM)Ctx->DefaultId, 0);
                HWND hDefBtn = GetDlgItem(hDlg, Ctx->DefaultId);
                if (hDefBtn)
                {
                    SetFocus(hDefBtn);
                    return FALSE; /* Fokus sudah diatur manual ke tombol default */
                }
            }
            return TRUE;
        }

        case WM_COMMAND:
        {
            if (Ctx)
            {
                INT CtrlId = (INT)LOWORD(wParam);
                for (INT i = 0; i < Ctx->ButtonCount; i++)
                {
                    if (Ctx->Buttons[i].Id == CtrlId)
                    {
                        EndDialog(hDlg, CtrlId);
                        return TRUE;
                    }
                }
                /* Esc dari IsDialogMessageA mengirim IDCANCEL walau tombolnya cuma OK */
                if (CtrlId == IDCANCEL && Ctx->CancelId != 0)
                {
                    EndDialog(hDlg, Ctx->CancelId);
                    return TRUE;
                }
            }
            return TRUE;
        }

        case WM_CLOSE:
        {
            if (Ctx && Ctx->CancelId != 0)
            {
                EndDialog(hDlg, Ctx->CancelId);
            }
            return TRUE;
        }

        case WM_ERASEBKGND:
            /* Cegah DefDlgProcA menimpa background dengan abu-abu sebelum WM_PAINT */
            return TRUE;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hDlg, &ps);
            if (hdc && Ctx)
            {
                RECT rcClient;
                GetClientRect(hDlg, &rcClient);

                RECT rcBody = { 0, 0, rcClient.right, Ctx->FooterY };
                VeaGdiGradientFill(hdc, &rcBody, 0xFFFFFFFF, 0xFFFFFFFF, TRUE);

                RECT rcFooter = { 0, Ctx->FooterY + 1, rcClient.right, rcClient.bottom };
                VeaGdiGradientFill(hdc, &rcFooter, 0xFFF0F0F0, 0xFFF0F0F0, TRUE);
                VeaGdiLineTo(hdc, 0, Ctx->FooterY, rcClient.right, Ctx->FooterY, 0xFFD9D9D9);

                UINT IconType = Ctx->Type & MB_ICONMASK;
                if (IconType != 0)
                {
                    MsgBoxDrawIcon(hdc, IconType, MSGBOX_PAD_X, MSGBOX_PAD_Y);
                }

                if (Ctx->Text && Ctx->Text[0] != '\0')
                {
                    CHAR  LineBuf[256];
                    PCSTR Ptr  = Ctx->Text;
                    INT   CurY = Ctx->TextY;

                    while (*Ptr)
                    {
                        INT Len = 0;
                        while (*Ptr && *Ptr != '\n' && Len < (INT)sizeof(LineBuf) - 1)
                        {
                            if (*Ptr != '\r') LineBuf[Len++] = *Ptr;
                            Ptr++;
                        }
                        LineBuf[Len] = '\0';
                        if (*Ptr == '\n') Ptr++;

                        if (Len > 0)
                        {
                            VeaGdiDrawText(hdc, Ctx->TextX, CurY, LineBuf, 0xFF000000);
                        }
                        CurY += Ctx->LineHeight + MSGBOX_LINE_GAP;
                    }
                }

                EndPaint(hDlg, &ps);
            }
            return TRUE;
        }
    }

    return FALSE;
}

static PWORD
MsgBoxWriteAnsiAsUtf16(
    OUT PWORD Dst,
    IN  PCSTR Src
)
{
    if (Src)
    {
        while (*Src)
        {
            *Dst++ = (WORD)(UCHAR)(*Src++);
        }
    }
    *Dst++ = 0x0000;
    return Dst;
}

INT
MessageBoxA(
    HWND hWnd,
    PSTR lpText,
    PSTR lpCaption,
    UINT uType
)
{
    MSGBOX_CONTEXT Ctx;
    RtlZeroMemory(&Ctx, sizeof(Ctx));
    Ctx.Text = lpText ? lpText : "";
    Ctx.Type = uType;
    MsgBoxSetupButtons(&Ctx);

    /* 1. Hitung ukuran piksel layout */
    INT TextW = 0, TextH = 0, LineH = 16;
    MsgBoxMeasureText(Ctx.Text, &TextW, &TextH, &LineH);

    BOOLEAN HasIcon = ((uType & MB_ICONMASK) != 0);
    INT ContentX = MSGBOX_PAD_X + (HasIcon ? (MSGBOX_ICON_SIZE + MSGBOX_ICON_GAP) : 0);
    INT ContentH = (HasIcon && TextH < MSGBOX_ICON_SIZE) ? MSGBOX_ICON_SIZE : TextH;

    INT ButtonsTotalW = (Ctx.ButtonCount * MSGBOX_BTN_W) +
                        ((Ctx.ButtonCount - 1) * MSGBOX_BTN_GAP);

    INT ClientW = ContentX + TextW + MSGBOX_PAD_X;
    if (ClientW < ButtonsTotalW + (MSGBOX_PAD_X * 2)) ClientW = ButtonsTotalW + (MSGBOX_PAD_X * 2);
    if (ClientW < MSGBOX_MIN_WIDTH) ClientW = MSGBOX_MIN_WIDTH;

    INT BodyH   = ContentH + (MSGBOX_PAD_Y * 2);
    INT ClientH = BodyH + MSGBOX_FOOTER_H;

    Ctx.TextX      = ContentX;
    Ctx.TextY      = MSGBOX_PAD_Y + ((ContentH - TextH) / 2);
    Ctx.LineHeight = LineH;
    Ctx.FooterY    = BodyH;

    /* 2. Konversi piksel ke Dialog Base Units agar presisi dengan CreateDialogIndirectParamA */
    ULONG FontW = 0, FontH = 0;
    VeaGdiGetTextExtent("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", &FontW, &FontH);
    INT BaseX = (FontW > 0) ? (INT)((FontW / 26 + 1) / 2) : 6;
    INT BaseY = (FontH > 0) ? (INT)FontH : 14;

    PCSTR Caption = lpCaption ? lpCaption : "Error";
    ULONG CapLen = 0;
    while (Caption[CapLen]) CapLen++;

    /* Alokasi buffer DLGTEMPLATE dinamis di heap */
    SIZE_T BufSize = sizeof(DLGTEMPLATE) + (CapLen + 8) * sizeof(WCHAR) +
                     (Ctx.ButtonCount * (sizeof(DLGITEMTEMPLATE) + 32 * sizeof(WCHAR)));
    PUCHAR RawBuf = (PUCHAR)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, BufSize);
    if (!RawBuf)
    {
        return 0;
    }

    LPDLGTEMPLATE Dlg = (LPDLGTEMPLATE)RawBuf;
    Dlg->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    if (hWnd) Dlg->style |= DS_CENTER;
    Dlg->cdit = (WORD)Ctx.ButtonCount;
    Dlg->x    = (short)((200 * 4) / BaseX);
    Dlg->y    = (short)((180 * 8) / BaseY);
    Dlg->cx   = (short)((ClientW * 4 + BaseX - 1) / BaseX);
    Dlg->cy   = (short)((ClientH * 8 + BaseY - 1) / BaseY);

    PWORD Ptr = (PWORD)(Dlg + 1);
    *Ptr++ = 0x0000; /* Menu */
    *Ptr++ = 0x0000; /* Class default WC_DIALOG (#32770) */
    Ptr = MsgBoxWriteAnsiAsUtf16(Ptr, Caption);

    /* 3. Tambahkan item tombol ke dalam template */
    INT BtnX = ClientW - MSGBOX_PAD_X - ButtonsTotalW;
    INT BtnY = Ctx.FooterY + ((MSGBOX_FOOTER_H - MSGBOX_BTN_H) / 2);

    for (INT i = 0; i < Ctx.ButtonCount; i++)
    {
        ULONG_PTR Addr = ((ULONG_PTR)Ptr + 3) & ~(ULONG_PTR)3;
        LPDLGITEMTEMPLATE Item = (LPDLGITEMTEMPLATE)Addr;

        BOOLEAN IsDef = (Ctx.Buttons[i].Id == Ctx.DefaultId);
        Item->style = WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                      (IsDef ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON);
        Item->x  = (short)((BtnX * 4 + BaseX - 1) / BaseX);
        Item->y  = (short)((BtnY * 8 + BaseY - 1) / BaseY);
        Item->cx = (short)((MSGBOX_BTN_W * 4 + BaseX - 1) / BaseX);
        Item->cy = (short)((MSGBOX_BTN_H * 8 + BaseY - 1) / BaseY);
        Item->id = (WORD)Ctx.Buttons[i].Id;

        Ptr = (PWORD)(Item + 1);
        *Ptr++ = 0xFFFF;
        *Ptr++ = 0x0080; /* Atom BUTTON */
        Ptr = MsgBoxWriteAnsiAsUtf16(Ptr, Ctx.Buttons[i].Label);
        *Ptr++ = 0x0000; /* Extra bytes */

        BtnX += MSGBOX_BTN_W + MSGBOX_BTN_GAP;
    }

    INT_PTR Result = DialogBoxIndirectParamA(
        NULL,
        Dlg,
        hWnd,
        MsgBoxDlgProc,
        (LPARAM)&Ctx
    );

    HeapFree(GetProcessHeap(), 0, RawBuf);
    return (Result > 0) ? (INT)Result : 0;
}

/* EOF */