#pragma once

#ifndef CSR_MAX_CONN_INFO
#define CSR_MAX_CONN_INFO   256
#endif

#ifndef CSR_MAX_MSG_LEN
#define CSR_MAX_MSG_LEN     256
#endif

typedef struct _CSR_KPC_MESSAGE {
    KPC_MESSAGE_HEADER Header;
    ULONG ApiNumber;
    VEASTATUS Status;
    UCHAR Data[CSR_MAX_MSG_LEN - sizeof(KPC_MESSAGE_HEADER) - sizeof(ULONG) - sizeof(VEASTATUS)];
} CSR_KPC_MESSAGE, *PCSR_KPC_MESSAGE;

#define CSR_SERVER_BASE         0   /* basesrv */
#define CSR_SERVER_WIN          1   /* winsrv  */

#define CSR_MAKE_API_NUMBER(ServerId, FuncId) \
    ((ULONG)(((ServerId) << 16) | ((FuncId) & 0xFFFF)))

typedef enum _WINSRV_CONSOLE_ROUTINE {
    WinSrvpAllocConsole = 0,
    WinSrvpWriteConsole = 1,
    WinSrvpReadConsole  = 2,
    WinSrvpExitWindows  = 3,
    WinSrvpMaxApiNumber
} WINSRV_CONSOLE_ROUTINE;

#define CONSOLE_COLS            80
#define CONSOLE_ROWS            25
#define WINSRV_MAX_IO_CHARS     192

typedef struct _WINSRV_ALLOC_CONSOLE_MSG
{
    CONSOLE_START_INFO ConsoleStartInfo; /* 48 byte */
    PVOID              CtrlRoutine;      /*  4 byte */
    PVOID              PropRoutine;      /*  4 byte */
    CHAR               ConsoleTitle[64]; /* 64 byte */
    CHAR               CurDir[48];       /* 48 byte */
    CHAR               AppName[32];      /* 32 byte */
} WINSRV_ALLOC_CONSOLE_MSG, *PWINSRV_ALLOC_CONSOLE_MSG; /* Total = 200 byte */

_Static_assert(
    sizeof(WINSRV_ALLOC_CONSOLE_MSG) <= sizeof(((PCSR_KPC_MESSAGE)0)->Data),
    "WINSRV_ALLOC_CONSOLE_MSG melebihi kapasitas CSR_KPC_MESSAGE::Data!"
);

typedef struct _WINSRV_WRITE_CONSOLE_MSG
{
    HANDLE ConsoleHandle;
    HANDLE OutputHandle;
    ULONG  Length;
    ULONG  BytesWritten;
    CHAR   Buffer[WINSRV_MAX_IO_CHARS];
} WINSRV_WRITE_CONSOLE_MSG, *PWINSRV_WRITE_CONSOLE_MSG;

typedef struct _WINSRV_READ_CONSOLE_MSG
{
    HANDLE ConsoleHandle;
    HANDLE InputHandle;
    ULONG  MaxLength;
    ULONG  BytesRead;
    CHAR   Buffer[WINSRV_MAX_IO_CHARS];
} WINSRV_READ_CONSOLE_MSG, *PWINSRV_READ_CONSOLE_MSG;

/* EOF */