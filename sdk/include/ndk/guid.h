#pragma once

#include <procbind.h>
#include "rtl.h"

static FORCEINLINE
BOOLEAN
IsEqualGUID(
    IN const GUID *Guid1,
    IN const GUID *Guid2
    )
{
    // Kalau VeaOS punya RtlCompareMemory:
    return (RtlCompareMemory((PVOID)Guid1, (PVOID)Guid2, sizeof(GUID)) == sizeof(GUID));
}

#define IsEqualIID IsEqualGUID
#define IsEqualCLSID IsEqualIID