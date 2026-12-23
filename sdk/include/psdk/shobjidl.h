#pragma once

#include <psdk/objbase.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * 1. PIDL (Pointer to an Item Identifier List)
 * ========================================================================= */
#pragma pack(push, 1)
typedef struct _SHITEMID
{
    USHORT cb;          /* Ukuran struct ini dalam byte (0 = terminator) */
    BYTE   abID[1];     /* Data biner item (nama file / metadata custom) */
} SHITEMID, *LPSHITEMID;
typedef CONST SHITEMID *LPCSHITEMID;

typedef struct _ITEMIDLIST
{
    SHITEMID mkid;
} ITEMIDLIST, *LPITEMIDLIST;
typedef CONST ITEMIDLIST *LPCITEMIDLIST;
#pragma pack(pop)

/* =========================================================================
 * 2. Enumerasi & Struktur Pendukung IShellFolder
 * ========================================================================= */
typedef enum tagSHCONTF
{
    SHCONTF_FOLDERS             = 0x0020,
    SHCONTF_NONFOLDERS          = 0x0040,
    SHCONTF_INCLUDEHIDDEN       = 0x0080,
    SHCONTF_INIT_ON_FIRST_NEXT  = 0x0100,
    SHCONTF_NETPRINTERSRCH      = 0x0200,
    SHCONTF_SHAREABLE           = 0x0400,
    SHCONTF_STORAGE             = 0x0800
} SHCONTF;

typedef enum tagSHGDNF
{
    SHGDN_NORMAL        = 0x0000,   /* Nama tampilan di UI (tanpa ekstensi .vs) */
    SHGDN_INFOLDER      = 0x0001,   /* Nama relatif di dalam folder */
    SHGDN_FOREDITING    = 0x1000,
    SHGDN_FORADDRESSBAR = 0x4000,
    SHGDN_FORPARSING    = 0x8000    /* Full path fisik (misal D1P1:/Users/.../App.vs) */
} SHGDNF;

#define STRRET_WSTR     0x0000
#define STRRET_OFFSET   0x0001
#define STRRET_CSTR     0x0002

typedef struct _STRRET
{
    UINT uType;
    union
    {
        PWSTR pOleStr;
        UINT   uOffset;
        CHAR   cStr[MAX_PATH];
    } DUMMYUNIONNAME;
} STRRET, *LPSTRRET;

/* =========================================================================
 * 3. GUID Resmi Shell Namespace & ShellFSFolder
 * ========================================================================= */
/* Class standar Windows pembungkus folder fisik di filesystem */
DEFINE_GUID(CLSID_ShellFSFolder,
    0xF3364BA0, 0x65B9, 0x11CE, 0xA9, 0xBA, 0x00, 0xAA, 0x00, 0x4A, 0xE8, 0x37);

DEFINE_GUID(IID_IEnumIDList,
    0x000214F2, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IShellFolder,
    0x000214E6, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IPersistFolder,
    0x000214EA, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IPropertyBag,
    0x55272A00, 0x42CB, 0x11CE, 0x81, 0x35, 0x00, 0xAA, 0x00, 0x4B, 0xB8, 0x51);

DEFINE_GUID(IID_IPersistPropertyBag,
    0x37D84F60, 0x42CB, 0x11CE, 0x81, 0x35, 0x00, 0xAA, 0x00, 0x4B, 0xB8, 0x51);

/* =========================================================================
 * 4. IEnumIDList (Iterator isi folder)
 * ========================================================================= */
#undef  INTERFACE
#define INTERFACE IEnumIDList
typedef struct IEnumIDList IEnumIDList, *LPENUMIDLIST;

typedef struct IEnumIDListVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IEnumIDList */
    STDMETHOD(Next)(THIS_ IN ULONG celt, OUT LPITEMIDLIST *rgelt, OUT ULONG *pceltFetched) PURE;
    STDMETHOD(Skip)(THIS_ IN ULONG celt) PURE;
    STDMETHOD(Reset)(THIS) PURE;
    STDMETHOD(Clone)(THIS_ OUT IEnumIDList **ppenum) PURE;
} IEnumIDListVtbl;

struct IEnumIDList
{
    CONST struct IEnumIDListVtbl *lpVtbl;
};

/* =========================================================================
 * 5. IShellFolder (Jantung Shell Namespace & Delegate Folders)
 * ========================================================================= */
#undef  INTERFACE
#define INTERFACE IShellFolder
typedef struct IShellFolder IShellFolder, *LPSHELLFOLDER;

typedef struct IShellFolderVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IShellFolder */
    STDMETHOD(ParseDisplayName)(
        THIS_
        IN     HWND          hwnd,
        IN     PVOID         pbc,
        IN     PWSTR        pszDisplayName,
        OUT    ULONG        *pchEaten,
        OUT    LPITEMIDLIST *ppidl,
        IN OUT ULONG        *pdwAttributes
    ) PURE;

    STDMETHOD(EnumObjects)(
        THIS_
        IN  HWND          hwnd,
        IN  DWORD         grfFlags,
        OUT IEnumIDList **ppenumIDList
    ) PURE;

    STDMETHOD(BindToObject)(
        THIS_
        IN  LPCITEMIDLIST pidl,
        IN  PVOID         pbc,
        IN  REFIID        riid,
        OUT PVOID        *ppv
    ) PURE;

    STDMETHOD(BindToStorage)(
        THIS_
        IN  LPCITEMIDLIST pidl,
        IN  PVOID         pbc,
        IN  REFIID        riid,
        OUT PVOID        *ppv
    ) PURE;

    STDMETHOD(CompareIDs)(
        THIS_
        IN LPARAM        lParam,
        IN LPCITEMIDLIST pidl1,
        IN LPCITEMIDLIST pidl2
    ) PURE;

    STDMETHOD(CreateViewObject)(
        THIS_
        IN  HWND   hwndOwner,
        IN  REFIID riid,
        OUT PVOID *ppv
    ) PURE;

    STDMETHOD(GetAttributesOf)(
        THIS_
        IN     UINT           cidl,
        IN     LPCITEMIDLIST *apidl,
        IN OUT ULONG         *rgfInOut
    ) PURE;

    STDMETHOD(GetUIObjectOf)(
        THIS_
        IN     HWND           hwndOwner,
        IN     UINT           cidl,
        IN     LPCITEMIDLIST *apidl,
        IN     REFIID         riid,
        IN OUT UINT          *rgfReserved,
        OUT    PVOID         *ppv
    ) PURE;

    STDMETHOD(GetDisplayNameOf)(
        THIS_
        IN  LPCITEMIDLIST pidl,
        IN  DWORD         uFlags,
        OUT LPSTRRET      pName
    ) PURE;

    STDMETHOD(SetNameOf)(
        THIS_
        IN  HWND          hwnd,
        IN  LPCITEMIDLIST pidl,
        IN  PWSTR       pszName,
        IN  DWORD         uFlags,
        OUT LPITEMIDLIST *ppidlOut
    ) PURE;
} IShellFolderVtbl;

struct IShellFolder
{
    CONST struct IShellFolderVtbl *lpVtbl;
};

/* =========================================================================
 * 6. IPersistFolder & IPropertyBag / IPersistPropertyBag (InitPropertyBag)
 * ========================================================================= */
#undef  INTERFACE
#define INTERFACE IPersistFolder
typedef struct IPersistFolder IPersistFolder, *LPPERSISTFOLDER;

typedef struct IPersistFolderVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IPersist */
    STDMETHOD(GetClassID)(THIS_ OUT CLSID *pClassID) PURE;

    /* IPersistFolder */
    STDMETHOD(Initialize)(THIS_ IN LPCITEMIDLIST pidl) PURE;
} IPersistFolderVtbl;

struct IPersistFolder
{
    CONST struct IPersistFolderVtbl *lpVtbl;
};

#undef  INTERFACE
#define INTERFACE IPropertyBag
typedef struct IPropertyBag IPropertyBag, *LPPROPERTYBAG;

typedef struct IPropertyBagVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IPropertyBag */
    STDMETHOD(Read)(THIS_ IN PCSTR pszPropName, OUT PVOID pVar, IN PVOID pErrorLog) PURE;
    STDMETHOD(Write)(THIS_ IN PCSTR pszPropName, IN PVOID pVar) PURE;
} IPropertyBagVtbl;

struct IPropertyBag
{
    CONST struct IPropertyBagVtbl *lpVtbl;
};

#undef  INTERFACE
#define INTERFACE IPersistPropertyBag
typedef struct IPersistPropertyBag IPersistPropertyBag, *LPPERSISTPROPERTYBAG;

typedef struct IPersistPropertyBagVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IPersist */
    STDMETHOD(GetClassID)(THIS_ OUT CLSID *pClassID) PURE;

    /* IPersistPropertyBag */
    STDMETHOD(InitNew)(THIS) PURE;
    STDMETHOD(Load)(THIS_ IN IPropertyBag *pPropBag, IN PVOID pErrorLog) PURE;
    STDMETHOD(Save)(THIS_ IN IPropertyBag *pPropBag, IN BOOL fClearDirty, IN BOOL fSaveAllProperties) PURE;
} IPersistPropertyBagVtbl;

struct IPersistPropertyBag
{
    CONST struct IPersistPropertyBagVtbl *lpVtbl;
};

#ifdef __cplusplus
}
#endif