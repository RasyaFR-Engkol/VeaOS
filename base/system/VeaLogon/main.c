/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "../VeaLogonScr/logon.h"
#include "veamm.h"
#include <psdk/kernelapi.h>
#include <psdk/securapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file main.c
 * --------------------------------------------------------------------- */

#define WM_LOGON_SHELL_EXITED   (WM_APP + 1)
#define DEFAULT_SHELL_PATH      "D1P1:/VeaOS/explorer.elf"
#define LOGONSCR_PATH           "D1P1:/VeaOS/SystemReserved/VeaLogonScr.elf"

#define SERVICES_PATH           "D1P1:/VeaOS/services.elf"
#define SERVICES_READY_EVENT    "/BaseNamedObjects/ServicesReady"

static HDESK   ghDeskDefault       = NULL;
static HDESK   ghDeskWinlogon      = NULL;
static HWND    ghNotifyWnd         = NULL; /* Window hidden penerima WM_SAS & IPC UI */
static HWND    ghUiScrWnd          = NULL; /* Handle window utama VeaLogonScr.elf */
static HANDLE  ghLsaHandle         = NULL;
static ULONG   gAuthPackageId      = 0;
static HANDLE  ghShellProcess      = NULL;
static HANDLE  ghUserToken         = NULL;
static BOOLEAN gbIntentionalLogoff = FALSE;
static BOOLEAN gbSessionLocked     = FALSE;
static CHAR    gszActiveUser[64]   = { 0 };

/* Forward declarations dari kode lamamu */
static BOOLEAN LogonLaunchUserShell(IN PCHAR ImagePath, IN HANDLE UserToken);
static VOID    LogonPerformShutdown(VOID);

#define DEFAULT_SYSTEM_DIR  "D1P1:/VeaOS/"

static
BOOLEAN
LogonHasPathPrefix(
    IN PCSTR Path
)
{
    if (Path == NULL || Path[0] == '\0')
    {
        return FALSE;
    }

    if (Path[0] == '/')
    {
        return TRUE;
    }

    for (ULONG i = 0; Path[i] != '\0'; i++)
    {
        if (Path[i] == ':')
        {
            return TRUE;
        }
    }

    return FALSE;
}

static
VOID
LogonResolveShellPath(
    OUT PCHAR ShellPath,
    IN  ULONG BufferSize
)
{
    HANDLE hKey = NULL;
    CHAR RawShell[256];

    RtlZeroMemory(RawShell, sizeof(RawShell));

    if (VEA_SUCCESS(LogonOpenRegKey(&hKey, VEALOGON_REG_PATH)))
    {
        LogonQueryRegString(hKey, "Shell", RawShell, sizeof(RawShell), DEFAULT_SHELL_PATH);
        VeaClose(hKey);
    }
    else
    {
        RtlCopyRawStringN(RawShell, DEFAULT_SHELL_PATH, sizeof(RawShell) - 1);
    }

    RtlCopyRawStringN(ShellPath, RawShell, BufferSize - 1); 
}

static
BOOL
StartServicesManager(VOID)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    RtlZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    RtlZeroMemory(&pi, sizeof(pi));

    KdPrintf("[VeaLogon] Starting Service Control Manager (%s)...\n", SERVICES_PATH);

    if (!CreateProcessA(
            SERVICES_PATH,
            NULL,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &si,
            &pi))
    {
        KdPrintf("[VeaLogon] Failed to start services.elf\n");
        return FALSE;
    }

    if (pi.hThread != NULL)
    {
        VeaClose(pi.hThread);
    }
    if (pi.hProcess != NULL)
    {
        VeaClose(pi.hProcess);
    }

    return TRUE;
}

static
VOID
WaitForServices(
    IN HANDLE hServicesEvent
)
{
    if (hServicesEvent != NULL)
    {
        KdPrintf("[VeaLogon] Waiting for SCM auto-start services...\n");
        VeaWaitForSingleObject(hServicesEvent, FALSE, NULL);
        VeaClose(hServicesEvent);
        KdPrintf("[VeaLogon] Services are ready.\n");
    }
}

static
BOOLEAN
StartLsass(VOID)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    RtlZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    RtlZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(
            LSASS_PATH,
            NULL,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            NULL,
            &si,
            &pi))
    {
        KdPrintf("[VeaLogon] Failed to start lsass.elf\n");
        return FALSE;
    }

    if (pi.hThread != NULL)
    {
        VeaClose(pi.hThread);
    }
    if (pi.hProcess != NULL)
    {
        VeaClose(pi.hProcess);
    }

    return TRUE;
}

static
VOID
WaitForLsass(
    IN HANDLE hLsaEvent
)
{
    if (hLsaEvent != NULL)
    {
        KdPrintf("[VeaLogon] Waiting for LSASS authentication port...\n");
        VeaWaitForSingleObject(hLsaEvent, FALSE, NULL);
        VeaClose(hLsaEvent);
        KdPrintf("[VeaLogon] LSASS is ready.\n");
    }
}

static
VOID
LogonEnsureUiProcessRunning(
    IN ULONG InitialModeMsg,
    IN WPARAM wParam
)
{
    if (ghDeskWinlogon != NULL)
    {
        SwitchDesktop(ghDeskWinlogon);
    }

    ghUiScrWnd = FindWindowA("VeaLogonWindowClass", NULL);
    if (ghUiScrWnd == NULL)
    {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;

        RtlZeroMemory(&si, sizeof(si));
        si.cb        = sizeof(si);
        si.lpDesktop = "Winlogon"; /* UI terkunci ketat di desktop Winlogon */

        RtlZeroMemory(&pi, sizeof(pi));
        if (CreateProcessA(LOGONSCR_PATH, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        {
            VeaClose(pi.hThread);
            VeaClose(pi.hProcess);
        }
        return;
    }

    PostMessageA(ghUiScrWnd, InitialModeMsg, wParam, 0);
}

static
VOID
LogonHandleSubmittedCredentials(
    IN PCSTR UserName,
    IN PCSTR Password
)
{
    MSV1_0_INTERACTIVE_LOGON Creds;
    HANDLE NewToken = NULL;
    LUID LogonId;
    CHAR ShellPath[256];
    VEASTATUS SubStatus = STATUS_SUCCESS;
    VEASTATUS Status;

    if (ghUiScrWnd == NULL)
    {
        ghUiScrWnd = FindWindowA("VeaLogonWindowClass", NULL);
    }

    DPRINT("[VeaLogon] Auth start: User='%s', LsaHandle=%p, PkgId=%lu, UiWnd=%p\n",
           UserName ? UserName : "(null)", ghLsaHandle, gAuthPackageId, ghUiScrWnd);

    /* 1. Jika sesi sedang dikunci, pastikan username sama dengan pemilik sesi */
    if (gbSessionLocked && gszActiveUser[0] != '\0')
    {
        if (!RtlRawStringEqual((PCHAR)UserName, gszActiveUser))
        {
            if (ghUiScrWnd != NULL)
            {
                PostMessageA(ghUiScrWnd, WM_UISCR_SET_STATUS, 0, STATUS_ACCOUNT_RESTRICTION);
            }
            return;
        }
    }

    /* 2. Autentikasi lewat LSASS (/LsaAuthenticationPort -> msv1_0.so -> SAM.vkey) */
    RtlZeroMemory(&Creds, sizeof(Creds));
    Creds.MessageType = MsV1_0InteractiveLogon;
    RtlCopyRawStringN(Creds.LogonDomainName, "VEATHORITAS", sizeof(Creds.LogonDomainName) - 1);
    RtlCopyRawStringN(Creds.UserName, UserName, sizeof(Creds.UserName) - 1);
    RtlCopyRawStringN(Creds.Password, Password, sizeof(Creds.Password) - 1);

    Status = LsaLogonUser(
        ghLsaHandle,
        gAuthPackageId,
        2, /* Interactive */
        &Creds,
        sizeof(Creds),
        &NewToken,
        &LogonId,
        &SubStatus
    );
    RtlZeroMemory(&Creds, sizeof(Creds));

    DPRINT("[VeaLogon] LsaLogonUser -> Status=0x%08X, SubStatus=0x%08X, Token=%p\n",
           Status, SubStatus, NewToken);

    if (!VEA_SUCCESS(Status))
    {
        if (ghUiScrWnd != NULL)
        {
            PostMessageA(ghUiScrWnd, WM_UISCR_SET_STATUS, 0, Status);
        }
        return;
    }

    /* 3. Cabang Unlock: tutup token sementara & balik ke Desktop Default */
    if (ghShellProcess != NULL)
    {
        if (NewToken != NULL)
        {
            VeaClose(NewToken);
        }
        gbSessionLocked = FALSE;
        if (ghDeskDefault != NULL)
        {
            SwitchDesktop(ghDeskDefault);
        }
        return;
    }

    /* 4. Cabang Login Baru: simpan token, pindah ke Default, spawn explorer.elf */
    ghUserToken         = NewToken;
    gbIntentionalLogoff = FALSE;
    gbSessionLocked     = FALSE;
    RtlCopyRawStringN(gszActiveUser, UserName, sizeof(gszActiveUser) - 1);

    if (ghDeskDefault != NULL)
    {
        SwitchDesktop(ghDeskDefault);
    }

    LogonResolveShellPath(ShellPath, sizeof(ShellPath));

    DPRINT("[VeaLogon] Launching shell: %s\n", ShellPath);

    if (!LogonLaunchUserShell(ShellPath, ghUserToken))
    {
        DPRINT("[VeaLogon] LogonLaunchUserShell FAILED!\n");
        VeaClose(ghUserToken);
        ghUserToken = NULL;
        RtlZeroMemory(gszActiveUser, sizeof(gszActiveUser));
        LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, FALSE);
    }
}

static
ULONG
VEAPI
LogonShellWaitThread(
    IN PVOID Context
)
{
    HANDLE hProcess = (HANDLE)Context;

    if (hProcess != NULL)
    {
        VeaWaitForSingleObject(hProcess, FALSE, NULL);
        VeaClose(hProcess);
    }

    if (ghNotifyWnd != NULL)
    {
        if (!PostMessageA(ghNotifyWnd, WM_LOGON_SHELL_EXITED, 0, 0))
        {
            SendMessageA(ghNotifyWnd, WM_LOGON_SHELL_EXITED, 0, 0);
        }
    }

    return (ULONG)VeaTerminateThread(NtCurrentThread(), STATUS_SUCCESS);
}

static
BOOLEAN
LogonSpawnOnDefaultDesktop(
    IN  PCHAR   ImagePath,
    IN  HANDLE  UserToken OPTIONAL,
    OUT PHANDLE OutProcessHandle OPTIONAL
)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    BOOL Created;

    UNREFERENCED_PARAMETER(UserToken);

    if (OutProcessHandle != NULL)
    {
        *OutProcessHandle = NULL;
    }

    RtlZeroMemory(&si, sizeof(si));
    si.cb        = sizeof(si);
    si.lpDesktop = "Default";

    RtlZeroMemory(&pi, sizeof(pi));

    /* TODO: Ganti ke CreateProcessAsUserA(UserToken, ...) saat API-nya siap */
    Created = CreateProcessA(
        NULL, ImagePath, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi
    );
    if (!Created)
    {
        return FALSE;
    }

    if (pi.hThread != NULL)
    {
        VeaClose(pi.hThread);
    }

    if (OutProcessHandle != NULL)
    {
        *OutProcessHandle = pi.hProcess;
    }
    else if (pi.hProcess != NULL)
    {
        VeaClose(pi.hProcess);
    }

    return TRUE;
}

static
BOOLEAN
LogonLaunchUserShell(
    IN PCHAR  ImagePath,
    IN HANDLE UserToken
)
{
    HANDLE hShell = NULL;
    HANDLE hWaitThread = NULL;
    VEASTATUS Status;

    if (!LogonSpawnOnDefaultDesktop(ImagePath, UserToken, &hShell) || hShell == NULL)
    {
        return FALSE;
    }

    ghShellProcess = hShell;

    Status = RtlCreateUserThread(
        NtCurrentProcess(), NULL, FALSE, 0, 0, 0,
        LogonShellWaitThread, ghShellProcess, &hWaitThread, NULL
    );
    if (!VEA_SUCCESS(Status) || hWaitThread == NULL)
    {
        VeaTerminateProcess(ghShellProcess, Status);
        VeaClose(ghShellProcess);
        ghShellProcess = NULL;
        return FALSE;
    }

    VeaClose(hWaitThread);
    return TRUE;
}

static
VOID
LogonPerformShutdown(VOID)
{
    if (ghShellProcess != NULL)
    {
        gbIntentionalLogoff = TRUE;
        VeaTerminateProcess(ghShellProcess, STATUS_SUCCESS);
    }

    if (ghUiScrWnd != NULL)
    {
        PostMessageA(ghUiScrWnd, WM_UISCR_SET_STATUS, 0, STATUS_SHUTDOWN_IN_PROGRESS);
    }
    /* TODO: Panggil syscall shutdown kernel */
}

LRESULT
CALLBACK
VeaLogonNotifyWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    switch (Msg)
    {
        case WM_SAS:
        {
            if (ghShellProcess == NULL)
            {
                LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, FALSE);
            }
            else if (gbSessionLocked)
            {
                LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, TRUE);
            }
            else
            {
                LogonEnsureUiProcessRunning(WM_UISCR_SHOW_SAS, 0);
            }
            return 0;
        }

        case WM_COPYDATA:
        {
            DPRINT("WM_COPYDATA\n");
            PCOPYDATASTRUCT Cds = (PCOPYDATASTRUCT)lParam;
            if (Cds != NULL && Cds->dwData == LGN_CMD_SUBMIT_CREDS &&
                Cds->cbData == sizeof(LGN_CREDENTIAL_PACKET))
            {
                DPRINT("WM_COPYDATA handled\n");
                PLGN_CREDENTIAL_PACKET Pkt = (PLGN_CREDENTIAL_PACKET)Cds->lpData;
                LogonHandleSubmittedCredentials(Pkt->UserName, Pkt->Password);
                return TRUE;
            }

            DPRINT("WM_COPYDATA not handled\n");
            break;
        }

        case WM_LOGON_SHELL_EXITED:
        {
            ghShellProcess = NULL;

            if (!gbIntentionalLogoff && ghUserToken != NULL)
            {
                if (LogonLaunchUserShell(DEFAULT_SHELL_PATH, ghUserToken))
                {
                    if (!gbSessionLocked && ghDeskDefault != NULL)
                    {
                        SwitchDesktop(ghDeskDefault);
                    }
                    return 0;
                }
            }

            /* Logoff bersih: tutup token user & tampilkan VeaLogonScr */
            if (ghUserToken != NULL)
            {
                VeaClose(ghUserToken);
                ghUserToken = NULL;
            }
            gbIntentionalLogoff = FALSE;
            gbSessionLocked     = FALSE;
            RtlZeroMemory(gszActiveUser, sizeof(gszActiveUser));

            LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, FALSE);
            return 0;
        }

        case WM_LGN_SAS_ACTION:
        {
            WORD CtrlId = LOWORD(wParam);

            if (CtrlId == ID_BTN_SAS_LOCK)
            {
                gbSessionLocked = TRUE;
                LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, TRUE);
            }
            else if (CtrlId == ID_BTN_SAS_LOGOFF)
            {
                gbIntentionalLogoff = TRUE;
                gbSessionLocked     = FALSE;
                if (ghShellProcess != NULL)
                {
                    VeaTerminateProcess(ghShellProcess, STATUS_SUCCESS);
                }
                else
                {
                    LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, FALSE);
                }
            }
            else if (CtrlId == ID_BTN_SAS_TASKMGR)
            {
                if (ghDeskDefault != NULL)
                {
                    SwitchDesktop(ghDeskDefault);
                }
                /* LogonSpawnOnDefaultDesktop(DEFAULT_TASKMGR_PATH, ghUserToken, NULL); */
            }
            else if (CtrlId == ID_BTN_SAS_SHUTDOWN || CtrlId == ID_BTN_SHUTDOWN)
            {
                LogonPerformShutdown();
            }
            else if (CtrlId == ID_BTN_SAS_CANCEL)
            {
                if (ghDeskDefault != NULL)
                {
                    SwitchDesktop(ghDeskDefault);
                }
            }
            return 0;
        }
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
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);
    UNREFERENCED_PARAMETER(nCmdShow);

    /* 1. Siapkan Desktop 'Default' dan 'Winlogon' */
    ghDeskDefault = OpenDesktopA("Default", 0, FALSE, VEA_GENERIC_ALL);
    if (ghDeskDefault == NULL)
    {
        ghDeskDefault = CreateDesktopA("Default", NULL, NULL, 0, VEA_GENERIC_ALL, NULL);
    }

    ghDeskWinlogon = CreateDesktopA("Winlogon", NULL, NULL, 0, VEA_GENERIC_ALL, NULL);
    if (ghDeskWinlogon != NULL)
    {
        SetThreadDesktop(ghDeskWinlogon);
        SwitchDesktop(ghDeskWinlogon);
    }

    /* 2. Konek ke LSASS (/LsaAuthenticationPort) */
    OBJECT_ATTRIBUTES EvtAttr;
    ANSI_STRING EvtName;
    HANDLE hLsaEvent = NULL;

    RtlInitAnsiString(&EvtName, LSA_INIT_EVENT_NAME);
    RtlZeroMemory(&EvtAttr, sizeof(OBJECT_ATTRIBUTES));
    EvtAttr.ObjectName = &EvtName;

    VeaCreateEvent(&hLsaEvent, EVENT_ALL_ACCESS, &EvtAttr, NotificationEvent, FALSE);

    if (!StartLsass())
    {
        return 1;
    }

    WaitForLsass(hLsaEvent);
    
    if (VEA_SUCCESS(LsaConnectUntrusted(&ghLsaHandle)))
    {
        LsaLookupAuthenticationPackage(
            ghLsaHandle,
            MSV1_0_PACKAGE_NAME,
            &gAuthPackageId
        );
    }

    /* 2b. Jalankan SCM (services.elf) & tunggu auto-start services (mis. audiosrv.elf) */
    HANDLE hServicesEvent = NULL;
    ANSI_STRING SvcEvtName;
    OBJECT_ATTRIBUTES SvcEvtAttr;

    RtlInitAnsiString(&SvcEvtName, SERVICES_READY_EVENT);
    InitializeObjectAttributes(&SvcEvtAttr, &SvcEvtName, OBJ_OPENIF, NULL, NULL);

    VeaCreateEvent(&hServicesEvent, EVENT_ALL_ACCESS, &SvcEvtAttr, NotificationEvent, FALSE);

    if (StartServicesManager())
    {
        WaitForServices(hServicesEvent);
    }
    else if (hServicesEvent != NULL)
    {
        VeaClose(hServicesEvent);
    }

    /* 3. Bikin hidden notify window untuk menerima WM_SAS & pesan dari VeaLogonScr */
    WNDCLASSA wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc   = VeaLogonNotifyWndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = VEALOGON_NOTIFY_CLASS;

    if (!RegisterClassA(&wc))
    {
        return 1;
    }

    ghNotifyWnd = CreateWindowExA(
        0, VEALOGON_NOTIFY_CLASS, "VeaLogonNotify",
        0, 0, 0, 0, 0,
        NULL, NULL, hInstance, NULL
    );
    if (ghNotifyWnd == NULL)
    {
        return 1;
    }

    SetLogonNotifyWindow(ghNotifyWnd);

    /* 4. Cek AutoAdminLogin dari SOFTWARE.vkey (jika 1, langsung login tanpa VeaLogonScr) */
    /* TODO: Query VeaTeam/VeaOS/CurrentVersion/VeaLogonScr/AutoAdminLogin
       Jika == 1 -> LogonHandleSubmittedCredentials("VeaUser", "");
       Jika == 0 -> */
    LogonEnsureUiProcessRunning(WM_UISCR_SHOW_LOGIN, FALSE);

    MSG Msg;
    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&Msg);
        DispatchMessageA(&Msg);
    }

    return (INT)Msg.wParam;
}

/* EOF */