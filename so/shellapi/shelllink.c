/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : shelllink.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Shellink
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <shellapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file shelllink.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

typedef struct _SHELL_LINK_OBJ
{
    CONST IShellLinkAVtbl  *lpVtblShellLink;
    CONST IPersistFileVtbl *lpVtblPersistFile;
    LONG                    RefCount;
    BOOL                    IsDirty;
    CHAR                    CurrentFile[MAX_PATH];
    VEA_SHORTCUT_INFO       Info;
} SHELL_LINK_OBJ, *PSHELL_LINK_OBJ;

static LONG gShellLinkServerLocks = 0;

/* PRIVATE ****************************************************************/

static BOOL
ShpHasInitPropertyBag(
    IN REFCLSID rclsid
)
{
    CHAR SubKey[128];
    RtlStringCbPrintfA(
        SubKey,
        sizeof(SubKey),
        "CLSID/{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}/InitPropertyBag",
        rclsid->Data1,
        rclsid->Data2,
        rclsid->Data3,
        rclsid->Data4[0], rclsid->Data4[1],
        rclsid->Data4[2], rclsid->Data4[3],
        rclsid->Data4[4], rclsid->Data4[5],
        rclsid->Data4[6], rclsid->Data4[7]
    );

    HKEY hKey = NULL;
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, SubKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS && hKey)
    {
        RegCloseKey(hKey);
        return TRUE;
    }

    return FALSE;
}

static VOID
ShpWideToAnsi(
    IN  LPCOLESTR Src,
    OUT PSTR      Dst,
    IN  ULONG     DstSize
)
{
    if (!Dst || DstSize == 0) return;
    Dst[0] = '\0';
    if (!Src) return;

    ULONG i = 0;
    for (; Src[i] != 0 && i + 1 < DstSize; i++)
    {
        Dst[i] = (Src[i] < 0x7F) ? (CHAR)Src[i] : '?';
    }
    Dst[i] = '\0';
}

static VOID
ShpAnsiToWide(
    IN  PCSTR    Src,
    OUT LPOLESTR Dst,
    IN  ULONG    DstChars
)
{
    if (!Dst || DstChars == 0) return;
    Dst[0] = 0;
    if (!Src) return;

    ULONG i = 0;
    for (; Src[i] != '\0' && i + 1 < DstChars; i++)
    {
        Dst[i] = (WCHAR)(UCHAR)Src[i];
    }
    Dst[i] = 0;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_QueryInterface(
    IN  IShellLinkA *This,
    IN  REFIID       riid,
    OUT PVOID       *ppvObject
)
{
    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IShellLinkA))
    {
        *ppvObject = &Obj->lpVtblShellLink;
        Obj->lpVtblShellLink->AddRef(This);
        return S_OK;
    }

    if (IsEqualIID(riid, &IID_IPersist) || IsEqualIID(riid, &IID_IPersistFile))
    {
        /* Geser pointer This ke vtable kedua! */
        *ppvObject = &Obj->lpVtblPersistFile;
        Obj->lpVtblShellLink->AddRef(This);
        return S_OK;
    }

    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE
ShellLink_AddRef(
    IN IShellLinkA *This
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);
    return (ULONG)InterlockedIncrement(&Obj->RefCount);
}

static ULONG STDMETHODCALLTYPE
ShellLink_Release(
    IN IShellLinkA *This
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);
    LONG Ref = InterlockedDecrement(&Obj->RefCount);
    if (Ref == 0)
    {
        ShFreeShortcut(&Obj->Info);
        RtlFreeHeap(RtlGetProcessHeap(), 0, Obj);
        InterlockedDecrement(&gShellLinkServerLocks);
    }
    return (ULONG)Ref;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetPath(
    IN     IShellLinkA *This,
    OUT    PSTR         pszFile,
    IN     INT          cch,
    IN OUT PVOID        pfd,
    IN     DWORD        fFlags
)
{
    UNREFERENCED_PARAMETER(pfd);
    UNREFERENCED_PARAMETER(fFlags);

    if (!pszFile || cch <= 0) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(pszFile, (SIZE_T)cch);
    RtlCopyRawStringN(pszFile, Obj->Info.TargetPath, (ULONG)(cch - 1));
    return (Obj->Info.TargetPath[0] != '\0') ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetPath(
    IN IShellLinkA *This,
    IN PCSTR        pszFile
)
{
    if (!pszFile) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(Obj->Info.TargetPath, sizeof(Obj->Info.TargetPath));
    RtlCopyRawStringN(Obj->Info.TargetPath, (PCHAR)pszFile, sizeof(Obj->Info.TargetPath) - 1);
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetDescription(
    IN  IShellLinkA *This,
    OUT PSTR         pszName,
    IN  INT          cch
)
{
    if (!pszName || cch <= 0) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(pszName, (SIZE_T)cch);
    RtlCopyRawStringN(pszName, Obj->Info.DisplayName, (ULONG)(cch - 1));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetDescription(
    IN IShellLinkA *This,
    IN PCSTR        pszName
)
{
    if (!pszName) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(Obj->Info.DisplayName, sizeof(Obj->Info.DisplayName));
    RtlCopyRawStringN(Obj->Info.DisplayName, (PCHAR)pszName, sizeof(Obj->Info.DisplayName) - 1);
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetWorkingDirectory(
    IN  IShellLinkA *This,
    OUT PSTR         pszDir,
    IN  INT          cch
)
{
    if (!pszDir || cch <= 0) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(pszDir, (SIZE_T)cch);
    RtlCopyRawStringN(pszDir, Obj->Info.WorkingDir, (ULONG)(cch - 1));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetWorkingDirectory(
    IN IShellLinkA *This,
    IN PCSTR        pszDir
)
{
    if (!pszDir) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(Obj->Info.WorkingDir, sizeof(Obj->Info.WorkingDir));
    RtlCopyRawStringN(Obj->Info.WorkingDir, (PCHAR)pszDir, sizeof(Obj->Info.WorkingDir) - 1);
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetArguments(
    IN  IShellLinkA *This,
    OUT PSTR         pszArgs,
    IN  INT          cch
)
{
    if (!pszArgs || cch <= 0) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(pszArgs, (SIZE_T)cch);
    RtlCopyRawStringN(pszArgs, Obj->Info.Arguments, (ULONG)(cch - 1));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetArguments(
    IN IShellLinkA *This,
    IN PCSTR        pszArgs
)
{
    if (!pszArgs) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(Obj->Info.Arguments, sizeof(Obj->Info.Arguments));
    RtlCopyRawStringN(Obj->Info.Arguments, (PCHAR)pszArgs, sizeof(Obj->Info.Arguments) - 1);
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetShowCmd(
    IN  IShellLinkA *This,
    OUT INT         *piShowCmd
)
{
    if (!piShowCmd) return E_POINTER;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    *piShowCmd = (INT)(Obj->Info.ShowCommand ? Obj->Info.ShowCommand : SW_SHOWNORMAL);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetShowCmd(
    IN IShellLinkA *This,
    IN INT          iShowCmd
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);
    Obj->Info.ShowCommand = (ULONG)iShowCmd;
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_GetIconLocation(
    IN  IShellLinkA *This,
    OUT PSTR         pszIconPath,
    IN  INT          cch,
    OUT INT         *piIcon
)
{
    if (!pszIconPath || cch <= 0 || !piIcon) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(pszIconPath, (SIZE_T)cch);
    RtlCopyRawStringN(pszIconPath, Obj->Info.CustomIconPath, (ULONG)(cch - 1));
    *piIcon = Obj->Info.CustomIconIndex;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
ShellLink_SetIconLocation(
    IN IShellLinkA *This,
    IN PCSTR        pszIconPath,
    IN INT          iIcon
)
{
    if (!pszIconPath) return E_INVALIDARG;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblShellLink);

    RtlZeroMemory(Obj->Info.CustomIconPath, sizeof(Obj->Info.CustomIconPath));
    RtlCopyRawStringN(Obj->Info.CustomIconPath, (PCHAR)pszIconPath, sizeof(Obj->Info.CustomIconPath) - 1);
    Obj->Info.CustomIconIndex = iIcon;
    Obj->IsDirty = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ShellLink_GetIDList(IShellLinkA *This, PVOID *ppidl)
{ UNREFERENCED_PARAMETER(This); if (ppidl) *ppidl = NULL; return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE ShellLink_SetIDList(IShellLinkA *This, PVOID pidl)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(pidl); return E_NOTIMPL; }

static HRESULT STDMETHODCALLTYPE ShellLink_GetHotkey(IShellLinkA *This, WORD *pwHotkey)
{ UNREFERENCED_PARAMETER(This); if (pwHotkey) *pwHotkey = 0; return S_OK; }

static HRESULT STDMETHODCALLTYPE ShellLink_SetHotkey(IShellLinkA *This, WORD wHotkey)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(wHotkey); return S_OK; }

static HRESULT STDMETHODCALLTYPE ShellLink_SetRelativePath(IShellLinkA *This, PCSTR pszPathRel, DWORD dwReserved)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(pszPathRel); UNREFERENCED_PARAMETER(dwReserved); return S_OK; }

static HRESULT STDMETHODCALLTYPE ShellLink_Resolve(IShellLinkA *This, HWND hwnd, DWORD fFlags)
{ UNREFERENCED_PARAMETER(This); UNREFERENCED_PARAMETER(hwnd); UNREFERENCED_PARAMETER(fFlags); return S_OK; }

static CONST IShellLinkAVtbl gShellLinkVtbl =
{
    ShellLink_QueryInterface,
    ShellLink_AddRef,
    ShellLink_Release,
    ShellLink_GetPath,
    ShellLink_GetIDList,
    ShellLink_SetIDList,
    ShellLink_GetDescription,
    ShellLink_SetDescription,
    ShellLink_GetWorkingDirectory,
    ShellLink_SetWorkingDirectory,
    ShellLink_GetArguments,
    ShellLink_SetArguments,
    ShellLink_GetHotkey,
    ShellLink_SetHotkey,
    ShellLink_GetShowCmd,
    ShellLink_SetShowCmd,
    ShellLink_GetIconLocation,
    ShellLink_SetIconLocation,
    ShellLink_SetRelativePath,
    ShellLink_Resolve,
    ShellLink_SetPath
};

static HRESULT STDMETHODCALLTYPE
PersistFile_QueryInterface(
    IN  IPersistFile *This,
    IN  REFIID        riid,
    OUT PVOID        *ppvObject
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);
    return ShellLink_QueryInterface((IShellLinkA *)&Obj->lpVtblShellLink, riid, ppvObject);
}

static ULONG STDMETHODCALLTYPE
PersistFile_AddRef(
    IN IPersistFile *This
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);
    return ShellLink_AddRef((IShellLinkA *)&Obj->lpVtblShellLink);
}

static ULONG STDMETHODCALLTYPE
PersistFile_Release(
    IN IPersistFile *This
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);
    return ShellLink_Release((IShellLinkA *)&Obj->lpVtblShellLink);
}

static HRESULT STDMETHODCALLTYPE
PersistFile_GetClassID(
    IN  IPersistFile *This,
    OUT CLSID        *pClassID
)
{
    UNREFERENCED_PARAMETER(This);
    if (!pClassID) return E_POINTER;
    *pClassID = CLSID_ShellLink;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
PersistFile_IsDirty(
    IN IPersistFile *This
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);
    return Obj->IsDirty ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE
PersistFile_Load(
    IN IPersistFile *This,
    IN LPCOLESTR     pszFileName,
    IN DWORD         dwMode
)
{
    UNREFERENCED_PARAMETER(dwMode);
    if (!pszFileName) return E_INVALIDARG;

    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);

    CHAR AnsiPath[MAX_PATH];
    ShpWideToAnsi(pszFileName, AnsiPath, sizeof(AnsiPath));

    ShFreeShortcut(&Obj->Info);
    if (!ShLoadShortcutA(AnsiPath, &Obj->Info))
    {
        return E_FAIL;
    }

    RtlCopyRawStringN(Obj->CurrentFile, AnsiPath, sizeof(Obj->CurrentFile) - 1);
    Obj->IsDirty = FALSE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
PersistFile_Save(
    IN IPersistFile *This,
    IN LPCOLESTR     pszFileName,
    IN BOOL          fRemember
)
{
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);

    CHAR TargetFile[MAX_PATH];
    if (pszFileName != NULL)
    {
        ShpWideToAnsi(pszFileName, TargetFile, sizeof(TargetFile));
    }
    else if (Obj->CurrentFile[0] != '\0')
    {
        RtlCopyRawStringN(TargetFile, Obj->CurrentFile, sizeof(TargetFile) - 1);
    }
    else
    {
        return E_INVALIDARG;
    }

    if (!ShSaveShortcutA(TargetFile, &Obj->Info))
    {
        return E_FAIL;
    }

    if (fRemember)
    {
        RtlCopyRawStringN(Obj->CurrentFile, TargetFile, sizeof(Obj->CurrentFile) - 1);
        Obj->IsDirty = FALSE;
    }

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
PersistFile_SaveCompleted(
    IN IPersistFile *This,
    IN LPCOLESTR     pszFileName
)
{
    UNREFERENCED_PARAMETER(This);
    UNREFERENCED_PARAMETER(pszFileName);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE
PersistFile_GetCurFile(
    IN  IPersistFile *This,
    OUT LPOLESTR     *ppszFileName
)
{
    if (!ppszFileName) return E_POINTER;
    PSHELL_LINK_OBJ Obj = CONTAINING_RECORD(This, SHELL_LINK_OBJ, lpVtblPersistFile);

    if (Obj->CurrentFile[0] == '\0')
    {
        *ppszFileName = NULL;
        return S_FALSE;
    }

    ULONG Len = RtlRawStringLength(Obj->CurrentFile) + 1;
    LPOLESTR WideBuf = (LPOLESTR)RtlAllocateHeap(RtlGetProcessHeap(), 0, Len * sizeof(WCHAR));
    if (!WideBuf) return E_OUTOFMEMORY;

    ShpAnsiToWide(Obj->CurrentFile, WideBuf, Len);
    *ppszFileName = WideBuf;
    return S_OK;
}

static CONST IPersistFileVtbl gPersistFileVtbl =
{
    PersistFile_QueryInterface,
    PersistFile_AddRef,
    PersistFile_Release,
    PersistFile_GetClassID,
    PersistFile_IsDirty,
    PersistFile_Load,
    PersistFile_Save,
    PersistFile_SaveCompleted,
    PersistFile_GetCurFile
};

static HRESULT STDMETHODCALLTYPE
ShellLinkCF_QueryInterface(
    IN  IClassFactory *This,
    IN  REFIID         riid,
    OUT PVOID         *ppvObject
)
{
    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IClassFactory))
    {
        *ppvObject = This;
        return S_OK;
    }

    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE ShellLinkCF_AddRef(IClassFactory *This)
{ UNREFERENCED_PARAMETER(This); return 2; }

static ULONG STDMETHODCALLTYPE ShellLinkCF_Release(IClassFactory *This)
{ UNREFERENCED_PARAMETER(This); return 1; }

static HRESULT STDMETHODCALLTYPE
ShellLinkCF_CreateInstance(
    IN  IClassFactory *This,
    IN  LPUNKNOWN      pUnkOuter,
    IN  REFIID         riid,
    OUT PVOID         *ppvObject
)
{
    UNREFERENCED_PARAMETER(This);

    if (!ppvObject) return E_POINTER;
    *ppvObject = NULL;

    if (pUnkOuter != NULL)
    {
        return CLASS_E_NOAGGREGATION;
    }

    PSHELL_LINK_OBJ Obj = (PSHELL_LINK_OBJ)RtlAllocateHeap(
        RtlGetProcessHeap(), 0, sizeof(SHELL_LINK_OBJ));
    if (!Obj)
    {
        return E_OUTOFMEMORY;
    }

    RtlZeroMemory(Obj, sizeof(SHELL_LINK_OBJ));
    Obj->lpVtblShellLink   = &gShellLinkVtbl;
    Obj->lpVtblPersistFile = &gPersistFileVtbl;
    Obj->RefCount          = 1;
    Obj->Info.Subsystem    = VS_SUBSYSTEM_WIN32;
    Obj->Info.ShowCommand  = SW_SHOWNORMAL;

    InterlockedIncrement(&gShellLinkServerLocks);

    HRESULT hr = ShellLink_QueryInterface((IShellLinkA *)&Obj->lpVtblShellLink, riid, ppvObject);
    ShellLink_Release((IShellLinkA *)&Obj->lpVtblShellLink);
    return hr;
}

static HRESULT STDMETHODCALLTYPE
ShellLinkCF_LockServer(
    IN IClassFactory *This,
    IN BOOL           fLock
)
{
    UNREFERENCED_PARAMETER(This);
    if (fLock) InterlockedIncrement(&gShellLinkServerLocks);
    else       InterlockedDecrement(&gShellLinkServerLocks);
    return S_OK;
}

static CONST IClassFactoryVtbl gShellLinkCFVtbl =
{
    ShellLinkCF_QueryInterface,
    ShellLinkCF_AddRef,
    ShellLinkCF_Release,
    ShellLinkCF_CreateInstance,
    ShellLinkCF_LockServer
};

static IClassFactory gShellLinkFactory = { &gShellLinkCFVtbl };

static HRESULT STDMETHODCALLTYPE
FsFolderCF_CreateInstance(
    IN  IClassFactory *This,
    IN  LPUNKNOWN      pUnkOuter,
    IN  REFIID         riid,
    OUT PVOID         *ppvObject
)
{
    UNREFERENCED_PARAMETER(This);
    return ShpCreateShellFSFolderInstance(pUnkOuter, riid, ppvObject);
}

static CONST IClassFactoryVtbl gFsFolderCFVtbl =
{
    ShellLinkCF_QueryInterface,
    ShellLinkCF_AddRef,
    ShellLinkCF_Release,
    FsFolderCF_CreateInstance,
    ShellLinkCF_LockServer
};

static IClassFactory gFsFolderFactory = { &gFsFolderCFVtbl };

/* PUBLIC *****************************************************************/

HRESULT
STDMETHODCALLTYPE
DllGetClassObject(
    IN  REFCLSID rclsid,
    IN  REFIID   riid,
    OUT PVOID   *ppv
)
{
    if (!rclsid || !riid || !ppv)
    {
        return E_INVALIDARG;
    }

    *ppv = NULL;

    if (IsEqualCLSID(rclsid, &CLSID_ShellLink))
    {
        return ShellLinkCF_QueryInterface(&gShellLinkFactory, riid, ppv);
    }

    if (IsEqualCLSID(rclsid, &CLSID_ShellFSFolder) || ShpHasInitPropertyBag(rclsid))
    {
        return ShellLinkCF_QueryInterface(&gFsFolderFactory, riid, ppv);
    }

    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT
STDMETHODCALLTYPE
DllCanUnloadNow(
    VOID
)
{
    return (gShellLinkServerLocks == 0) ? S_OK : S_FALSE;
}

/* EOF */