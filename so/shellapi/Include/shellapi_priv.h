#pragma once

#include <procbind.h>
#include <winuser.h>
#include <advapi.h>
#include <kernelapi.h>
#include <userapi.h>
#include <shellapi.h>

HRESULT ShpCreateShellFSFolderInstance(IN LPUNKNOWN pUnkOuter, IN REFIID riid, OUT PVOID *ppvObject);