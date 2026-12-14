/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : main.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include "../VeaLogonScr/logon.h"
#include "vz_wrappers.h"
#include <psdk/kernelapi.h>
#include <psdk/securapi.h>
#include <psdk/veamm.h>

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
#define VEALOGON_NOTIFY_CLASS   "VeaLogonNotifyClass"

static HDESK   ghDeskDefault       = NULL;
static HDESK   ghDeskWinlogon      = NULL;
static HWND    ghNotifyWnd         = NULL; /* Window hidden penerima WM_SAS & IPC UI */
static HANDLE  ghLsaHandle         = NULL;
static ULONG   gAuthPackageId      = 0;
static HANDLE  ghShellProcess      = NULL;
static HANDLE  ghUserToken         = NULL;
static BOOLEAN gbIntentionalLogoff = FALSE;
static BOOLEAN gbSessionLocked     = FALSE;
static CHAR    gszActiveUser[64]   = { 0 };
static BOOLEAN gbStartupSoundPlayed = FALSE;

/* Forward declarations dari kode lamamu */
static BOOLEAN LogonLaunchUserShell(IN PCHAR ImagePath, IN HANDLE UserToken);
static VOID    LogonPerformShutdown(VOID);

#define DEFAULT_SYSTEM_DIR  "D1P1:/VeaOS/"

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
    IN LGN_UI_MODE Mode
)
{
    if (ghDeskWinlogon != NULL)
    {
        SwitchDesktop(ghDeskWinlogon);
    }

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    CHAR CmdLine[128];

    RtlZeroMemory(CmdLine, sizeof(CmdLine));

    if (Mode == LgnUiModeSas)
    {
        RtlCopyRawStringN(CmdLine, "VeaLogonScr.elf /sas", sizeof(CmdLine) - 1);
    }
    else if (Mode == LgnUiModeLock)
    {
        /* Format: "VeaLogonScr.elf /lock:<gszActiveUser>" */
        RtlCopyRawStringN(CmdLine, "VeaLogonScr.elf /lock:", sizeof(CmdLine) - 1);
        ULONG PrefixLen = RtlRawStringLength(CmdLine);
        RtlCopyRawStringN(CmdLine + PrefixLen, gszActiveUser, sizeof(CmdLine) - 1 - PrefixLen);
    }
    else
    {
        RtlCopyRawStringN(CmdLine, "VeaLogonScr.elf /login", sizeof(CmdLine) - 1);
    }

    RtlZeroMemory(&si, sizeof(si));
    si.cb        = sizeof(si);
    si.lpDesktop = "Winlogon";

    RtlZeroMemory(&pi, sizeof(pi));
    if (CreateProcessA(LOGONSCR_PATH, CmdLine, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        VeaClose(pi.hThread);
        VeaClose(pi.hProcess);
    }
}

static
VEASTATUS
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

    if (gbSessionLocked && gszActiveUser[0] != '\0')
    {
        if (!RtlRawStringEqual((PCHAR)UserName, gszActiveUser))
        {
            return STATUS_ACCOUNT_RESTRICTION;
        }
    }

    RtlZeroMemory(&Creds, sizeof(Creds));
    Creds.MessageType = MsV1_0InteractiveLogon;
    RtlCopyRawStringN(Creds.LogonDomainName, "VEATHORITAS", sizeof(Creds.LogonDomainName) - 1);
    RtlCopyRawStringN(Creds.UserName, UserName, sizeof(Creds.UserName) - 1);
    RtlCopyRawStringN(Creds.Password, Password, sizeof(Creds.Password) - 1);

    Status = LsaLogonUser(
        ghLsaHandle,
        gAuthPackageId,
        2,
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
        return (SubStatus != STATUS_SUCCESS) ? SubStatus : Status;
    }

    if (gbSessionLocked && ghShellProcess != NULL)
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
        return STATUS_SUCCESS;
    }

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
        LogonEnsureUiProcessRunning(LgnUiModeLogin);
        return STATUS_UNSUCCESSFUL;
    }

    if (!gbStartupSoundPlayed)
    {
        gbStartupSoundPlayed = TRUE;
        PlaySoundA("D1P1:/VeaOS/Media/startup.wav", NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT);
    }
    else
    {
        PlaySoundA("D1P1:/VeaOS/Media/logon.wav", NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT);
    }

    return STATUS_SUCCESS;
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

    Created = CreateProcessAsUserA(
        UserToken,
        NULL,
        ImagePath,
        NULL,
        NULL,
        FALSE,
        0,
        NULL,
        NULL,
        &si,
        &pi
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
    HANDLE hWaitCopy = NULL;
    HANDLE hWaitThread = NULL;
    VEASTATUS Status;

    if (!LogonSpawnOnDefaultDesktop(ImagePath, UserToken, &hShell) || hShell == NULL)
    {
        return FALSE;
    }

    Status = VeaDuplicateObject(
        NtCurrentProcess(), hShell,
        NtCurrentProcess(), &hWaitCopy,
        0, 0, DUPLICATE_SAME_ACCESS
    );
    if (!VEA_SUCCESS(Status) || hWaitCopy == NULL)
    {
        TerminateProcess(hShell, Status);
        VeaClose(hShell);
        return FALSE;
    }

    ghShellProcess = hShell;

    Status = RtlCreateUserThread(
        NtCurrentProcess(), NULL, FALSE, 0, 0, 0,
        LogonShellWaitThread, hWaitCopy, &hWaitThread, NULL
    );
    if (!VEA_SUCCESS(Status) || hWaitThread == NULL)
    {
        VeaClose(hWaitCopy);
        TerminateProcess(ghShellProcess, Status);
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
        TerminateProcess(ghShellProcess, STATUS_SUCCESS);
    }

    /* TODO: Panggil syscall shutdown kernel */
}

static
VOID
LogonHandleSasAction(IN WORD CtrlId)
{
    if (CtrlId == ID_BTN_SAS_LOCK)
    {
        gbSessionLocked = TRUE;
        LogonEnsureUiProcessRunning(LgnUiModeLock);
    }
    else if (CtrlId == ID_BTN_SAS_LOGOFF)
    {
        HANDLE hOldShell = ghShellProcess;

        PlaySoundA("D1P1:/VeaOS/Media/logoff.wav", NULL, SND_ASYNC | SND_FILENAME | SND_NODEFAULT);

        ghShellProcess      = NULL;
        gbIntentionalLogoff = TRUE;
        gbSessionLocked     = FALSE;
        RtlZeroMemory(gszActiveUser, sizeof(gszActiveUser));

        if (ghUserToken != NULL)
        {
            VeaClose(ghUserToken);
            ghUserToken = NULL;
        }

        if (hOldShell != NULL)
        {
            LARGE_INTEGER WaitTimeout;
            WaitTimeout.QuadPart = -20000000LL; /* 2 detik */
            VEASTATUS TermSt = TerminateProcess(hOldShell, STATUS_SUCCESS);
            DPRINT("[VeaLogon] Terminate shell -> 0x%08X\n", TermSt);
            VeaWaitForSingleObject(hOldShell, FALSE, &WaitTimeout);
            VeaClose(hOldShell);
        }

        LogonEnsureUiProcessRunning(LgnUiModeLogin);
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
}

static
ULONG
VEAPI
LogonUiKpcServerThread(
    IN PVOID Context
)
{
    UNREFERENCED_PARAMETER(Context);

    HANDLE hActiveClientComm = NULL;
    HANDLE hPort = NULL;
    ANSI_STRING PortName;
    OBJECT_ATTRIBUTES ObjAttr;
    VEASTATUS Status;

    RtlInitAnsiString(&PortName, VEALOGON_UI_PORT_NAME);
    InitializeObjectAttributes(&ObjAttr, &PortName, 0, NULL, NULL);

    Status = VzCreatePort(&hPort, &ObjAttr, 0, sizeof(LGN_UI_KPC_MSG), 0);
    if (!VEA_SUCCESS(Status) || hPort == NULL)
    {
        KdPrintf("[VeaLogon] VzCreatePort(%s) failed: 0x%08X\n",
                 VEALOGON_UI_PORT_NAME, Status);
        return (ULONG)VeaTerminateThread(NtCurrentThread(), Status);
    }

    KdPrintf("[VeaLogon] KPC UI Port listening on %s\n", VEALOGON_UI_PORT_NAME);

    LGN_UI_KPC_MSG ReqMsg;
    LGN_UI_KPC_MSG ReplyMsg;
    PKPC_MESSAGE_HEADER ReplyPtr = NULL;

    for (;;)
    {
        RtlZeroMemory(&ReqMsg, sizeof(ReqMsg));
        Status = VzReplyWaitReceivePort(hPort, NULL, ReplyPtr, &ReqMsg.Header);
        ReplyPtr = NULL;

        if (!VEA_SUCCESS(Status))
        {
            continue;
        }

        if (ReqMsg.Header.MessageType == KPC_CONNECTION_REQUEST)
        {
            if (hActiveClientComm != NULL)
            {
                VeaClose(hActiveClientComm);
                hActiveClientComm = NULL;
            }
            VzAcceptConnectPort(&hActiveClientComm, NULL, &ReqMsg.Header, TRUE, NULL, NULL);
            continue;
        }

        if (ReqMsg.Header.MessageType == KPC_REQUEST)
        {
            RtlCopyMemory(&ReplyMsg, &ReqMsg, sizeof(LGN_UI_KPC_MSG));
            ReplyMsg.ReplyStatus = STATUS_INVALID_PARAMETER;

            if (ReplyMsg.Command == LGN_KPC_SUBMIT_CREDS)
            {
                ReplyMsg.Data.Creds.UserName[sizeof(ReplyMsg.Data.Creds.UserName) - 1] = '\0';
                ReplyMsg.Data.Creds.Password[sizeof(ReplyMsg.Data.Creds.Password) - 1] = '\0';

                ReplyMsg.ReplyStatus = LogonHandleSubmittedCredentials(
                    ReplyMsg.Data.Creds.UserName,
                    ReplyMsg.Data.Creds.Password
                );

                RtlZeroMemory(ReplyMsg.Data.Creds.Password, sizeof(ReplyMsg.Data.Creds.Password));
            }
            else if (ReplyMsg.Command == LGN_KPC_SAS_ACTION)
            {
                LogonHandleSasAction(ReplyMsg.Data.Sas.CtrlId);
                ReplyMsg.ReplyStatus = STATUS_SUCCESS;
            }

            ReplyPtr = &ReplyMsg.Header;
        }
    }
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
                LogonEnsureUiProcessRunning(LgnUiModeLogin);
            }
            else if (gbSessionLocked)
            {
                LogonEnsureUiProcessRunning(LgnUiModeLock);
            }
            else
            {
                LogonEnsureUiProcessRunning(LgnUiModeSas);
            }
            return 0;
        }

        case WM_LOGON_SHELL_EXITED:
        {
            if (gbIntentionalLogoff || ghShellProcess == NULL)
            {
                gbIntentionalLogoff = FALSE;
                return 0;
            }

            VeaClose(ghShellProcess);
            ghShellProcess = NULL;

            /* Auto-restart shell hanya jika explorer.elf crash mendadak saat sesi aktif */
            if (ghUserToken != NULL)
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

            if (ghUserToken != NULL)
            {
                VeaClose(ghUserToken);
                ghUserToken = NULL;
            }
            gbSessionLocked = FALSE;
            RtlZeroMemory(gszActiveUser, sizeof(gszActiveUser));

            LogonEnsureUiProcessRunning(LgnUiModeLogin);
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

    HANDLE hKpcThread = NULL;
    RtlCreateUserThread(
        NtCurrentProcess(), NULL, FALSE, 0, 0, 0,
        LogonUiKpcServerThread, NULL, &hKpcThread, NULL
    );
    if (hKpcThread != NULL)
    {
        VeaClose(hKpcThread);
    }

    /* 4. Cek AutoAdminLogin dari SOFTWARE.vkey (jika 1, langsung login tanpa VeaLogonScr) */

    HANDLE hLogonKey = NULL;
    ULONG  AutoAdmin = 0;
    CHAR   AutoUser[64];
    CHAR   AutoPass[64];

    RtlZeroMemory(AutoUser, sizeof(AutoUser));
    RtlZeroMemory(AutoPass, sizeof(AutoPass));

    if (VEA_SUCCESS(LogonOpenRegKey(&hLogonKey, VEALOGON_REG_PATH)))
    {
        AutoAdmin = LogonQueryRegDword(hLogonKey, "AutoAdminLogin", 0);

        if (AutoAdmin == 1)
        {
            LogonQueryRegString(hLogonKey, "DefaultUserName", AutoUser, sizeof(AutoUser), "VeaUser");
            LogonQueryRegString(hLogonKey, "DefaultPassword", AutoPass, sizeof(AutoPass), "");

            /* Konvensi NT: "#NO#" berarti password kosong */
            if (RtlRawStringEqual(AutoPass, "#NO#") || RtlRawStringEqual(AutoPass, "#no#"))
            {
                AutoPass[0] = '\0';
            }
        }

        VeaClose(hLogonKey);
    }

    if (AutoAdmin == 1 && AutoUser[0] != '\0')
    {
        KdPrintf("[VeaLogon] AutoAdminLogin active -> login as '%s'\n", AutoUser);
        LogonHandleSubmittedCredentials(AutoUser, AutoPass);
        RtlZeroMemory(AutoPass, sizeof(AutoPass));

        /* Fallback: kalau LsaLogonUser gagal (misal user tidak ada di SAM), tampilkan UI login */
        if (ghUserToken == NULL)
        {
            KdPrintf("[VeaLogon] AutoAdminLogin failed, fallback...\n");
            LogonEnsureUiProcessRunning(LgnUiModeLogin);
        }
    }
    else
    {
        LogonEnsureUiProcessRunning(LgnUiModeLogin);
    }

    MSG Msg;
    while (GetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&Msg);
        DispatchMessageA(&Msg);
    }

    return (INT)Msg.wParam;
}

/* EOF */