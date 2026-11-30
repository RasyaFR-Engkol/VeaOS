#pragma once

VEASTATUS
VEAPI
LdrLoadDll(
    IN PCSTR SearchPath OPTIONAL,
    IN PULONG DllCharacteristics OPTIONAL,
    IN PANSI_STRING DllName,
    OUT PVOID *BaseAddress
);