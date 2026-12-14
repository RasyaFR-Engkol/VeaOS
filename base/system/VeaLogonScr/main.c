/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Vea Login Screen UI
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "logon.h"
#include "vz_wrappers.h"
#include <ptfunc.h>
#include <rtl.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
- DATE       : 29-11-2026
- NAME       : RasyaFR-Engkol
- REVISION   : Split pure UI logic from VeaLogon session manager
- --------------------------------------------------------------------- */

static HWND ghLogonWnd  = NULL;
static HWND ghSasWnd    = NULL;
static HWND ghEditUser  = NULL;
static HWND ghEditPass  = NULL;
static HWND ghBtnLogin  = NULL;
static HWND ghLblStatus = NULL;

static
PCSTR
UiFindArg(
    IN PCSTR CmdLine,
    IN PCSTR Flag
)
{
    if (!CmdLine || !Flag) return NULL;

    for (ULONG i = 0; CmdLine[i] != '\0'; i++)
    {
        ULONG j = 0;
        while (Flag[j] != '\0' && CmdLine[i + j] == Flag[j])
        {
            j++;
        }
        if (Flag[j] == '\0')
        {
            return &CmdLine[i + j];
        }
    }
    return NULL;
}

static
VEASTATUS
UiSendKpcRequest(
    IN OUT PLGN_UI_KPC_MSG Msg
)
{
    HANDLE hPort = NULL;
    ANSI_STRING PortName;
    SECURITY_QUALITY_OF_SERVICE Sqos;
    ULONG MaxMsgLen = sizeof(LGN_UI_KPC_MSG);
    VEASTATUS Status;

    RtlInitAnsiString(&PortName, VEALOGON_UI_PORT_NAME);
    RtlZeroMemory(&Sqos, sizeof(Sqos));
    Sqos.Length = sizeof(Sqos);
    Sqos.ImpersonationLevel = SecurityIdentification;

    Status = VzConnectPort(&hPort, &PortName, &Sqos, NULL, NULL, KPC_MODE_MESSAGE, NULL, NULL);
    if (!VEA_SUCCESS(Status) || hPort == NULL)
    {
        return Status;
    }

    Msg->Header.MessageType = KPC_REQUEST;
    Msg->Header.DataLength  = sizeof(LGN_UI_KPC_MSG) - sizeof(KPC_MESSAGE_HEADER);
    Msg->Header.TotalLength = sizeof(LGN_UI_KPC_MSG);

    Status = VzRequestWaitReplyPort(hPort, &Msg->Header, &Msg->Header);
    VeaClose(hPort);

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    return Msg->ReplyStatus;
}

static
VOID
UiSendCredentialsToLogonManager(VOID)
{
    LGN_UI_KPC_MSG Msg;
    VEASTATUS AuthStatus;

    RtlZeroMemory(&Msg, sizeof(Msg));
    Msg.Command = LGN_KPC_SUBMIT_CREDS;
    GetWindowTextA(ghEditUser, Msg.Data.Creds.UserName, sizeof(Msg.Data.Creds.UserName));
    GetWindowTextA(ghEditPass, Msg.Data.Creds.Password, sizeof(Msg.Data.Creds.Password));

    if (Msg.Data.Creds.UserName[0] == '\0')
    {
        SetWindowTextA(ghLblStatus, "Null username is not allowed");
        SetFocus(ghEditUser);
        return;
    }

    SetWindowTextA(ghLblStatus, "Verifying...");

    AuthStatus = UiSendKpcRequest(&Msg);
    RtlZeroMemory(&Msg, sizeof(Msg));
    SetWindowTextA(ghEditPass, "");

    if (VEA_SUCCESS(AuthStatus))
    {
        /* Login / Unlock sukses -> VeaLogonScr selesai tugasnya dan exit */
        PostQuitMessage(0);
        return;
    }

    if (AuthStatus == STATUS_ACCOUNT_RESTRICTION)
    {
        SetWindowTextA(ghLblStatus, "This account is restricted");
        SetFocus(ghEditUser);
    }
    else if (AuthStatus == STATUS_ACCOUNT_DISABLED)
    {
        SetWindowTextA(ghLblStatus, "This account is disabled. Contact your Admin");
    }
    else if (AuthStatus == STATUS_ACCOUNT_LOCKED_OUT)
    {
        SetWindowTextA(ghLblStatus, "This account can't be referenced for now.\n Use another account");
    }
    else
    {
        SetWindowTextA(ghLblStatus, "Username or Password wrong");
        SetFocus(ghEditPass);
    }
}

static
VOID
UiForwardSasCommand(
    IN WORD CtrlId
)
{
    LGN_UI_KPC_MSG Msg;

    RtlZeroMemory(&Msg, sizeof(Msg));
    Msg.Command         = LGN_KPC_SAS_ACTION;
    Msg.Data.Sas.CtrlId = CtrlId;

    UiSendKpcRequest(&Msg);
    PostQuitMessage(0);
}

LRESULT
CALLBACK
SasWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
        {
            CreateWindowExA(
                0, "STATIC", "Keamanan VeaOS - Pilih tindakan:",
                WS_CHILD | WS_VISIBLE,
                20, 16, 320, 22,
                hWnd, (HMENU)ID_LBL_SAS_TITLE, NULL, NULL
            );

            CreateWindowExA(
                0, "BUTTON", "Kunci Komputer (Lock)",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                20, 48, 320, 30,
                hWnd, (HMENU)ID_BTN_SAS_LOCK, NULL, NULL
            );

            CreateWindowExA(
                0, "BUTTON", "Keluar dari Sesi (Logoff)",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                20, 86, 320, 30,
                hWnd, (HMENU)ID_BTN_SAS_LOGOFF, NULL, NULL
            );

            CreateWindowExA(
                0, "BUTTON", "Task Manager",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                20, 124, 320, 30,
                hWnd, (HMENU)ID_BTN_SAS_TASKMGR, NULL, NULL
            );

            CreateWindowExA(
                0, "BUTTON", "Matikan Sistem (Shutdown)",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                20, 162, 320, 30,
                hWnd, (HMENU)ID_BTN_SAS_SHUTDOWN, NULL, NULL
            );

            CreateWindowExA(
                0, "BUTTON", "Batal",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                20, 204, 320, 28,
                hWnd, (HMENU)ID_BTN_SAS_CANCEL, NULL, NULL
            );

            return 0;
        }

        case WM_COMMAND:
        {
            UiForwardSasCommand(LOWORD(wParam));
            return 0;
        }

        case WM_CLOSE:
        {
            UiForwardSasCommand(ID_BTN_SAS_CANCEL);
            return 0;
        }
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

LRESULT
CALLBACK
LgnWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_CREATE:
        {
            CreateWindowExA(
                0, "STATIC", "Selamat datang di VeaOS",
                WS_CHILD | WS_VISIBLE,
                20, 16, 340, 22,
                hWnd, (HMENU)ID_LBL_BANNER, NULL, NULL
            );

            CreateWindowExA(
                0, "STATIC", "Username:",
                WS_CHILD | WS_VISIBLE,
                20, 52, 100, 20,
                hWnd, (HMENU)ID_LBL_USER, NULL, NULL
            );
            ghEditUser = CreateWindowExA(
                0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                125, 49, 230, 26,
                hWnd, (HMENU)ID_EDIT_USER, NULL, NULL
            );

            CreateWindowExA(
                0, "STATIC", "Password:",
                WS_CHILD | WS_VISIBLE,
                20, 88, 100, 20,
                hWnd, (HMENU)ID_LBL_PASS, NULL, NULL
            );
            ghEditPass = CreateWindowExA(
                0, "EDIT", "",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                125, 85, 230, 26,
                hWnd, (HMENU)ID_EDIT_PASS, NULL, NULL
            );

            ghBtnLogin = CreateWindowExA(
                0, "BUTTON", "Login",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                125, 126, 105, 30,
                hWnd, (HMENU)ID_BTN_LOGIN, NULL, NULL
            );
            CreateWindowExA(
                0, "BUTTON", "Shutdown",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                250, 126, 105, 30,
                hWnd, (HMENU)ID_BTN_SHUTDOWN, NULL, NULL
            );

            ghLblStatus = CreateWindowExA(
                0, "STATIC", "Please enter your account",
                WS_CHILD | WS_VISIBLE,
                20, 172, 340, 20,
                hWnd, (HMENU)ID_LBL_STATUS, NULL, NULL
            );

            SetFocus(ghEditUser);
            return 0;
        }

        case WM_COMMAND:
        {
            WORD CtrlId = LOWORD(wParam);
            if (CtrlId == ID_BTN_LOGIN)
            {
                UiSendCredentialsToLogonManager();
                return 0;
            }
            else if (CtrlId == ID_BTN_SHUTDOWN)
            {
                UiForwardSasCommand(ID_BTN_SHUTDOWN);
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            return 0;
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

INT
WINAPI
WinMain(
    IN HINSTANCE hInstance,
    IN HINSTANCE hPrevInstance,
    IN PSTR      lpCmdLine,
    IN INT       nCmdShow
)
{
    WNDCLASSA wc;
    WNDCLASSA sasWc;
    INT DlgW = 380;
    INT DlgH = 235;
    INT SasW = 360;
    INT SasH = 275;
    MSG Msg;
    PCSTR LockUser;

    DPRINT("[VeaLogonScr] lpCmdLine='%s\n",
       lpCmdLine ? lpCmdLine : "(null)");

    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    RtlZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc   = LgnWndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "VeaLogonWindowClass";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassA(&wc))
    {
        return 1;
    }

    RtlZeroMemory(&sasWc, sizeof(sasWc));
    sasWc.lpfnWndProc   = SasWndProc;
    sasWc.hInstance     = hInstance;
    sasWc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    sasWc.lpszClassName = "VeaSasSecurityClass";
    sasWc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);

    if (!RegisterClassA(&sasWc))
    {
        return 1;
    }

    ghLogonWnd = CreateWindowExA(
        0,
        "VeaLogonWindowClass",
        "VeaOS Security - Log On",
        WS_OVERLAPPED | WS_CAPTION | WS_VISIBLE,
        (800 - DlgW) / 2, (600 - DlgH) / 2, DlgW, DlgH,
        NULL, NULL, hInstance, NULL
    );
    if (!ghLogonWnd)
    {
        return 1;
    }

    ghSasWnd = CreateWindowExA(
        0,
        "VeaSasSecurityClass",
        "VeaOS SAS",
        WS_OVERLAPPED | WS_CAPTION,
        (800 - SasW) / 2, (600 - SasH) / 2, SasW, SasH,
        NULL, NULL, hInstance, NULL
    );
    if (!ghSasWnd)
    {
        return 1;
    }

    LockUser = UiFindArg(lpCmdLine, "/lock:");
    if (UiFindArg(lpCmdLine, "/sas") != NULL)
    {
        ShowWindow(ghLogonWnd, SW_HIDE);
        ShowWindow(ghSasWnd, SW_SHOW);
    }
    else if (LockUser != NULL)
    {
        if (LockUser[0] != '\0')
        {
            SetWindowTextA(ghEditUser, LockUser);
        }
        SetWindowTextA(ghLblStatus, "Session locked. Enter your password");
        ShowWindow(ghLogonWnd, nCmdShow);
        SetFocus(ghEditPass);
    }
    else
    {
        ShowWindow(ghLogonWnd, nCmdShow);
    }

    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_KEYDOWN)
        {
            if (Msg.wParam == VK_TAB)
            {
                if (Msg.hwnd == ghEditUser)
                {
                    SetFocus(ghEditPass);
                    continue;
                }
                else if (Msg.hwnd == ghEditPass)
                {
                    SetFocus(ghBtnLogin);
                    continue;
                }
                else if (Msg.hwnd == ghBtnLogin)
                {
                    SetFocus(ghEditUser);
                    continue;
                }
            }
            else if (Msg.wParam == VK_RETURN)
            {
                if (Msg.hwnd == ghEditUser || Msg.hwnd == ghEditPass || Msg.hwnd == ghBtnLogin)
                {
                    UiSendCredentialsToLogonManager();
                    continue;
                }
            }
        }

        TranslateMessage(&Msg);
        DispatchMessageA(&Msg);
    }

    return (INT)Msg.wParam;
}

/* EOF */