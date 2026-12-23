#pragma once

#include <ndk/veaguid.h>
#include <ndk/guid.h>

//
// COM
//

#ifdef __cplusplus
extern "C" {
#endif

#define STDMETHODCALLTYPE   __stdcall

#define STDMETHOD(method)           HRESULT (STDMETHODCALLTYPE *method)
#define STDMETHOD_(type, method)    type (STDMETHODCALLTYPE *method)

#define PURE

#define THIS_   INTERFACE *This,
#define THIS    INTERFACE *This

//
// IUnknown
//

DEFINE_GUID(IID_IUnknown,
    0x00000000, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

#undef  INTERFACE
#define INTERFACE IUnknown
typedef struct IUnknown IUnknown, *LPUNKNOWN;

typedef struct IUnknownVtbl
{
    STDMETHOD(QueryInterface)(
        THIS_
        IN  REFIID riid,
        OUT PVOID *ppvObject
    ) PURE;

    STDMETHOD_(ULONG, AddRef)(
        THIS
    ) PURE;

    STDMETHOD_(ULONG, Release)(
        THIS
    ) PURE;
} IUnknownVtbl;

struct IUnknown
{
    CONST struct IUnknownVtbl *lpVtbl;
};

//
// IClassFactory
//

DEFINE_GUID(IID_IClassFactory,
    0x00000001, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

#undef  INTERFACE
#define INTERFACE IClassFactory
typedef struct IClassFactory IClassFactory, *LPCLASSFACTORY;

typedef struct IClassFactoryVtbl
{
    /* IUnknown methods (wajib persis di urutan 0, 1, 2!) */
    STDMETHOD(QueryInterface)(
        THIS_
        IN  REFIID riid,
        OUT PVOID *ppvObject
    ) PURE;

    STDMETHOD_(ULONG, AddRef)(
        THIS
    ) PURE;

    STDMETHOD_(ULONG, Release)(
        THIS
    ) PURE;

    /* IClassFactory methods */
    STDMETHOD(CreateInstance)(
        THIS_
        IN  LPUNKNOWN pUnkOuter,
        IN  REFIID    riid,
        OUT PVOID    *ppvObject
    ) PURE;

    STDMETHOD(LockServer)(
        THIS_
        IN BOOL fLock
    ) PURE;
} IClassFactoryVtbl;

struct IClassFactory
{
    CONST struct IClassFactoryVtbl *lpVtbl;
};

#ifdef __cplusplus
}
#endif