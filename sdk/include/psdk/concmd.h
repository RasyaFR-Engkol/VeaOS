#pragma once

#define MAX_INIT_EVENTS     2
#define INIT_SUCCESS        0
#define INIT_FAILURE        1

typedef struct _COORD
{
    SHORT X;
    SHORT Y;
} COORD, *LPCOORD;

typedef struct _CONSOLE_START_INFO
{
    HANDLE ConsoleHandle;
    HANDLE InputWaitHandle;
    HANDLE InputHandle;
    HANDLE OutputHandle;
    HANDLE ErrorHandle;
    HANDLE InitEvents[MAX_INIT_EVENTS];
    DWORD  dwStartupFlags;
    WORD   wFillAttribute;
    WORD   wShowWindow;
    COORD  dwScreenBufferSize;
    COORD  dwWindowSize;
    COORD  dwWindowOrigin;
} CONSOLE_START_INFO, *PCONSOLE_START_INFO;