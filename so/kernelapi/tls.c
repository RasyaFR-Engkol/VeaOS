/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : tls.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : TLS Implementation
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <kernelapi_priv.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 15-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file tls.c
 * --------------------------------------------------------------------- */

DWORD
WINAPI
TlsAlloc(VOID)
{
    PPEB Peb = NtCurrentPeb();
    PTEB Teb = NtCurrentTeb();
    if (!Peb || !Teb)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return TLS_OUT_OF_INDEXES;
    }

    for (ULONG WordIdx = 0; WordIdx < 2; WordIdx++)
    {
        for (ULONG BitIdx = 0; BitIdx < 32; BitIdx++)
        {
            ULONG Mask = (1UL << BitIdx);
            ULONG OldVal = Peb->TlsBitmapBits[WordIdx];

            if ((OldVal & Mask) == 0)
            {
                /* Klaim bit secara atomik */
                if (_InterlockedCompareExchange(
                        (PLONG)&Peb->TlsBitmapBits[WordIdx],
                        (LONG)(OldVal | Mask),
                        (LONG)OldVal) == (LONG)OldVal)
                {
                    ULONG Slot = (WordIdx * 32) + BitIdx;
                    Teb->TlsSlots[Slot] = NULL;
                    return Slot;
                }
            }
        }
    }

    SetLastError(ERROR_NO_MORE_ITEMS);
    return TLS_OUT_OF_INDEXES;
}

PVOID
WINAPI
TlsGetValue(
    IN DWORD dwTlsIndex
)
{
    PTEB Teb = NtCurrentTeb();
    if (!Teb || dwTlsIndex >= TLS_MINIMUM_AVAILABLE)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    /* Sesuai kontrak Win32: TlsGetValue yang sukses WAJIB reset LastError ke 0 */
    SetLastError(ERROR_SUCCESS);
    return Teb->TlsSlots[dwTlsIndex];
}

BOOL
WINAPI
TlsSetValue(
    IN DWORD dwTlsIndex,
    IN PVOID lpTlsValue
)
{
    PTEB Teb = NtCurrentTeb();
    if (!Teb || dwTlsIndex >= TLS_MINIMUM_AVAILABLE)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Teb->TlsSlots[dwTlsIndex] = lpTlsValue;
    return TRUE;
}

BOOL
WINAPI
TlsFree(
    IN DWORD dwTlsIndex
)
{
    PPEB Peb = NtCurrentPeb();
    PTEB Teb = NtCurrentTeb();
    if (!Peb || !Teb || dwTlsIndex >= TLS_MINIMUM_AVAILABLE)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    ULONG WordIdx = dwTlsIndex / 32;
    ULONG BitIdx  = dwTlsIndex % 32;
    ULONG Mask    = (1UL << BitIdx);

    Teb->TlsSlots[dwTlsIndex] = NULL;

    /* Kosongkan bit di PEB secara atomik */
    for (;;)
    {
        ULONG OldVal = Peb->TlsBitmapBits[WordIdx];
        if ((OldVal & Mask) == 0)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        if (_InterlockedCompareExchange(
                (PLONG)&Peb->TlsBitmapBits[WordIdx],
                (LONG)(OldVal & ~Mask),
                (LONG)OldVal) == (LONG)OldVal)
        {
            return TRUE;
        }
    }
}
 
/* EOF */