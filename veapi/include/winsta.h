#pragma once

#include <veakrnl.h>

typedef struct _DESKTOP_OBJECT DESKTOP_OBJECT, *PDESKTOP_OBJECT;

#define CLIP_MAX_ENTRIES    8
#define CLIP_MAX_DATA_SIZE  (1024 * 1024)

typedef struct _CLIPBOARD_ENTRY
{
    BOOLEAN Used;
    UINT    Format;
    PVOID   Data;
    SIZE_T  Size;
} CLIPBOARD_ENTRY, *PCLIPBOARD_ENTRY;

typedef struct _WINDOW_STATION_OBJECT
{
    ANSI_STRING     Name;
    ULONG           Flags;
    KSPIN_LOCK      Lock;
    LIST_ENTRY      DesktopListHead;  
    PDESKTOP_OBJECT ActiveDesktop;   
    FAST_MUTEX      ClipLock;
    BOOLEAN         ClipIsOpen;
    HWND            ClipOpenWindow;
    PEPROCESS       ClipOpenProcess;
    HWND            ClipOwnerWindow;
    ULONG           ClipSequenceNumber;
    CLIPBOARD_ENTRY ClipEntries[CLIP_MAX_ENTRIES];
} WINDOW_STATION_OBJECT, *PWINDOW_STATION_OBJECT;

typedef struct _DESKTOP_OBJECT
{
    ANSI_STRING             Name;
    LIST_ENTRY              ListEntry;        
    PWINDOW_STATION_OBJECT  ParentWinSta;
    KSPIN_LOCK              Lock;
    LIST_ENTRY              WindowListHead;    
    HWND                   ForegroundWindow;  
    HWND                   FocusWindow;    
    ULONG                   BackgroundColor;  
    HWND                    TaskmanWindow;
    HWND                    ShellHookWindow; 
} DESKTOP_OBJECT, *PDESKTOP_OBJECT;

extern PWINDOW_STATION_OBJECT GpInteractiveWindowStation;
extern PDESKTOP_OBJECT        GpActiveDesktop;

VEASTATUS VEAPI UserInitializeWindowStations(VOID);