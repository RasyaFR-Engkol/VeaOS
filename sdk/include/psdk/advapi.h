#pragma once

#define HKEY_CLASSES_ROOT        ((HKEY)(ULONG_PTR)0x80000000)
#define HKEY_CURRENT_USER        ((HKEY)(ULONG_PTR)0x80000001)
#define HKEY_LOCAL_MACHINE       ((HKEY)(ULONG_PTR)0x80000002)
#define HKEY_USERS               ((HKEY)(ULONG_PTR)0x80000003)

#define IS_PREDEFINED_HKEY(h)    (((ULONG_PTR)(h) & 0xF0000000) == 0x80000000)

#ifndef DEFINE_HANDLE
    #define DEFINE_HANDLE(x) typedef struct x##__ { int unused; } *x
#endif

DEFINE_HANDLE(HKEY);
typedef HKEY *PHKEY;

LSTATUS
VEAPI
RegOpenKeyExA(
    IN     HKEY   hKey,
    IN     PCSTR lpSubKey,
    IN     DWORD  ulOptions,
    IN     REGSAM samDesired,
    OUT    HKEY  *phkResult
);

LSTATUS
VEAPI
RegCreateKeyExA(
    IN     HKEY                  hKey,
    IN     PCSTR                lpSubKey,
    IN     DWORD                 Reserved,
    IN     PSTR                 lpClass,
    IN     DWORD                 dwOptions,
    IN     REGSAM                samDesired,
    IN     PVOID                 lpSecurityAttributes,
    OUT    PHKEY                 phkResult,
    OUT    PDWORD               lpdwDisposition
);

LSTATUS
VEAPI
RegQueryValueExA(
    IN     HKEY    hKey,
    IN     PCSTR  lpValueName,
    IN     PDWORD lpReserved,
    OUT    PDWORD lpType,
    OUT    PBYTE  lpData,
    IN OUT PDWORD lpcbData
);

LSTATUS
VEAPI
RegSetValueExA(
    IN HKEY        hKey,
    IN PCSTR      lpValueName,
    IN DWORD       Reserved,
    IN DWORD       dwType,
    IN CONST BYTE *lpData,
    IN DWORD       cbData
);

LSTATUS
VEAPI
RegEnumKeyExA(
    IN     HKEY    hKey,
    IN     DWORD   dwIndex,
    OUT    PSTR   lpName,
    IN OUT PDWORD lpcchName,
    IN     PDWORD lpReserved,
    OUT    PSTR   lpClass,
    IN OUT PDWORD lpcchClass,
    OUT    PVOID   lpftLastWriteTime
);

LSTATUS
VEAPI
RegEnumValueA(
    IN     HKEY    hKey,
    IN     DWORD   dwIndex,
    OUT    PSTR   lpValueName,
    IN OUT PDWORD lpcchValueName,
    IN     PDWORD lpReserved,
    OUT    PDWORD lpType,
    OUT    PBYTE  lpData,
    IN OUT PDWORD lpcbData
);

LSTATUS
VEAPI
RegCloseKey(
    IN HKEY hKey
);

LSTATUS
VEAPI
RegFlushKey(
    IN HKEY hKey
);

BOOL
VEAPI
RevertToSelf(
    VOID
);

LSTATUS
VEAPI
RegLoadKeyA(
    IN HKEY  hKey,        /* Biasanya HKEY_USERS atau HKEY_LOCAL_MACHINE */
    IN PCSTR lpSubKey,    /* Nama mount point, misal "S-1-5-21-...-1000" */
    IN PCSTR lpFile       /* Path file hive, misal "D1P1:/Users/Rasya/VEAUSER.DAT" */
);

LSTATUS
VEAPI
RegUnLoadKeyA(
    IN HKEY  hKey,
    IN PCSTR lpSubKey
);

LSTATUS
VEAPI
RegOpenCurrentUser(
    IN  REGSAM samDesired,
    OUT PHKEY  phkResult
);

LSTATUS
VEAPI
RegDisablePredefinedCache(VOID);

/* EOF */