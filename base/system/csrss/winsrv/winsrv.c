/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : winsrv.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : CSR Win Server
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <csr.h>
#include <psdk/userapi.h>
#include <psdk/gdiapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 21-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file winsrv.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define CONSOLE_CLASS_NAME  "VeaConsoleWindowClass"
#define CONSOLE_CHAR_W      8
#define CONSOLE_CHAR_H      16
#define INPUT_QUEUE_SIZE    512

#define MAX_WINSRV_CONSOLES         8
#define MAX_WINSRV_HANDLES          32

#define WINSRV_OBJ_INPUT_BUFFER     1
#define WINSRV_OBJ_SCREEN_BUFFER    2

#define WINSRV_ENCODE_HANDLE(Idx)   ((HANDLE)(ULONG_PTR)(((Idx) << 2) | 0x3))
#define WINSRV_DECODE_INDEX(H)      (((ULONG_PTR)(H)) >> 2)
#define WINSRV_IS_VALID_TAG(H)      ((((ULONG_PTR)(H)) & 0x3) == 0x3)

typedef struct _WINSRV_SCREEN_BUFFER
{
    CHAR  Screen[CONSOLE_ROWS][CONSOLE_COLS];
    ULONG CursorX;
    ULONG CursorY;
    WORD  Attributes;
} WINSRV_SCREEN_BUFFER, *PWINSRV_SCREEN_BUFFER;

typedef struct _WINSRV_CONSOLE
{
    BOOLEAN               InUse;
    ULONG                 ConsoleId;
    HWND                  hWnd;
    HANDLE                OwnerPid;
    CHAR                  Title[64];

    PWINSRV_SCREEN_BUFFER ActiveBuffer; /* Buffer yang sedang dirender ke hWnd */

    CHAR                  InputBuf[INPUT_QUEUE_SIZE];
    ULONG                 InputHead;
    ULONG                 InputTail;
    ULONG                 LineReadyCount;
    volatile LONG         Lock;
} WINSRV_CONSOLE, *PWINSRV_CONSOLE;

typedef struct _WINSRV_HANDLE_ENTRY
{
    BOOLEAN         InUse;
    ULONG           ObjectType; /* WINSRV_OBJ_INPUT_BUFFER / WINSRV_OBJ_SCREEN_BUFFER */
    PWINSRV_CONSOLE Console;
    PVOID           Object;     /* PWINSRV_CONSOLE (jika input) atau PWINSRV_SCREEN_BUFFER */
} WINSRV_HANDLE_ENTRY, *PWINSRV_HANDLE_ENTRY;

static WINSRV_CONSOLE      gConsoles[MAX_WINSRV_CONSOLES];
static WINSRV_HANDLE_ENTRY gConsoleHandles[MAX_WINSRV_HANDLES];
static HFONT gConsoleFont = NULL;
static INT   gCharWidth   = 8;
static INT   gCharHeight  = 16;

#define RESOLVE_PROC(hMod, FnName) \
    do { \
        VEASTATUS _st = WinSrvGetProc((hMod), #FnName, (PVOID *)&pfn##FnName); \
        if (!VEA_SUCCESS(_st)) return _st; \
    } while (0)


/* PRIVATE ****************************************************************/

static ATOM    (WINAPI *pfnRegisterClassExA)(CONST WNDCLASSEXA *);
static HWND    (WINAPI *pfnCreateWindowExA)(DWORD, PCSTR, PCSTR, DWORD, INT, INT, INT, INT, HWND, HMENU, HINSTANCE, PVOID);
static BOOL    (WINAPI *pfnGetMessageA)(LPMSG, HWND, UINT, UINT);
static BOOL    (WINAPI *pfnTranslateMessage)(CONST MSG *);
static LRESULT (WINAPI *pfnDispatchMessageA)(CONST MSG *);
static LRESULT (WINAPI *pfnDefWindowProcA)(HWND, UINT, WPARAM, LPARAM);
static BOOL    (WINAPI *pfnInvalidateRect)(HWND, CONST RECT *, BOOL);
static HDC     (WINAPI *pfnBeginPaint)(HWND, LPPAINTSTRUCT);
static BOOL    (WINAPI *pfnEndPaint)(HWND, CONST PAINTSTRUCT *);
static BOOL    (WINAPI *pfnGetClientRect)(HWND, LPRECT);
static INT     (WINAPI *pfnFillRect)(HDC, CONST RECT *, HBRUSH);
static BOOL    (WINAPI *pfnDestroyWindow)(HWND);
static VOID    (WINAPI *pfnPostQuitMessage)(INT);
static HCURSOR (WINAPI *pfnLoadCursorA)(HINSTANCE, PCSTR);
static BOOL     (WINAPI *pfnShowWindow)(HWND, INT);
static BOOL     (WINAPI *pfnUpdateWindow)(HWND);
static HBRUSH  (WINAPI *pfnCreateSolidBrush)(COLORREF);
static BOOL    (WINAPI *pfnDeleteObject)(HGDIOBJ);
static INT     (WINAPI *pfnSetBkMode)(HDC, INT);
static COLORREF(WINAPI *pfnSetTextColor)(HDC, COLORREF);
static BOOL    (WINAPI *pfnTextOutA)(HDC, INT, INT, PCSTR, INT);

static VOID
WinSrvLockConsole(
    IN PWINSRV_CONSOLE Con
)
{
    while (__InterlockedCompareExchange(&Con->Lock, 1, 0) != 0)
    {
        VzYieldExecution();
    }
}

static VOID
WinSrvUnlockConsole(
    IN PWINSRV_CONSOLE Con
)
{
    __InterlockedExchange(&Con->Lock, 0);
}

static PWINSRV_CONSOLE
WinSrvFindConsoleByHwnd(
    IN HWND hWnd
)
{
    for (ULONG i = 0; i < MAX_WINSRV_CONSOLES; i++)
    {
        if (gConsoles[i].InUse && gConsoles[i].hWnd == hWnd)
        {
            return &gConsoles[i];
        }
    }
    return NULL;
}

static PWINSRV_CONSOLE
WinSrvFindConsoleByOwner(
    IN HANDLE OwnerPid
)
{
    for (ULONG i = 0; i < MAX_WINSRV_CONSOLES; i++)
    {
        if (gConsoles[i].InUse && gConsoles[i].OwnerPid == OwnerPid)
        {
            return &gConsoles[i];
        }
    }
    return NULL;
}

static HANDLE
WinSrvAllocateHandle(
    IN ULONG           ObjectType,
    IN PWINSRV_CONSOLE Console,
    IN PVOID           Object
)
{
    for (ULONG i = 0; i < MAX_WINSRV_HANDLES; i++)
    {
        if (!gConsoleHandles[i].InUse)
        {
            gConsoleHandles[i].InUse      = TRUE;
            gConsoleHandles[i].ObjectType = ObjectType;
            gConsoleHandles[i].Console    = Console;
            gConsoleHandles[i].Object     = Object;
            return WINSRV_ENCODE_HANDLE(i);
        }
    }
    return NULL;
}

static PWINSRV_HANDLE_ENTRY
WinSrvResolveHandle(
    IN HANDLE Handle,
    IN ULONG  ExpectedType
)
{
    if (!WINSRV_IS_VALID_TAG(Handle))
    {
        return NULL;
    }

    ULONG Idx = (ULONG)WINSRV_DECODE_INDEX(Handle);
    if (Idx >= MAX_WINSRV_HANDLES)
    {
        return NULL;
    }

    PWINSRV_HANDLE_ENTRY Entry = &gConsoleHandles[Idx];
    if (!Entry->InUse || Entry->ObjectType != ExpectedType || !Entry->Console)
    {
        return NULL;
    }

    return Entry;
}

static VOID
WinSrvFreeConsole(
    IN PWINSRV_CONSOLE Con
)
{
    if (!Con || !Con->InUse)
    {
        return;
    }

    /* Tutup semua handle yang menunjuk ke konsol ini */
    for (ULONG i = 0; i < MAX_WINSRV_HANDLES; i++)
    {
        if (gConsoleHandles[i].InUse && gConsoleHandles[i].Console == Con)
        {
            RtlZeroMemory(&gConsoleHandles[i], sizeof(WINSRV_HANDLE_ENTRY));
        }
    }

    if (Con->ActiveBuffer)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, Con->ActiveBuffer);
        Con->ActiveBuffer = NULL;
    }

    RtlZeroMemory(Con, sizeof(WINSRV_CONSOLE));
}

static VEASTATUS
WinSrvGetProc(
    IN  PVOID  ModuleHandle,
    IN  PCSTR  ProcNameStr,
    OUT PVOID *OutProc
)
{
    ANSI_STRING ProcName;
    RtlInitAnsiString(&ProcName, (PCHAR)ProcNameStr);

    VEASTATUS Status = LdrGetProcedureAddress(ModuleHandle, &ProcName, 0, OutProc);
    if (!VEA_SUCCESS(Status) || !(*OutProc))
    {
        KdPrintf("[WINSRV] Gagal resolve '%s': 0x%08X\n\r", ProcNameStr, Status);
        return Status;
    }

    return STATUS_SUCCESS;
}

static VEASTATUS
WinSrvLoadGuiLibraries(VOID)
{
    ANSI_STRING ModName;
    PVOID hGdiApi = NULL;
    PVOID hUserApi = NULL;
    VEASTATUS Status;

    RtlInitAnsiString(&ModName, "gdiapi.so");
    Status = LdrLoadDll(NULL, NULL, &ModName, &hGdiApi);
    if (!VEA_SUCCESS(Status) || !hGdiApi)
    {
        KdPrintf("[WINSRV] LdrLoadDll('gdiapi.so') gagal: 0x%08X\n\r", Status);
        return Status;
    }

    RtlInitAnsiString(&ModName, "userapi.so");
    Status = LdrLoadDll(NULL, NULL, &ModName, &hUserApi);
    if (!VEA_SUCCESS(Status) || !hUserApi)
    {
        KdPrintf("[WINSRV] LdrLoadDll('userapi.so') gagal: 0x%08X\n\r", Status);
        return Status;
    }

    RESOLVE_PROC(hGdiApi, CreateSolidBrush);
    RESOLVE_PROC(hGdiApi, DeleteObject);
    RESOLVE_PROC(hGdiApi, SetBkMode);
    RESOLVE_PROC(hGdiApi, SetTextColor);
    RESOLVE_PROC(hGdiApi, TextOutA);
    RESOLVE_PROC(hUserApi, ShowWindow);
    RESOLVE_PROC(hUserApi, UpdateWindow);
    RESOLVE_PROC(hUserApi, RegisterClassExA);
    RESOLVE_PROC(hUserApi, CreateWindowExA);
    RESOLVE_PROC(hUserApi, GetMessageA);
    RESOLVE_PROC(hUserApi, TranslateMessage);
    RESOLVE_PROC(hUserApi, DispatchMessageA);
    RESOLVE_PROC(hUserApi, DefWindowProcA);
    RESOLVE_PROC(hUserApi, InvalidateRect);
    RESOLVE_PROC(hUserApi, BeginPaint);
    RESOLVE_PROC(hUserApi, EndPaint);
    RESOLVE_PROC(hUserApi, GetClientRect);
    RESOLVE_PROC(hUserApi, FillRect);
    RESOLVE_PROC(hUserApi, DestroyWindow);
    RESOLVE_PROC(hUserApi, PostQuitMessage);
    RESOLVE_PROC(hUserApi, LoadCursorA);

    return STATUS_SUCCESS;
}

static VOID
WinSrvScrollUp(
    IN PWINSRV_SCREEN_BUFFER Buf
)
{
    for (ULONG r = 1; r < CONSOLE_ROWS; r++)
    {
        RtlCopyMemory(Buf->Screen[r - 1], Buf->Screen[r], CONSOLE_COLS);
    }
    RtlFillMemory(Buf->Screen[CONSOLE_ROWS - 1], CONSOLE_COLS, ' ');
    Buf->CursorY = CONSOLE_ROWS - 1;
}

static VOID
WinSrvPutCharLocked(
    IN PWINSRV_SCREEN_BUFFER Buf,
    IN CHAR                  Ch
)
{
    if (!Buf)
    {
        return;
    }

    if (Ch == '\r')
    {
        Buf->CursorX = 0;
        return;
    }

    if (Ch == '\n')
    {
        Buf->CursorX = 0;
        Buf->CursorY++;
        if (Buf->CursorY >= CONSOLE_ROWS)
        {
            WinSrvScrollUp(Buf);
        }
        return;
    }

    if (Ch == '\b')
    {
        if (Buf->CursorX > 0)
        {
            Buf->CursorX--;
            Buf->Screen[Buf->CursorY][Buf->CursorX] = ' ';
        }
        return;
    }

    Buf->Screen[Buf->CursorY][Buf->CursorX] = Ch;
    Buf->CursorX++;

    if (Buf->CursorX >= CONSOLE_COLS)
    {
        Buf->CursorX = 0;
        Buf->CursorY++;
        if (Buf->CursorY >= CONSOLE_ROWS)
        {
            WinSrvScrollUp(Buf);
        }
    }
}

static
LRESULT
CALLBACK
WinSrvConsoleWndProc(
    IN HWND   hWnd,
    IN UINT   Msg,
    IN WPARAM wParam,
    IN LPARAM lParam
)
{
    PWINSRV_CONSOLE Con = WinSrvFindConsoleByHwnd(hWnd);

    switch (Msg)
    {
        case WM_CHAR:
        {
            if (!Con || !Con->ActiveBuffer) return 0;
            CHAR Ch = (CHAR)(wParam & 0xFF);

            WinSrvLockConsole(Con);

            if (Ch == '\b')
            {
                ULONG Pending = (Con->InputHead - Con->InputTail + INPUT_QUEUE_SIZE) % INPUT_QUEUE_SIZE;
                if (Pending > Con->LineReadyCount)
                {
                    Con->InputHead = (Con->InputHead + INPUT_QUEUE_SIZE - 1) % INPUT_QUEUE_SIZE;
                    WinSrvPutCharLocked(Con->ActiveBuffer, '\b');
                }
            }
            else if (Ch == '\r' || Ch == '\n')
            {
                ULONG NextHead = (Con->InputHead + 1) % INPUT_QUEUE_SIZE;
                if (NextHead != Con->InputTail)
                {
                    Con->InputBuf[Con->InputHead] = '\n';
                    Con->InputHead = NextHead;
                    Con->LineReadyCount = (Con->InputHead - Con->InputTail + INPUT_QUEUE_SIZE) % INPUT_QUEUE_SIZE;
                    WinSrvPutCharLocked(Con->ActiveBuffer, '\n');
                }
            }
            else if (Ch >= 0x20 && Ch <= 0x7E)
            {
                ULONG NextHead = (Con->InputHead + 1) % INPUT_QUEUE_SIZE;
                if (NextHead != Con->InputTail)
                {
                    Con->InputBuf[Con->InputHead] = Ch;
                    Con->InputHead = NextHead;
                    WinSrvPutCharLocked(Con->ActiveBuffer, Ch);
                }
            }

            WinSrvUnlockConsole(Con);
            pfnInvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hDC = pfnBeginPaint(hWnd, &ps);
            RECT rcClient;
            pfnGetClientRect(hWnd, &rcClient);

            HBRUSH hBg = pfnCreateSolidBrush(RGB(12, 12, 12));
            pfnFillRect(hDC, &rcClient, hBg);
            pfnDeleteObject(hBg);

            if (Con && Con->ActiveBuffer)
            {
                PWINSRV_SCREEN_BUFFER Buf = Con->ActiveBuffer;

                pfnSetBkMode(hDC, TRANSPARENT);
                pfnSetTextColor(hDC, RGB(204, 204, 204));

                WinSrvLockConsole(Con);
                for (ULONG r = 0; r < CONSOLE_ROWS; r++)
                {
                    CHAR Line[CONSOLE_COLS + 1];
                    RtlCopyMemory(Line, Buf->Screen[r], CONSOLE_COLS);
                    Line[CONSOLE_COLS] = '\0';
                    pfnTextOutA(hDC, 4, (INT)(r * CONSOLE_CHAR_H + 4), Line, CONSOLE_COLS);
                }

                RECT rcCursor = {
                    (LONG)(4 + Buf->CursorX * CONSOLE_CHAR_W),
                    (LONG)(4 + Buf->CursorY * CONSOLE_CHAR_H + CONSOLE_CHAR_H - 3),
                    (LONG)(4 + (Buf->CursorX + 1) * CONSOLE_CHAR_W),
                    (LONG)(4 + Buf->CursorY * CONSOLE_CHAR_H + CONSOLE_CHAR_H - 1)
                };
                HBRUSH hCur = pfnCreateSolidBrush(RGB(255, 255, 255));
                pfnFillRect(hDC, &rcCursor, hCur);
                pfnDeleteObject(hCur);
                WinSrvUnlockConsole(Con);
            }

            pfnEndPaint(hWnd, &ps);
            return 0;
        }

        case WM_CLOSE:
            pfnDestroyWindow(hWnd);
            return 0;

        case WM_DESTROY:
            pfnPostQuitMessage(0);
            return 0;
    }

    return pfnDefWindowProcA(hWnd, Msg, wParam, lParam);
}

static VOID
VEAPI
WinSrvConsoleGuiThread(
    IN PVOID Parameter
)
{
    PWINSRV_CONSOLE Con = (PWINSRV_CONSOLE)Parameter;
    WNDCLASSEXA wc;
    RtlZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WinSrvConsoleWndProc;
    wc.hInstance     = NULL;
    wc.hCursor       = pfnLoadCursorA(NULL, IDC_IBEAM);
    wc.lpszClassName = CONSOLE_CLASS_NAME;

    pfnRegisterClassExA(&wc);

    INT ClientW = CONSOLE_COLS * CONSOLE_CHAR_W + 8;
    INT ClientH = CONSOLE_ROWS * CONSOLE_CHAR_H + 8;

    /* Bikin tanpa WS_VISIBLE dulu supaya Con->hWnd terisi sebelum WM_PAINT pertama */
    HWND hWnd = pfnCreateWindowExA(
        0,
        CONSOLE_CLASS_NAME,
        Con->Title[0] ? Con->Title : "VeaOS Command Prompt",
        WS_OVERLAPPEDWINDOW,
        80 + (INT)((Con->ConsoleId - 1) * 24),
        60 + (INT)((Con->ConsoleId - 1) * 24),
        ClientW + 16,
        ClientH + 34,
        NULL, NULL, NULL, NULL
    );

    Con->hWnd = hWnd;

    if (hWnd)
    {
        pfnShowWindow(hWnd, SW_SHOW);
        pfnUpdateWindow(hWnd);
    }

    MSG Msg;
    while (pfnGetMessageA(&Msg, NULL, 0, 0) > 0)
    {
        pfnTranslateMessage(&Msg);
        pfnDispatchMessageA(&Msg);
    }

    Con->hWnd = NULL;
}

static VOID
WinSrvFillConsoleStartInfo(
    OUT PCONSOLE_START_INFO StartInfo
)
{
    StartInfo->ConsoleHandle            = (HANDLE)(ULONG_PTR)0x00000001;
    StartInfo->InputHandle              = (HANDLE)(ULONG_PTR)0x00000003;
    StartInfo->OutputHandle             = (HANDLE)(ULONG_PTR)0x00000007;
    StartInfo->ErrorHandle              = (HANDLE)(ULONG_PTR)0x0000000B;
    StartInfo->InputWaitHandle          = NULL;
    StartInfo->InitEvents[INIT_SUCCESS] = NULL;
    StartInfo->InitEvents[INIT_FAILURE] = NULL;
}

static VEASTATUS
VEAPI
WinSrvAllocConsole(
    IN PCSR_PROCESS Process,
    IN OUT PCSR_KPC_MESSAGE Request,
    OUT PBOOLEAN Reply
)
{
    PWINSRV_ALLOC_CONSOLE_MSG Msg = (PWINSRV_ALLOC_CONSOLE_MSG)Request->Data;
    BOOLEAN HasValidPayload = (Request->Header.DataLength >=
        (sizeof(ULONG) + sizeof(VEASTATUS) + sizeof(WINSRV_ALLOC_CONSOLE_MSG)));

    *Reply = TRUE;

    /* Cari slot kosong di gConsoles */
    PWINSRV_CONSOLE Con = NULL;
    ULONG SlotIdx = 0;
    for (ULONG i = 0; i < MAX_WINSRV_CONSOLES; i++)
    {
        if (!gConsoles[i].InUse)
        {
            Con = &gConsoles[i];
            SlotIdx = i;
            break;
        }
    }
    if (!Con)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    PWINSRV_SCREEN_BUFFER ScrBuf = (PWINSRV_SCREEN_BUFFER)RtlAllocateHeap(
        RtlGetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WINSRV_SCREEN_BUFFER));
    if (!ScrBuf)
    {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlFillMemory(ScrBuf->Screen, sizeof(ScrBuf->Screen), ' ');
    ScrBuf->Attributes = 0x07;

    RtlZeroMemory(Con, sizeof(WINSRV_CONSOLE));
    Con->InUse        = TRUE;
    Con->ConsoleId    = SlotIdx + 1;
    Con->OwnerPid     = Process ? Process->ProcessId : NULL;
    Con->ActiveBuffer = ScrBuf;

    if (HasValidPayload && Msg->ConsoleTitle[0] != '\0')
    {
        RtlCopyRawStringN(Con->Title, Msg->ConsoleTitle, sizeof(Con->Title) - 1);
    }
    else
    {
        RtlCopyRawStringN(Con->Title, "D1P1:/VeaOS/cmd.elf", sizeof(Con->Title) - 1);
    }

    HANDLE hIn  = WinSrvAllocateHandle(WINSRV_OBJ_INPUT_BUFFER,  Con, Con);
    HANDLE hOut = WinSrvAllocateHandle(WINSRV_OBJ_SCREEN_BUFFER, Con, ScrBuf);
    HANDLE hErr = WinSrvAllocateHandle(WINSRV_OBJ_SCREEN_BUFFER, Con, ScrBuf);
    if (!hIn || !hOut || !hErr)
    {
        WinSrvFreeConsole(Con);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    HANDLE hThread = NULL;
    CLIENT_ID Cid;
    VEASTATUS Status = RtlCreateUserThread(
        NtCurrentProcess(), NULL, FALSE, 0, 0, 0,
        (PVOID)WinSrvConsoleGuiThread, Con, &hThread, &Cid
    );
    if (!VEA_SUCCESS(Status))
    {
        WinSrvFreeConsole(Con);
        return Status;
    }

    if (hThread)
    {
        VzClose(hThread);
    }

    if (HasValidPayload)
    {
        Msg->ConsoleStartInfo.ConsoleHandle            = (HANDLE)(ULONG_PTR)Con->ConsoleId;
        Msg->ConsoleStartInfo.InputHandle              = hIn;
        Msg->ConsoleStartInfo.OutputHandle             = hOut;
        Msg->ConsoleStartInfo.ErrorHandle              = hErr;
        Msg->ConsoleStartInfo.InputWaitHandle          = NULL;
        Msg->ConsoleStartInfo.InitEvents[INIT_SUCCESS] = NULL;
        Msg->ConsoleStartInfo.InitEvents[INIT_FAILURE] = NULL;
    }

    return STATUS_SUCCESS;
}

static VEASTATUS
VEAPI
WinSrvWriteConsole(
    IN PCSR_PROCESS Process,
    IN OUT PCSR_KPC_MESSAGE Request,
    OUT PBOOLEAN Reply
)
{
    UNREFERENCED_PARAMETER(Process);
    *Reply = TRUE;

    PWINSRV_WRITE_CONSOLE_MSG Msg = (PWINSRV_WRITE_CONSOLE_MSG)Request->Data;
    PWINSRV_HANDLE_ENTRY Entry = WinSrvResolveHandle(Msg->OutputHandle, WINSRV_OBJ_SCREEN_BUFFER);
    if (!Entry)
    {
        return STATUS_INVALID_HANDLE;
    }

    PWINSRV_CONSOLE Con = Entry->Console;
    PWINSRV_SCREEN_BUFFER ScrBuf = (PWINSRV_SCREEN_BUFFER)Entry->Object;

    ULONG Len = Msg->Length;
    if (Len > WINSRV_MAX_IO_CHARS) Len = WINSRV_MAX_IO_CHARS;

    WinSrvLockConsole(Con);
    for (ULONG i = 0; i < Len; i++)
    {
        WinSrvPutCharLocked(ScrBuf, Msg->Buffer[i]);
    }
    BOOLEAN ShouldRepaint = (Con->ActiveBuffer == ScrBuf && Con->hWnd != NULL);
    WinSrvUnlockConsole(Con);

    Msg->BytesWritten = Len;

    if (ShouldRepaint && pfnInvalidateRect)
    {
        pfnInvalidateRect(Con->hWnd, NULL, FALSE);
    }

    return STATUS_SUCCESS;
}

static VEASTATUS
VEAPI
WinSrvReadConsole(
    IN PCSR_PROCESS Process,
    IN OUT PCSR_KPC_MESSAGE Request,
    OUT PBOOLEAN Reply
)
{
    UNREFERENCED_PARAMETER(Process);
    *Reply = TRUE;

    PWINSRV_READ_CONSOLE_MSG Msg = (PWINSRV_READ_CONSOLE_MSG)Request->Data;
    PWINSRV_HANDLE_ENTRY Entry = WinSrvResolveHandle(Msg->InputHandle, WINSRV_OBJ_INPUT_BUFFER);
    if (!Entry)
    {
        return STATUS_INVALID_HANDLE;
    }

    PWINSRV_CONSOLE Con = Entry->Console;
    ULONG MaxLen = Msg->MaxLength;
    if (MaxLen > WINSRV_MAX_IO_CHARS) MaxLen = WINSRV_MAX_IO_CHARS;

    WinSrvLockConsole(Con);

    if (Con->LineReadyCount == 0)
    {
        WinSrvUnlockConsole(Con);
        Msg->BytesRead = 0;
        return STATUS_PENDING;
    }

    ULONG ReadCount = 0;
    while (ReadCount < MaxLen && Con->LineReadyCount > 0)
    {
        CHAR Ch = Con->InputBuf[Con->InputTail];
        Con->InputTail = (Con->InputTail + 1) % INPUT_QUEUE_SIZE;
        Con->LineReadyCount--;
        Msg->Buffer[ReadCount++] = Ch;
        if (Ch == '\n') break;
    }

    WinSrvUnlockConsole(Con);
    Msg->BytesRead = ReadCount;
    return STATUS_SUCCESS;
}

static VEASTATUS
VEAPI
WinSrvExitWindows(
    IN PCSR_PROCESS Process,
    IN OUT PCSR_KPC_MESSAGE Request,
    OUT PBOOLEAN Reply
)
{
    UNREFERENCED_PARAMETER(Request);
    UNREFERENCED_PARAMETER(Reply);

    KdPrintf("[WINSRV] ExitWindows requested by PID=0x%X\n\r",
             Process ? Process->ProcessId : NULL);
    return STATUS_SUCCESS;
}

static VOID
VEAPI
WinSrvClientDisconnect(
    IN PCSR_PROCESS Process
)
{
    if (!Process)
    {
        return;
    }

    PWINSRV_CONSOLE Con = WinSrvFindConsoleByOwner(Process->ProcessId);
    if (Con)
    {
        HWND hWnd = Con->hWnd;
        WinSrvFreeConsole(Con);
        if (hWnd && pfnDestroyWindow)
        {
            pfnDestroyWindow(hWnd);
        }
    }
}


static CONST PCSR_API_ROUTINE WinSrvApiTable[WinSrvpMaxApiNumber] = {
    WinSrvAllocConsole,
    WinSrvWriteConsole,
    WinSrvReadConsole,
    WinSrvExitWindows
};

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
WinServerDllInitialization(VOID)
{
    VEASTATUS Status;

    /* Inisialisasi video & WinSta0\Default di system_veapi.ko */
    Status = VeaUserInitialize();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[WINSRV] VeaUserInitialize failed: 0x%08X\n\r", Status);
        return Status;
    }

    Status = WinSrvLoadGuiLibraries();
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[WINSRV] WinSrvLoadGuiLibraries failed: 0x%08X\n\r", Status);
        return Status;
    }

    CSR_SERVER_DLL ServerDll = {
        .ServerId          = CSR_SERVER_WIN,
        .Name              = "winsrv",
        .ApiTable          = WinSrvApiTable,
        .ApiCount          = WinSrvpMaxApiNumber,
        .DisconnectRoutine = WinSrvClientDisconnect
    };

    return CsrRegisterServerDll(&ServerDll);
}

/* EOF */