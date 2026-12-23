/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : ole32.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : OLE32 Implementation
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include  "ole32.h"

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file ole32.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static DWORD gOleTlsIndex  = TLS_OUT_OF_INDEXES;
static LONG  gComLockCount = 0;

/* PRIVATE ****************************************************************/

static POLE_TLSDATA
Ole32GetTlsData(
    IN BOOL bCreate
)
{
    if (gOleTlsIndex == TLS_OUT_OF_INDEXES)
    {
        return NULL;
    }

    POLE_TLSDATA Tls = (POLE_TLSDATA)TlsGetValue(gOleTlsIndex);
    if (!Tls && bCreate)
    {
        Tls = (POLE_TLSDATA)RtlAllocateHeap(RtlGetProcessHeap(), 0, sizeof(OLE_TLSDATA));
        if (Tls)
        {
            RtlZeroMemory(Tls, sizeof(OLE_TLSDATA));
            TlsSetValue(gOleTlsIndex, Tls);
        }
    }
    return Tls;
}

static VOID
Ole32FormatGuidA(
    IN  REFGUID rguid,
    OUT PSTR    OutStr,
    IN  DWORD   OutSize
)
{
    RtlStringCbPrintfA(
        OutStr,
        OutSize,
        "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
        rguid->Data1,
        rguid->Data2,
        rguid->Data3,
        rguid->Data4[0], rguid->Data4[1],
        rguid->Data4[2], rguid->Data4[3],
        rguid->Data4[4], rguid->Data4[5],
        rguid->Data4[6], rguid->Data4[7]
    );
}

/* PUBLIC *****************************************************************/

BOOL
WINAPI
DllMain(
    IN HINSTANCE hinstDLL,
    IN DWORD     fdwReason,
    IN PVOID     lpvReserved
)
{
    UNREFERENCED_PARAMETER(hinstDLL);
    UNREFERENCED_PARAMETER(lpvReserved);

    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        gOleTlsIndex = TlsAlloc();
        if (gOleTlsIndex == TLS_OUT_OF_INDEXES)
        {
            return FALSE;
        }
    }
    else if (fdwReason == DLL_THREAD_DETACH)
    {
        POLE_TLSDATA Tls = Ole32GetTlsData(FALSE);
        if (Tls)
        {
            RtlFreeHeap(RtlGetProcessHeap(), 0, Tls);
            TlsSetValue(gOleTlsIndex, NULL);
        }
    }
    else if (fdwReason == DLL_PROCESS_DETACH)
    {
        if (gOleTlsIndex != TLS_OUT_OF_INDEXES)
        {
            TlsFree(gOleTlsIndex);
            gOleTlsIndex = TLS_OUT_OF_INDEXES;
        }
    }
    return TRUE;
}

PVOID
VEAPI
CoTaskMemAlloc(
    IN SIZE_T cb
)
{
    return RtlAllocateHeap(RtlGetProcessHeap(), 0, cb);
}

VOID
VEAPI
CoTaskMemFree(
    IN PVOID pv
)
{
    if (pv != NULL)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, pv);
    }
}

HRESULT
VEAPI
StringFromCLSID(
    IN  REFCLSID rclsid,
    OUT PSTR    *lplpsz
)
{
    if (!rclsid || !lplpsz)
    {
        return E_INVALIDARG;
    }

    *lplpsz = NULL;

    /* "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" = 38 char + null = 39 byte */
    PSTR Buf = (PSTR)CoTaskMemAlloc(40);
    if (!Buf)
    {
        return E_OUTOFMEMORY;
    }

    Ole32FormatGuidA(rclsid, Buf, 40);
    *lplpsz = Buf;
    return S_OK;
}

HRESULT
VEAPI
CoInitializeEx(
    IN PVOID pvReserved,
    IN DWORD dwCoInit
)
{
    if (pvReserved != NULL)
    {
        return E_INVALIDARG;
    }

    DWORD Model = dwCoInit & (COINIT_APARTMENTTHREADED | COINIT_MULTITHREADED);

    POLE_TLSDATA Tls = Ole32GetTlsData(TRUE);
    if (!Tls)
    {
        return E_OUTOFMEMORY;
    }

    if (Tls->Inits == 0)
    {
        Tls->AptModel = Model;
        Tls->Inits    = 1;
        InterlockedIncrement(&gComLockCount);
        return S_OK;
    }

    /* Sudah init sebelumnya di thread ini: model apartemen HARUS sama */
    if (Tls->AptModel != Model)
    {
        return RPC_E_CHANGED_MODE;
    }

    Tls->Inits++;
    InterlockedIncrement(&gComLockCount);
    return S_FALSE;
}

HRESULT
VEAPI
CoInitialize(
    IN PVOID pvReserved
)
{
    return CoInitializeEx(pvReserved, COINIT_APARTMENTTHREADED);
}

VOID
VEAPI
CoUninitialize(VOID)
{
    POLE_TLSDATA Tls = Ole32GetTlsData(FALSE);
    if (!Tls || Tls->Inits == 0)
    {
        return;
    }

    Tls->Inits--;
    InterlockedDecrement(&gComLockCount);
}

HRESULT
VEAPI
CoGetClassObject(
    IN  REFCLSID rclsid,
    IN  DWORD    dwClsContext,
    IN  PVOID    pvReserved,
    IN  REFIID   riid,
    OUT PVOID   *ppv
)
{
    UNREFERENCED_PARAMETER(pvReserved);

    if (!rclsid || !riid || !ppv)
    {
        return E_INVALIDARG;
    }

    POLE_TLSDATA Tls = Ole32GetTlsData(FALSE);
    if (!Tls || Tls->Inits == 0)
    {
        return CO_E_NOTINITIALIZED;
    }

    *ppv = NULL;

    if (!(dwClsContext & (CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER)))
    {
        return REGDB_E_CLASSNOTREG;
    }

    CHAR ClsidStr[48];
    CHAR SubKey[128];
    CHAR ServerPath[MAX_PATH];

    RtlZeroMemory(ClsidStr, sizeof(ClsidStr));
    RtlZeroMemory(SubKey, sizeof(SubKey));
    RtlZeroMemory(ServerPath, sizeof(ServerPath));

    Ole32FormatGuidA(rclsid, ClsidStr, sizeof(ClsidStr));
    RtlStringCbPrintfA(SubKey, sizeof(SubKey), "CLSID\\%s\\InprocServer32", ClsidStr);

    HKEY hKey = NULL;
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, SubKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey)
    {
        DPRINT("[OLE32] CoGetClassObject: '%s' not registered\n", SubKey);
        return REGDB_E_CLASSNOTREG;
    }

    DWORD Type = 0;
    DWORD Size = sizeof(ServerPath);
    LONG Status = RegQueryValueExA(hKey, NULL, NULL, &Type, (PBYTE)ServerPath, &Size);
    RegCloseKey(hKey);

    if (Status != ERROR_SUCCESS || ServerPath[0] == '\0')
    {
        return REGDB_E_CLASSNOTREG;
    }

    HMODULE hMod = LoadLibraryA(ServerPath);
    if (!hMod)
    {
        DPRINT("[OLE32] CoGetClassObject: LoadLibraryA('%s') failed\n", ServerPath);
        return CO_E_DLLNOTFOUND;
    }

    LPFNGETCLASSOBJECT pfnGetClassObject =
        (LPFNGETCLASSOBJECT)GetProcAddress(hMod, "DllGetClassObject");
    if (!pfnGetClassObject)
    {
        DPRINT("[OLE32] CoGetClassObject: '%s' has no DllGetClassObject\n", ServerPath);
        return E_FAIL;
    }

    return pfnGetClassObject(rclsid, riid, ppv);
}

HRESULT
VEAPI
CoCreateInstance(
    IN  REFCLSID  rclsid,
    IN  LPUNKNOWN pUnkOuter,
    IN  DWORD     dwClsContext,
    IN  REFIID    riid,
    OUT PVOID    *ppv
)
{
    if (!ppv)
    {
        return E_INVALIDARG;
    }

    *ppv = NULL;

    IClassFactory *pFactory = NULL;
    HRESULT hr = CoGetClassObject(rclsid, dwClsContext, NULL, &IID_IClassFactory, (PVOID *)&pFactory);
    if (FAILED(hr) || !pFactory)
    {
        return hr;
    }

    hr = pFactory->lpVtbl->CreateInstance(pFactory, pUnkOuter, riid, ppv);
    pFactory->lpVtbl->Release(pFactory);

    return hr;
}

/* EOF */