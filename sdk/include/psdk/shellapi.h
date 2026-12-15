#pragma once

#ifdef __cplusplus
extern "C" {
#endif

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

#ifdef __cplusplus
}
#endif