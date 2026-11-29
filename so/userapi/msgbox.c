/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : msgbox.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <userapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 28-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file msgbox.c
 * --------------------------------------------------------------------- */

#define MSGBOX_CLASS_NAME       "VeaMessageBox"
#define MSGBOX_MAX_ACTIVE       8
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

typedef struct _MSGBOX_STATE
{
    BOOLEAN        InUse;
    HWND           hWnd;
    PCSTR          Text;
    UINT           Type;
    INT            Result;
    BOOLEAN        Done;
    INT            CancelId;
    INT            ButtonCount;
    MSGBOX_BTN_DEF Buttons[MSGBOX_MAX_BUTTONS];
    INT            TextX;
    INT            TextY;
    INT            LineHeight;
    INT            FooterY;
} MSGBOX_STATE, *PMSGBOX_STATE;

static MSGBOX_STATE gMsgBoxStates[MSGBOX_MAX_ACTIVE];
static BOOLEAN      gMsgBoxClassRegistered = FALSE;

static
PMSGBOX_STATE
MsgBoxAllocateState(VOID)
{
    for (INT i = 0; i < MSGBOX_MAX_ACTIVE; i++)
    {
        if (!gMsgBoxStates[i].InUse)
        {
            RtlZeroMemory(&gMsgBoxStates[i], sizeof(MSGBOX_STATE));
            gMsgBoxStates[i].InUse = TRUE;
            return &gMsgBoxStates[i];
        }
    }

    return NULL;
}

static
PMSGBOX_STATE
MsgBoxFindState(
    IN HWND hWnd
)
{
    for (INT i = 0; i < MSGBOX_MAX_ACTIVE; i++)
    {
        if (gMsgBoxStates[i].InUse && gMsgBoxStates[i].hWnd == hWnd)
        {
            return &gMsgBoxStates[i];
        }
    }

    return NULL;
}

static
VOID
MsgBoxSetupButtons(IN PMSGBOX_STATE State)
{
    UINT BtnType = State->Type & MB_TYPEMASK;
    State->CancelId = 0;

    switch (BtnType)
    {
        case MB_OKCANCEL:
        {
            State->ButtonCount = 2;
            State->Buttons[0] = (MSGBOX_BTN_DEF){IDOK, "OK"};
            State->Buttons[1] = (MSGBOX_BTN_DEF){IDCANCEL, "Cancel"};
            State->CancelId = IDCANCEL;
            break;
        }

        case MB_ABORTRETRYIGNORE:
        {
            State->ButtonCount = 3;
            State->Buttons[0] = (MSGBOX_BTN_DEF){IDABORT, "Abort"};
            State->Buttons[1] = (MSGBOX_BTN_DEF){IDRETRY, "Retry"};
            State->Buttons[2] = (MSGBOX_BTN_DEF){IDIGNORE, "Ignore"};
            State->CancelId = 0;
            break;
        }

        case MB_YESNOCANCEL:
        {
            State->ButtonCount = 3;
            State->Buttons[0] = (MSGBOX_BTN_DEF){IDYES, "Yes"};
            State->Buttons[1] = (MSGBOX_BTN_DEF){IDNO, "No"};
            State->Buttons[2] = (MSGBOX_BTN_DEF){IDCANCEL, "Cancel"};
            State->CancelId = IDCANCEL;
            break;
        }

        case MB_YESNO:
        {
            State->ButtonCount = 2;
            State->Buttons[0] = (MSGBOX_BTN_DEF){IDYES, "Yes"};
            State->Buttons[1] = (MSGBOX_BTN_DEF){IDNO, "No"};
            State->CancelId = 0;
            break;
        }

        case MB_RETRYCANCEL:
        {
            State->ButtonCount = 2;
            State->Buttons[0] = (MSGBOX_BTN_DEF){IDRETRY, "Retry"};
            State->Buttons[1] = (MSGBOX_BTN_DEF){IDCANCEL, "Cancel"};
            State->CancelId = IDCANCEL;
            break;
        }

        case MB_OK:
        default:
            State->ButtonCount = 1;
            State->Buttons[0]  = (MSGBOX_BTN_DEF){ IDOK,     "OK"     };
            State->CancelId    = IDOK;
            break;
    }
}

static VOID
MsgBoxMeasureText(
    IN PCSTR Text,
    PINT  OutWidth,
    PINT  OutHeight,
    PINT  OutLineH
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
            if (*Ptr != '\r')
            {
                LineBuf[Len++] = *Ptr;
            }
            Ptr++;
        }
        LineBuf[Len] = '\0';

        if (*Ptr == '\n')
        {
            Ptr++;
        }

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
    HDC  hdc,
    UINT IconType,
    INT  X,
    INT  Y
)
{
    ULONG BgTop = 0, BgBot = 0, Border = 0, Fg = 0xFFFFFFFF;
    PCSTR Glyph = NULL;

    switch (IconType)
    {
        case MB_ICONERROR:
            BgTop  = 0xFFE55353;
            BgBot  = 0xFFB81D1D;
            Border = 0xFF8A1414;
            Glyph  = "X";
            break;

        case MB_ICONWARNING:
            BgTop  = 0xFFF7D547;
            BgBot  = 0xFFE0A800;
            Border = 0xFF9C7200;
            Fg     = 0xFF202020;
            Glyph  = "!";
            break;

        case MB_ICONQUESTION:
            BgTop  = 0xFF5CA4E8;
            BgBot  = 0xFF2B6CB0;
            Border = 0xFF1E4E8C;
            Glyph  = "?";
            break;

        case MB_ICONINFORMATION:
            BgTop  = 0xFF4FB3E8;
            BgBot  = 0xFF1F78B4;
            Border = 0xFF155682;
            Glyph  = "i";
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
    INT Gx = X + (MSGBOX_ICON_SIZE - (INT)Gw) / 2;
    INT Gy = Y + (MSGBOX_ICON_SIZE - (INT)Gh) / 2;
    VeaGdiDrawText(hdc, Gx, Gy, Glyph, Fg);
}

static LRESULT
CALLBACK
MsgBoxWndProc(
    HWND   hWnd,
    UINT   Msg,
    WPARAM wParam,
    LPARAM lParam
)
{
    PMSGBOX_STATE St = MsgBoxFindState(hWnd);

    switch (Msg)
    {
        case WM_COMMAND:
        {
            if (St)
            {
                INT CtrlId = (INT)(wParam & 0xFFFF);
                for (INT i = 0; i < St->ButtonCount; i++)
                {
                    if (St->Buttons[i].Id == CtrlId)
                    {
                        St->Result = CtrlId;
                        St->Done   = TRUE;
                        return 0;
                    }
                }
            }
            return 0;
        }

        case WM_CLOSE:
        {
            if (St && St->CancelId != 0)
            {
                St->Result = St->CancelId;
                St->Done   = TRUE;
            }
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            if (hdc && St)
            {
                RECT rcClient;
                GetClientRect(hWnd, &rcClient);

                /* 1. Area body putih */
                RECT rcBody = { 0, 0, rcClient.right, St->FooterY };
                VeaGdiGradientFill(hdc, &rcBody, 0xFFFFFFFF, 0xFFFFFFFF, TRUE);

                /* 2. Area footer abu-abu muda + garis pemisah */
                RECT rcFooter = { 0, St->FooterY + 1, rcClient.right, rcClient.bottom };
                VeaGdiGradientFill(hdc, &rcFooter, 0xFFF0F0F0, 0xFFF0F0F0, TRUE);
                VeaGdiLineTo(hdc, 0, St->FooterY, rcClient.right, St->FooterY, 0xFFD9D9D9);

                /* 3. Ikon jika ada */
                UINT IconType = St->Type & MB_ICONMASK;
                if (IconType != 0)
                {
                    MsgBoxDrawIcon(hdc, IconType, MSGBOX_PAD_X, MSGBOX_PAD_Y);
                }

                /* 4. Render teks pesan per baris */
                if (St->Text && St->Text[0] != '\0')
                {
                    CHAR  LineBuf[256];
                    PCSTR Ptr = St->Text;
                    INT   CurY = St->TextY;

                    while (*Ptr)
                    {
                        INT Len = 0;
                        while (*Ptr && *Ptr != '\n' && Len < (INT)sizeof(LineBuf) - 1)
                        {
                            if (*Ptr != '\r')
                            {
                                LineBuf[Len++] = *Ptr;
                            }
                            Ptr++;
                        }
                        LineBuf[Len] = '\0';

                        if (*Ptr == '\n')
                        {
                            Ptr++;
                        }

                        if (Len > 0)
                        {
                            VeaGdiDrawText(hdc, St->TextX, CurY, LineBuf, 0xFF000000);
                        }
                        CurY += St->LineHeight + MSGBOX_LINE_GAP;
                    }
                }

                EndPaint(hWnd, &ps);
            }
            return 0;
        }

        case WM_DESTROY:
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

INT
MessageBoxA(
    HWND  hWnd,
    PSTR lpText,
    PSTR lpCaption,
    UINT  uType
)
{
    if (!gMsgBoxClassRegistered)
    {
        WNDCLASSA wc;
        RtlZeroMemory(&wc, sizeof(wc));
        wc.lpfnWndProc   = MsgBoxWndProc;
        wc.lpszClassName = MSGBOX_CLASS_NAME;
        RegisterClassA(&wc);
        gMsgBoxClassRegistered = TRUE;
    }

    PMSGBOX_STATE St = MsgBoxAllocateState();
    if (!St)
    {
        return 0;
    }

    St->Text = lpText ? lpText : "";
    St->Type = uType;
    MsgBoxSetupButtons(St);

    /* Hitung ukuran teks & layout client area */
    INT TextW = 0, TextH = 0, LineH = 16;
    MsgBoxMeasureText(St->Text, &TextW, &TextH, &LineH);

    BOOLEAN HasIcon = ((uType & MB_ICONMASK) != 0);
    INT ContentX = MSGBOX_PAD_X + (HasIcon ? (MSGBOX_ICON_SIZE + MSGBOX_ICON_GAP) : 0);
    INT ContentH = (HasIcon && TextH < MSGBOX_ICON_SIZE) ? MSGBOX_ICON_SIZE : TextH;

    INT ButtonsTotalW = (St->ButtonCount * MSGBOX_BTN_W) +
                        ((St->ButtonCount - 1) * MSGBOX_BTN_GAP);

    INT ClientW = ContentX + TextW + MSGBOX_PAD_X;
    if (ClientW < ButtonsTotalW + (MSGBOX_PAD_X * 2))
    {
        ClientW = ButtonsTotalW + (MSGBOX_PAD_X * 2);
    }
    if (ClientW < MSGBOX_MIN_WIDTH)
    {
        ClientW = MSGBOX_MIN_WIDTH;
    }

    INT BodyH   = ContentH + (MSGBOX_PAD_Y * 2);
    INT ClientH = BodyH + MSGBOX_FOOTER_H;

    St->TextX      = ContentX;
    St->TextY      = MSGBOX_PAD_Y + ((ContentH - TextH) / 2);
    St->LineHeight = LineH;
    St->FooterY    = BodyH;

    /* Tambahkan estimasi frame window (border + titlebar) */
    INT WinW = ClientW + 8;
    INT WinH = ClientH + 30;

    /* Posisikan di tengah owner window jika ada, atau fallback ke (200, 180) */
    INT PosX = 200;
    INT PosY = 180;
    if (hWnd)
    {
        RECT rcOwner;
        if (GetWindowRect(hWnd, &rcOwner))
        {
            PosX = rcOwner.left + ((rcOwner.right - rcOwner.left) - WinW) / 2;
            PosY = rcOwner.top  + ((rcOwner.bottom - rcOwner.top) - WinH) / 2;
            if (PosX < 0) PosX = 0;
            if (PosY < 0) PosY = 0;
        }
    }

    HWND hDlg = CreateWindowExA(
        0,
        MSGBOX_CLASS_NAME,
        lpCaption ? lpCaption : "Error",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        PosX,
        PosY,
        WinW,
        WinH,
        hWnd,
        NULL,
        NULL,
        NULL
    );

    if (!hDlg)
    {
        St->InUse = FALSE;
        return 0;
    }

    St->hWnd = hDlg;

    /* Buat child button di area footer (rata kanan) */
    RECT rcActual;
    GetClientRect(hDlg, &rcActual);
    INT ActualW = (rcActual.right > 0) ? rcActual.right : ClientW;

    INT BtnX = ActualW - MSGBOX_PAD_X - ButtonsTotalW;
    INT BtnY = St->FooterY + ((MSGBOX_FOOTER_H - MSGBOX_BTN_H) / 2);

    for (INT i = 0; i < St->ButtonCount; i++)
    {
        CreateWindowExA(
            0,
            "BUTTON",
            (PSTR)St->Buttons[i].Label,
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            BtnX,
            BtnY,
            MSGBOX_BTN_W,
            MSGBOX_BTN_H,
            hDlg,
            (HMENU)(ULONG_PTR)St->Buttons[i].Id,
            NULL,
            NULL
        );
        BtnX += MSGBOX_BTN_W + MSGBOX_BTN_GAP;
    }

    BOOLEAN OwnerWasDisabled = FALSE;
    if (hWnd)
    {
        OwnerWasDisabled = EnableWindow(hWnd, FALSE);
    }

    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);

    /* Modal message loop */
    MSG Msg;
    while (!St->Done && GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&Msg);
        DispatchMessageA(&Msg);
    }

    INT Ret = St->Result;

    if (hWnd && !OwnerWasDisabled)
    {
        EnableWindow(hWnd, TRUE);
    }
    
    DestroyWindow(hDlg);
    St->InUse = FALSE;

    return Ret;
}

/* EOF */