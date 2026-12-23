#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <psdk/objbase.h>
#include <psdk/shobjidl.h>

// 
// CSIDL
//

#define CSIDL_DESKTOP                   0x0000  /* <user>/Desktop */
#define CSIDL_INTERNET                  0x0001
#define CSIDL_PROGRAMS                  0x0002  /* Start Menu/Programs */
#define CSIDL_CONTROLS                  0x0003
#define CSIDL_PRINTERS                  0x0004
#define CSIDL_PERSONAL                  0x0005  /* <user>/Documents */
#define CSIDL_MYDOCUMENTS               CSIDL_PERSONAL
#define CSIDL_FAVORITES                 0x0006
#define CSIDL_STARTUP                   0x0007  /* Start Menu/Programs/Startup */
#define CSIDL_RECENT                    0x0008
#define CSIDL_SENDTO                    0x0009
#define CSIDL_BITBUCKET                 0x000A  /* Recycle Bin */
#define CSIDL_STARTMENU                 0x000B  /* <user>/Start Menu */
#define CSIDL_MYMUSIC                   0x000D  /* <user>/Music */
#define CSIDL_MYVIDEO                   0x000E  /* <user>/Videos */
#define CSIDL_DESKTOPDIRECTORY          0x0010  /* <user>/Desktop (fisik) */
#define CSIDL_DRIVES                    0x0011  /* My Computer */
#define CSIDL_NETWORK                   0x0012
#define CSIDL_NETHOOD                   0x0013
#define CSIDL_FONTS                     0x0014  /* D1P1:/VeaOS/Fonts */
#define CSIDL_TEMPLATES                 0x0015
#define CSIDL_COMMON_STARTMENU          0x0016  /* All Users/Start Menu */
#define CSIDL_COMMON_PROGRAMS           0x0017  /* All Users/Start Menu/Programs */
#define CSIDL_COMMON_STARTUP            0x0018
#define CSIDL_COMMON_DESKTOPDIRECTORY   0x0019  /* D1P1:/Users/Public/Desktop */
#define CSIDL_APPDATA                   0x001A  /* <user>/AppData/Roaming */
#define CSIDL_PRINTHOOD                 0x001B
#define CSIDL_LOCAL_APPDATA             0x001C  /* <user>/AppData/Local */
#define CSIDL_COMMON_FAVORITES          0x001F
#define CSIDL_COMMON_APPDATA            0x0023  /* D1P1:/ProgramData */
#define CSIDL_WINDOWS                   0x0024  /* %SYSTEMROOT% (D1P1:/VeaOS) */
#define CSIDL_SYSTEM                    0x0025  /* D1P1:/VeaOS/SystemReserved */
#define CSIDL_PROGRAM_FILES             0x0026  /* D1P1:/Program Files */
#define CSIDL_MYPICTURES                0x0027  /* <user>/Pictures */
#define CSIDL_PROFILE                   0x0028  /* %USERPROFILE% */
#define CSIDL_COMMON_DOCUMENTS          0x002E  /* D1P1:/Users/Public/Documents */
#define CSIDL_COMMON_MUSIC              0x0035
#define CSIDL_COMMON_PICTURES           0x0036
#define CSIDL_COMMON_VIDEO              0x0037
#define CSIDL_RESOURCES                 0x0038  /* D1P1:/VeaOS/Resources (Theme) */

//
// CSIDL Flags
//

#define CSIDL_FLAG_CREATE               0x8000  /* Bikin foldernya kalau belum ada */
#define CSIDL_FLAG_DONT_VERIFY          0x4000  /* Jangan cek eksistensi folder di disk */
#define CSIDL_FLAG_DONT_UNEXPAND        0x2000
#define CSIDL_FLAG_NO_ALIAS             0x1000
#define CSIDL_FLAG_PER_USER_INIT        0x0800
#define CSIDL_FLAG_MASK                 0xFF00

//
// SHGFP Type
//

typedef enum _SHGFP_TYPE
{
    SHGFP_TYPE_CURRENT = 0,
    SHGFP_TYPE_DEFAULT = 1
} SHGFP_TYPE;

//
// SHELLAPI STATUS
//

#define S_OK            ((HRESULT)0x00000000L)
#define E_FAIL          ((HRESULT)0x80004005L)
#define E_INVALIDARG    ((HRESULT)0x80070057L)

typedef struct _VEA_SHORTCUT_INFO
{
    USHORT Subsystem;
    ULONG  ShowCommand;
    ULONG  Flags;

    CHAR   DisplayName[64];
    CHAR   TargetPath[MAX_PATH];
    CHAR   WorkingDir[MAX_PATH];
    CHAR   Arguments[192];

    CHAR   CustomIconPath[MAX_PATH];
    INT    CustomIconIndex;
    HICON  hIcon;
} VEA_SHORTCUT_INFO, *PVEA_SHORTCUT_INFO;

//
// Shell Execute Flag & Error
//

#define SE_ERR_FNF                  2   /* File not found */
#define SE_ERR_PNF                  3   /* Path not found */
#define SE_ERR_ACCESSDENIED         5   /* Access denied */
#define SE_ERR_OOM                  8   /* Out of memory */
#define SE_ERR_SHARE                26
#define SE_ERR_ASSOCINCOMPLETE      27
#define SE_ERR_DDETIMEOUT           28
#define SE_ERR_DDEFAIL              29
#define SE_ERR_DDEBUSY              30
#define SE_ERR_NOASSOC              31  /* Tidak ada aplikasi asosiasi */
#define SE_ERR_DLLNOTFOUND          32

#define SEE_MASK_DEFAULT            0x00000000
#define SEE_MASK_CLASSNAME          0x00000001
#define SEE_MASK_CLASSKEY           0x00000003
#define SEE_MASK_IDLIST             0x00000004
#define SEE_MASK_INVOKEIDLIST       0x0000000C
#define SEE_MASK_ICON               0x00000010
#define SEE_MASK_HOTKEY             0x00000020
#define SEE_MASK_NOCLOSEPROCESS     0x00000040  /* Isi hProcess (jangan di-CloseHandle) */
#define SEE_MASK_CONNECTNETDRV      0x00000080
#define SEE_MASK_NOASYNC            0x00000100
#define SEE_MASK_FLAG_DDEWAIT       SEE_MASK_NOASYNC
#define SEE_MASK_DOENVSUBST         0x00000200  /* Expand %VAR% di lpFile & lpDirectory */
#define SEE_MASK_FLAG_NO_UI         0x00000400  /* Jangan tampilkan MessageBox error */
#define SEE_MASK_UNICODE            0x00004000
#define SEE_MASK_NO_CONSOLE         0x00008000
#define SEE_MASK_ASYNCOK            0x00100000
#define SEE_MASK_NOQUERYCLASSSTORE  0x01000000
#define SEE_MASK_HMONITOR           0x00200000
#define SEE_MASK_NOZONECHECKS       0x00800000
#define SEE_MASK_WAITFORINPUTIDLE   0x02000000

//
// Shell Execute struct
//

typedef struct _SHELLEXECUTEINFOA
{
    DWORD     cbSize;
    ULONG     fMask;
    HWND      hwnd;
    PSTR     lpVerb;
    PSTR     lpFile;
    PSTR     lpParameters;
    PSTR     lpDirectory;
    INT       nShow;
    HINSTANCE hInstApp;
    PVOID     lpIDList;
    PCSTR     lpClass;
    HKEY      hkeyClass;
    DWORD     dwHotKey;
    union
    {
        HANDLE hIcon;
        HANDLE hMonitor;
    } DUMMYUNIONNAME;
    HANDLE    hProcess;
} SHELLEXECUTEINFOA, *PSHELLEXECUTEINFOA;

DEFINE_GUID(CLSID_ShellLink,
    0x00021401, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IShellLinkA,
    0x000214EE, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IPersist,
    0x0000010C, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

DEFINE_GUID(IID_IPersistFile,
    0x0000010B, 0x0000, 0x0000, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

#define STGM_READ       0x00000000L
#define STGM_WRITE      0x00000001L
#define STGM_READWRITE  0x00000002L
#define STGM_CREATE     0x00001000L

typedef CONST WCHAR *LPCOLESTR;
typedef WCHAR       *LPOLESTR;

/* --- IPersistFile -------------------------------------------------------- */
#undef  INTERFACE
#define INTERFACE IPersistFile
typedef struct IPersistFile IPersistFile, *LPPERSISTFILE;

typedef struct IPersistFileVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IPersist */
    STDMETHOD(GetClassID)(THIS_ OUT CLSID *pClassID) PURE;

    /* IPersistFile */
    STDMETHOD(IsDirty)(THIS) PURE;
    STDMETHOD(Load)(THIS_ IN LPCOLESTR pszFileName, IN DWORD dwMode) PURE;
    STDMETHOD(Save)(THIS_ IN LPCOLESTR pszFileName, IN BOOL fRemember) PURE;
    STDMETHOD(SaveCompleted)(THIS_ IN LPCOLESTR pszFileName) PURE;
    STDMETHOD(GetCurFile)(THIS_ OUT LPOLESTR *ppszFileName) PURE;
} IPersistFileVtbl;

struct IPersistFile
{
    CONST struct IPersistFileVtbl *lpVtbl;
};

/* --- IShellLinkA --------------------------------------------------------- */
#undef  INTERFACE
#define INTERFACE IShellLinkA
typedef struct IShellLinkA IShellLinkA, *LPSHELLLINKA;

typedef struct IShellLinkAVtbl
{
    /* IUnknown */
    STDMETHOD(QueryInterface)(THIS_ IN REFIID riid, OUT PVOID *ppvObject) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    /* IShellLinkA */
    STDMETHOD(GetPath)(THIS_ OUT PSTR pszFile, IN INT cch, IN OUT PVOID pfd, IN DWORD fFlags) PURE;
    STDMETHOD(GetIDList)(THIS_ OUT PVOID *ppidl) PURE;
    STDMETHOD(SetIDList)(THIS_ IN PVOID pidl) PURE;
    STDMETHOD(GetDescription)(THIS_ OUT PSTR pszName, IN INT cch) PURE;
    STDMETHOD(SetDescription)(THIS_ IN PCSTR pszName) PURE;
    STDMETHOD(GetWorkingDirectory)(THIS_ OUT PSTR pszDir, IN INT cch) PURE;
    STDMETHOD(SetWorkingDirectory)(THIS_ IN PCSTR pszDir) PURE;
    STDMETHOD(GetArguments)(THIS_ OUT PSTR pszArgs, IN INT cch) PURE;
    STDMETHOD(SetArguments)(THIS_ IN PCSTR pszArgs) PURE;
    STDMETHOD(GetHotkey)(THIS_ OUT WORD *pwHotkey) PURE;
    STDMETHOD(SetHotkey)(THIS_ IN WORD wHotkey) PURE;
    STDMETHOD(GetShowCmd)(THIS_ OUT INT *piShowCmd) PURE;
    STDMETHOD(SetShowCmd)(THIS_ IN INT iShowCmd) PURE;
    STDMETHOD(GetIconLocation)(THIS_ OUT PSTR pszIconPath, IN INT cch, OUT INT *piIcon) PURE;
    STDMETHOD(SetIconLocation)(THIS_ IN PCSTR pszIconPath, IN INT iIcon) PURE;
    STDMETHOD(SetRelativePath)(THIS_ IN PCSTR pszPathRel, IN DWORD dwReserved) PURE;
    STDMETHOD(Resolve)(THIS_ IN HWND hwnd, IN DWORD fFlags) PURE;
    STDMETHOD(SetPath)(THIS_ IN PCSTR pszFile) PURE;
} IShellLinkAVtbl;

struct IShellLinkA
{
    CONST struct IShellLinkAVtbl *lpVtbl;
};

HRESULT
VEAPI
SHGetFolderPathA(
    IN  HWND   hwndOwner,
    IN  INT    nFolder,
    IN  HANDLE hToken,
    IN  DWORD  dwFlags,
    OUT PSTR   pszPath
);

BOOL
VEAPI
SHGetSpecialFolderPathA(
    IN  HWND  hwndOwner,
    OUT PSTR  pszPath,
    IN  INT   csidl,
    IN  BOOL  fCreate
);

BOOL
VEAPI
ShIsShortcutFileA(
    IN PCSTR pszFileName
);

BOOL
VEAPI
ShLoadShortcutA(
    IN  PCSTR              pszVsPath,
    OUT PVEA_SHORTCUT_INFO pInfo
);

BOOL
VEAPI
ShSaveShortcutA(
    IN PCSTR                    pszVsPath,
    IN CONST VEA_SHORTCUT_INFO *pInfo
);

VOID
VEAPI
ShFreeShortcut(
    IN OUT PVEA_SHORTCUT_INFO pInfo
);

BOOL
VEAPI
ShellExecuteExA(
    IN OUT PSHELLEXECUTEINFOA pExecInfo
);

HINSTANCE
VEAPI
ShellExecuteA(
    IN HWND  hwnd,
    IN PCSTR lpOperation,
    IN PCSTR lpFile,
    IN PCSTR lpParameters,
    IN PCSTR lpDirectory,
    IN INT   nShowCmd
);

#ifdef __cplusplus
}
#endif