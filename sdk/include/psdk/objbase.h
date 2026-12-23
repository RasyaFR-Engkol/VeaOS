#pragma once

#include <psdk/unknwn.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tagCOINIT
{
    COINIT_APARTMENTTHREADED = 0x2,
    COINIT_MULTITHREADED     = 0x0,
    COINIT_DISABLE_OLE1DDE   = 0x4,
    COINIT_SPEED_OVER_MEMORY = 0x8
} COINIT;

typedef enum tagCLSCTX
{
    CLSCTX_INPROC_SERVER     = 0x1,
    CLSCTX_INPROC_HANDLER    = 0x2,
    CLSCTX_LOCAL_SERVER      = 0x4,
    CLSCTX_REMOTE_SERVER     = 0x10,
    CLSCTX_ALL               = (CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER | CLSCTX_LOCAL_SERVER)
} CLSCTX;

/* =========================================================================
 * Core COM Runtime APIs (diimplementasikan di ole32.so)
 * ========================================================================= */
HRESULT
VEAPI
CoInitialize(
    IN PVOID pvReserved
);

HRESULT
VEAPI
CoInitializeEx(
    IN PVOID pvReserved,
    IN DWORD dwCoInit
);

VOID
VEAPI
CoUninitialize(
    VOID
);

HRESULT
VEAPI
CoGetClassObject(
    IN  REFCLSID rclsid,
    IN  DWORD    dwClsContext,
    IN  PVOID    pvReserved,
    IN  REFIID   riid,
    OUT PVOID   *ppv
);

HRESULT
VEAPI
CoCreateInstance(
    IN  REFCLSID  rclsid,
    IN  LPUNKNOWN pUnkOuter,
    IN  DWORD     dwClsContext,
    IN  REFIID    riid,
    OUT PVOID    *ppv
);

PVOID
VEAPI
CoTaskMemAlloc(
    IN SIZE_T cb
);

VOID
VEAPI
CoTaskMemFree(
    IN PVOID pv
);

HRESULT
VEAPI
StringFromCLSID(
    IN  REFCLSID rclsid,
    OUT PSTR    *lplpsz
);

/* =========================================================================
 * Kontrak Entry-Point yang Wajib Di-export oleh In-Proc COM Server (.so)
 * ========================================================================= */
typedef HRESULT (STDMETHODCALLTYPE *LPFNGETCLASSOBJECT)(
    IN  REFCLSID rclsid,
    IN  REFIID   riid,
    OUT PVOID   *ppv
);

typedef HRESULT (STDMETHODCALLTYPE *LPFNCANUNLOADNOW)(VOID);

#ifdef __cplusplus
}
#endif