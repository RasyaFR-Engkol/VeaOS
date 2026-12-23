/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : fsfolder.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Virtual File System COM Folder
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <shellapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file fsfolder.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#pragma pack(push, 1)
typedef struct _VEA_FS_ITEMID
{
    USHORT cb;
    DWORD  Attributes;
    CHAR   FileName[MAX_PATH];
} VEA_FS_ITEMID, *PVEA_FS_ITEMID;
#pragma pack(pop)

typedef struct _SHELL_FS_FOLDER_OBJ
{
    CONST IShellFolderVtbl        *lpVtblShellFolder;
    CONST IPersistPropertyBagVtbl *lpVtblPersistPropBag;
    LONG                           RefCount;
    CHAR                           RootPath[MAX_PATH];
} SHELL_FS_FOLDER_OBJ, *PSHELL_FS_FOLDER_OBJ;

typedef struct _FS_ENUM_IDLIST_OBJ
{
    CONST IEnumIDListVtbl *lpVtbl;
    LONG                   RefCount;
    CHAR                   FolderPath[MAX_PATH];
    HANDLE                 hFind;
    WIN32_FIND_DATAA       FindData;
    BOOL                   HasFirst;
    BOOL                   Exhausted;
} FS_ENUM_IDLIST_OBJ, *PFS_ENUM_IDLIST_OBJ;

/* PRIVATE ****************************************************************/

static LPITEMIDLIST
ShpCreateFsPidl(
    IN PCSTR FileName,
    IN DWORD Attributes
)
{
    SIZE_T TotalSize = sizeof(VEA_FS_ITEMID) + sizeof(USHORT); /* +2 byte terminator 0 */
    PBYTE Buf = (PBYTE)CoTaskMemAlloc(TotalSize);
    if (!Buf) return NULL;

    RtlZeroMemory(Buf, TotalSize);
    PVEA_FS_ITEMID Item = (PVEA_FS_ITEMID)Buf;
    Item->cb         = sizeof(VEA_FS_ITEMID);
    Item->Attributes = Attributes;
    RtlCopyRawStringN(Item->FileName, (PCHAR)FileName, sizeof(Item->FileName) - 1);
    return (LPITEMIDLIST)Buf;
}

//
// IEnumIdList
//

static HRESULT STDMETHODCALLTYPE
FsEnum_QueryInterface(
    IN  IEnumIDList *This,
    IN  REFIID       riid,
    OUT PVOID       *ppvObject
)
{
    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IEnumIDList))
    {
        *ppvObject = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE
FsEnum_AddRef(
    IN IEnumIDList *This
)
{
    PFS_ENUM_IDLIST_OBJ EnumObj = (PFS_ENUM_IDLIST_OBJ)This;
    return (ULONG)InterlockedIncrement(&EnumObj->RefCount);
}

static ULONG STDMETHODCALLTYPE
FsEnum_Release(
    IN IEnumIDList *This
)
{
    PFS_ENUM_IDLIST_OBJ EnumObj = (PFS_ENUM_IDLIST_OBJ)This;
    LONG Ref = InterlockedDecrement(&EnumObj->RefCount);
    if (Ref == 0)
    {
        if (EnumObj->hFind != INVALID_HANDLE_VALUE && EnumObj->hFind != NULL)
        {
            FindClose(EnumObj->hFind);
        }
        RtlFreeHeap(RtlGetProcessHeap(), 0, EnumObj);
    }
    return (ULONG)Ref;
}

static HRESULT STDMETHODCALLTYPE
FsEnum_Next(
    IN  IEnumIDList   *This,
    IN  ULONG          celt,
    OUT LPITEMIDLIST  *rgelt,
    OUT ULONG         *pceltFetched
)
{
    if (!rgelt || (celt > 1 && !pceltFetched)) return E_INVALIDARG;
    PFS_ENUM_IDLIST_OBJ EnumObj = (PFS_ENUM_IDLIST_OBJ)This;

    ULONG Fetched = 0;
    while (Fetched < celt && !EnumObj->Exhausted)
    {
        BOOL GotEntry = FALSE;

        if (!EnumObj->HasFirst)
        {
            CHAR SearchPattern[MAX_PATH];
            RtlStringCbPrintfA(SearchPattern, sizeof(SearchPattern), "%s/*", EnumObj->FolderPath);
            EnumObj->hFind = FindFirstFileA(SearchPattern, &EnumObj->FindData);
            EnumObj->HasFirst = TRUE;

            if (EnumObj->hFind == INVALID_HANDLE_VALUE)
            {
                EnumObj->Exhausted = TRUE;
                break;
            }
            GotEntry = TRUE;
        }
        else
        {
            if (!FindNextFileA(EnumObj->hFind, &EnumObj->FindData))
            {
                EnumObj->Exhausted = TRUE;
                break;
            }
            GotEntry = TRUE;
        }

        if (GotEntry)
        {
            PCSTR Name = EnumObj->FindData.cFileName;
            DWORD Attr = EnumObj->FindData.dwFileAttributes;

            /* Skip '.', '..', dan file HIDDEN/SYSTEM (seperti desktop.ini) */
            if ((Name[0] == '.' && Name[1] == '\0') ||
                (Name[0] == '.' && Name[1] == '.' && Name[2] == '\0') ||
                (Attr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
            {
                continue;
            }

            LPITEMIDLIST Pidl = ShpCreateFsPidl(Name, Attr);
            if (!Pidl)
            {
                if (pceltFetched) *pceltFetched = Fetched;
                return E_OUTOFMEMORY;
            }

            rgelt[Fetched++] = Pidl;
        }
    }

    if (pceltFetched) *pceltFetched = Fetched;
    return (Fetched == celt) ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE
FsEnum_Skip(
    IN IEnumIDList *This,
    IN ULONG        celt
)
{
    for (ULONG i = 0; i < celt; i++)
    {
        LPITEMIDLIST Dummy = NULL;
        ULONG Fetched = 0;
        if (FsEnum_Next(This, 1, &Dummy, &Fetched) != S_OK)
        {
            return S_FALSE;
        }
        if (Dummy) CoTaskMemFree(Dummy);
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsEnum_Reset(
    IN IEnumIDList *This
)
{
    PFS_ENUM_IDLIST_OBJ EnumObj = (PFS_ENUM_IDLIST_OBJ)This;
    if (EnumObj->hFind != INVALID_HANDLE_VALUE && EnumObj->hFind != NULL)
    {
        FindClose(EnumObj->hFind);
        EnumObj->hFind = INVALID_HANDLE_VALUE;
    }
    EnumObj->HasFirst  = FALSE;
    EnumObj->Exhausted = FALSE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsEnum_Clone(
    IN  IEnumIDList  *This,
    OUT IEnumIDList **ppenum
)
{
    UNREFERENCED_PARAMETER(This);
    if (ppenum) *ppenum = NULL;
    return E_NOTIMPL;
}

static CONST IEnumIDListVtbl gFsEnumVtbl =
{
    FsEnum_QueryInterface,
    FsEnum_AddRef,
    FsEnum_Release,
    FsEnum_Next,
    FsEnum_Skip,
    FsEnum_Reset,
    FsEnum_Clone
};

//
// IShellFolder
//

static HRESULT STDMETHODCALLTYPE
FsFolder_QueryInterface(
    IN  IShellFolder *This,
    IN  REFIID        riid,
    OUT PVOID        *ppvObject
)
{
    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblShellFolder);

    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IShellFolder))
    {
        *ppvObject = &Obj->lpVtblShellFolder;
        Obj->lpVtblShellFolder->AddRef(This);
        return S_OK;
    }

    if (IsEqualIID(riid, &IID_IPersist) || IsEqualIID(riid, &IID_IPersistPropertyBag))
    {
        *ppvObject = &Obj->lpVtblPersistPropBag;
        Obj->lpVtblShellFolder->AddRef(This);
        return S_OK;
    }

    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE
FsFolder_AddRef(
    IN IShellFolder *This
)
{
    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblShellFolder);
    return (ULONG)InterlockedIncrement(&Obj->RefCount);
}

static ULONG STDMETHODCALLTYPE
FsFolder_Release(
    IN IShellFolder *This
)
{
    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblShellFolder);
    LONG Ref = InterlockedDecrement(&Obj->RefCount);
    if (Ref == 0)
    {
        RtlFreeHeap(RtlGetProcessHeap(), 0, Obj);
    }
    return (ULONG)Ref;
}

static HRESULT STDMETHODCALLTYPE
FsFolder_EnumObjects(
    IN  IShellFolder  *This,
    IN  HWND           hwnd,
    IN  DWORD          grfFlags,
    OUT IEnumIDList  **ppenumIDList
)
{
    UNREFERENCED_PARAMETER(hwnd);
    UNREFERENCED_PARAMETER(grfFlags);

    if (!ppenumIDList) return E_POINTER;
    *ppenumIDList = NULL;

    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblShellFolder);
    if (Obj->RootPath[0] == '\0')
    {
        return E_FAIL;
    }

    PFS_ENUM_IDLIST_OBJ EnumObj = (PFS_ENUM_IDLIST_OBJ)RtlAllocateHeap(
        RtlGetProcessHeap(), 0, sizeof(FS_ENUM_IDLIST_OBJ));
    if (!EnumObj)
    {
        return E_OUTOFMEMORY;
    }

    RtlZeroMemory(EnumObj, sizeof(FS_ENUM_IDLIST_OBJ));
    EnumObj->lpVtbl   = &gFsEnumVtbl;
    EnumObj->RefCount = 1;
    EnumObj->hFind    = INVALID_HANDLE_VALUE;
    RtlCopyRawStringN(EnumObj->FolderPath, Obj->RootPath, sizeof(EnumObj->FolderPath) - 1);

    *ppenumIDList = (IEnumIDList *)EnumObj;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsFolder_GetDisplayNameOf(
    IN  IShellFolder  *This,
    IN  LPCITEMIDLIST  pidl,
    IN  DWORD          uFlags,
    OUT LPSTRRET       pName
)
{
    if (!pidl || !pName || pidl->mkid.cb < sizeof(VEA_FS_ITEMID))
    {
        return E_INVALIDARG;
    }

    PSHELL_FS_FOLDER_OBJ Obj  = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblShellFolder);
    PVEA_FS_ITEMID       Item = (PVEA_FS_ITEMID)pidl;

    pName->uType = STRRET_CSTR;
    RtlZeroMemory(pName->cStr, sizeof(pName->cStr));

    if (uFlags & SHGDN_FORPARSING)
    {
        RtlStringCbPrintfA(pName->cStr, sizeof(pName->cStr), "%s/%s", Obj->RootPath, Item->FileName);
    }
    else
    {
        RtlCopyRawStringN(pName->cStr, Item->FileName, sizeof(pName->cStr) - 1);
    }

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsFolder_GetAttributesOf(
    IN     IShellFolder   *This,
    IN     UINT            cidl,
    IN     LPCITEMIDLIST  *apidl,
    IN OUT ULONG          *rgfInOut
)
{
    UNREFERENCED_PARAMETER(This);
    if (!rgfInOut) return E_POINTER;

    if (cidl > 0 && apidl && apidl[0] && apidl[0]->mkid.cb >= sizeof(VEA_FS_ITEMID))
    {
        PVEA_FS_ITEMID Item = (PVEA_FS_ITEMID)apidl[0];
        *rgfInOut = Item->Attributes;
    }
    return S_OK;
}

/* Stub method IShellFolder yang belum dipakai */
static HRESULT STDMETHODCALLTYPE FsFolder_ParseDisplayName(IShellFolder *This, HWND hwnd, PVOID pbc, PWSTR pszDisplayName, ULONG *pchEaten, LPITEMIDLIST *ppidl, ULONG *pdwAttributes)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(hwnd); UNREFERENCED_PARAMETER(pbc); UNREFERENCED_PARAMETER(pszDisplayName); UNREFERENCED_PARAMETER(pchEaten); UNREFERENCED_PARAMETER(ppidl); UNREFERENCED_PARAMETER(pdwAttributes); return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE FsFolder_BindToObject(IShellFolder *This, LPCITEMIDLIST pidl, PVOID pbc, REFIID riid, PVOID *ppv)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(pidl); UNREFERENCED_PARAMETER(pbc); UNREFERENCED_PARAMETER(riid); if (ppv) *ppv = NULL; return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE FsFolder_BindToStorage(IShellFolder *This, LPCITEMIDLIST pidl, PVOID pbc, REFIID riid, PVOID *ppv)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(pidl); UNREFERENCED_PARAMETER(pbc); UNREFERENCED_PARAMETER(riid); if (ppv) *ppv = NULL; return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE FsFolder_CompareIDs(IShellFolder *This, LPARAM lParam, LPCITEMIDLIST pidl1, LPCITEMIDLIST pidl2)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(lParam); UNREFERENCED_PARAMETER(pidl1); UNREFERENCED_PARAMETER(pidl2); return 0; }

static HRESULT STDMETHODCALLTYPE FsFolder_CreateViewObject(IShellFolder *This, HWND hwndOwner, REFIID riid, PVOID *ppv)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(hwndOwner); UNREFERENCED_PARAMETER(riid); if (ppv) *ppv = NULL; return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE FsFolder_GetUIObjectOf(IShellFolder *This, HWND hwndOwner, UINT cidl, LPCITEMIDLIST *apidl, REFIID riid, UINT *rgfReserved, PVOID *ppv)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(hwndOwner); UNREFERENCED_PARAMETER(cidl); UNREFERENCED_PARAMETER(apidl); UNREFERENCED_PARAMETER(riid); UNREFERENCED_PARAMETER(rgfReserved); if (ppv) *ppv = NULL; return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE FsFolder_SetNameOf(IShellFolder *This, HWND hwnd, LPCITEMIDLIST pidl, PWSTR pszName, DWORD uFlags, LPITEMIDLIST *ppidlOut)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(hwnd); UNREFERENCED_PARAMETER(pidl); UNREFERENCED_PARAMETER(pszName); UNREFERENCED_PARAMETER(uFlags); if (ppidlOut) *ppidlOut = NULL; return E_NOTIMPL; }

static CONST IShellFolderVtbl gFsFolderVtbl =
{
    FsFolder_QueryInterface,
    FsFolder_AddRef,
    FsFolder_Release,
    FsFolder_ParseDisplayName,
    FsFolder_EnumObjects,
    FsFolder_BindToObject,
    FsFolder_BindToStorage,
    FsFolder_CompareIDs,
    FsFolder_CreateViewObject,
    FsFolder_GetAttributesOf,
    FsFolder_GetUIObjectOf,
    FsFolder_GetDisplayNameOf,
    FsFolder_SetNameOf
};

//
// IPersistPropertyBag
//

static HRESULT STDMETHODCALLTYPE
FsPropBag_QueryInterface(
    IN  IPersistPropertyBag *This,
    IN  REFIID               riid,
    OUT PVOID               *ppvObject
)
{
    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblPersistPropBag);
    return FsFolder_QueryInterface((IShellFolder *)&Obj->lpVtblShellFolder, riid, ppvObject);
}

static ULONG STDMETHODCALLTYPE
FsPropBag_AddRef(
    IN IPersistPropertyBag *This
)
{
    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblPersistPropBag);
    return FsFolder_AddRef((IShellFolder *)&Obj->lpVtblShellFolder);
}

static ULONG STDMETHODCALLTYPE
FsPropBag_Release(
    IN IPersistPropertyBag *This
)
{
    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblPersistPropBag);
    return FsFolder_Release((IShellFolder *)&Obj->lpVtblShellFolder);
}

static HRESULT STDMETHODCALLTYPE
FsPropBag_GetClassID(
    IN  IPersistPropertyBag *This,
    OUT CLSID               *pClassID
)
{
    UNREFERENCED_PARAMETER(This);
    if (!pClassID) return E_POINTER;
    *pClassID = CLSID_ShellFSFolder;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsPropBag_InitNew(
    IN IPersistPropertyBag *This
)
{
    UNREFERENCED_PARAMETER(This);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsPropBag_Load(
    IN IPersistPropertyBag *This,
    IN IPropertyBag        *pPropBag,
    IN PVOID                pErrorLog
)
{
    UNREFERENCED_PARAMETER(pErrorLog);
    if (!pPropBag) return E_POINTER;

    PSHELL_FS_FOLDER_OBJ Obj = CONTAINING_RECORD(This, SHELL_FS_FOLDER_OBJ, lpVtblPersistPropBag);

    CHAR RawPath[MAX_PATH];
    RtlZeroMemory(RawPath, sizeof(RawPath));

    /* Di VeaOS, IPropertyBag::Read untuk "TargetFolderPath" langsung mengisi buffer CHAR[MAX_PATH] */
    HRESULT hr = pPropBag->lpVtbl->Read(pPropBag, "TargetFolderPath", RawPath, NULL);
    if (FAILED(hr) || RawPath[0] == '\0')
    {
        return E_FAIL;
    }

    ExpandEnvironmentStringsA(RawPath, Obj->RootPath, sizeof(Obj->RootPath));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
FsPropBag_Save(
    IN IPersistPropertyBag *This,
    IN IPropertyBag        *pPropBag,
    IN BOOL                 fClearDirty,
    IN BOOL                 fSaveAllProperties
)
{
    UNREFERENCED_PARAMETER(This);
    UNREFERENCED_PARAMETER(pPropBag);
    UNREFERENCED_PARAMETER(fClearDirty);
    UNREFERENCED_PARAMETER(fSaveAllProperties);
    return E_NOTIMPL;
}

static CONST IPersistPropertyBagVtbl gFsPropBagVtbl =
{
    FsPropBag_QueryInterface,
    FsPropBag_AddRef,
    FsPropBag_Release,
    FsPropBag_GetClassID,
    FsPropBag_InitNew,
    FsPropBag_Load,
    FsPropBag_Save
};

HRESULT
ShpCreateShellFSFolderInstance(
    IN  LPUNKNOWN pUnkOuter,
    IN  REFIID    riid,
    OUT PVOID    *ppvObject
)
{
    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    if (pUnkOuter != NULL) return CLASS_E_NOAGGREGATION;

    PSHELL_FS_FOLDER_OBJ Obj = (PSHELL_FS_FOLDER_OBJ)RtlAllocateHeap(
        RtlGetProcessHeap(), 0, sizeof(SHELL_FS_FOLDER_OBJ));
    if (!Obj) return E_OUTOFMEMORY;

    RtlZeroMemory(Obj, sizeof(SHELL_FS_FOLDER_OBJ));
    Obj->lpVtblShellFolder    = &gFsFolderVtbl;
    Obj->lpVtblPersistPropBag = &gFsPropBagVtbl;
    Obj->RefCount             = 1;

    HRESULT hr = FsFolder_QueryInterface((IShellFolder *)&Obj->lpVtblShellFolder, riid, ppvObject);
    FsFolder_Release((IShellFolder *)&Obj->lpVtblShellFolder);
    return hr;
}

/* PUBLIC *****************************************************************/

/* EOF */