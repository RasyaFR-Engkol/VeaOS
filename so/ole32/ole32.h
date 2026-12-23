#pragma once

#include <procbind.h>
#include <winuser.h>
#include <unknwn.h>
#include <objbase.h>
#include <kernelapi.h>
#include <userapi.h>
#include <advapi.h>

typedef struct _OLE_TLSDATA
{
    ULONG Inits;
    DWORD AptModel;
    HWND  hAptWnd;
} OLE_TLSDATA, *POLE_TLSDATA;

/* EOF */