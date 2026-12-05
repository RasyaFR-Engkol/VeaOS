#pragma once

//
// Registry Helper
//

VEASTATUS
VEAPI
Reg_OpenKey(
    IN  PCSTR       KeyPath,
    IN  ACCESS_MASK DesiredAccess,
    OUT PHANDLE     OutKeyHandle
);

VEASTATUS
VEAPI
Reg_CreateKey(
    IN  PCSTR       KeyPath,
    IN  ACCESS_MASK DesiredAccess,
    OUT PHANDLE     OutKeyHandle,
    OUT PULONG      Disposition OPTIONAL
);

VOID
VEAPI
Reg_CloseKey(
    IN HANDLE KeyHandle
);

VEASTATUS
VEAPI
Reg_QueryString(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PCHAR  OutBuffer,
    IN  ULONG  BufferSize
);

VEASTATUS
VEAPI
Reg_QueryDword(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PULONG OutValue
);

VEASTATUS
VEAPI
Reg_SetString(
    IN HANDLE  KeyHandle,
    IN PCSTR   ValueName,
    IN PCSTR   StringData,
    IN BOOLEAN FlushNow
);

VEASTATUS
VEAPI
Reg_SetDword(
    IN HANDLE  KeyHandle,
    IN PCSTR   ValueName,
    IN ULONG   ValueData,
    IN BOOLEAN FlushNow
);

VEASTATUS
VEAPI
Reg_DeleteValue(
    IN HANDLE KeyHandle,
    IN PCSTR  ValueName
);

/* EOF */