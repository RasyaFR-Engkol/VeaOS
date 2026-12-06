#pragma once

VEASTATUS
VEAPI
LdrLoadDll(
    IN PCSTR SearchPath OPTIONAL,
    IN PULONG DllCharacteristics OPTIONAL,
    IN PANSI_STRING DllName,
    OUT PVOID *BaseAddress
);

VEASTATUS
VEAPI
LdrGetDllHandle(
    IN PCSTR SearchPath OPTIONAL,
    IN PULONG DllCharacteristics OPTIONAL,
    IN PANSI_STRING DllName,
    OUT PVOID *DllHandle
);
