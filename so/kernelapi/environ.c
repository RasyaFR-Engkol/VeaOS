/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : environ.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Environment API
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <kernelapi_priv.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 14-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file environ.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
PCHAR
BaseGetCurrentEnvBlock(VOID)
{
    PPEB Peb = NtCurrentPeb();
    if (Peb && Peb->ProcessParameters)
    {
        return (PCHAR)Peb->ProcessParameters->Environment;
    }
    return NULL;
}

/* PUBLIC *****************************************************************/

DWORD
VEAPI
GetEnvironmentVariableA(
    IN  PCSTR lpName,
    OUT PCHAR lpBuffer,
    IN  DWORD nSize
)
{
    if (!lpName || lpName[0] == '\0')
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }

    PCHAR EnvBlock = BaseGetCurrentEnvBlock();
    PCHAR Val = BaseGetEnvValue(EnvBlock, (PCHAR)lpName);
    if (!Val)
    {
        /* Pakai ERROR_ENVVAR_NOT_FOUND (203) jika sudah ada di header, atau ERROR_FILE_NOT_FOUND */
        SetLastError(ERROR_FILE_NOT_FOUND);
        return 0;
    }

    ULONG ValLen = RtlRawStringLength(Val);

    /* Kontrak Win32: jika buffer kurang/NULL, kembalikan ukuran yang dibutuhkan (+1 null) */
    if (!lpBuffer || nSize < (ValLen + 1))
    {
        return ValLen + 1;
    }

    RtlCopyRawStringN(lpBuffer, Val, ValLen);
    lpBuffer[ValLen] = '\0';

    /* Jika muat, kembalikan panjang karakter TANPA null-terminator */
    return ValLen;
}

DWORD
VEAPI
ExpandEnvironmentStringsA(
    IN  PCSTR lpSrc,
    OUT PCHAR lpDst,
    IN  DWORD nSize
)
{
    if (!lpSrc)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }

    PCHAR EnvBlock = BaseGetCurrentEnvBlock();
    ULONG Required = 0;
    ULONG OutPos = 0;
    PCSTR p = lpSrc;

    while (*p != '\0')
    {
        if (*p == '%')
        {
            PCSTR End = p + 1;
            while (*End != '\0' && *End != '%')
            {
                End++;
            }

            ULONG NameLen = (ULONG)(End - (p + 1));
            if (*End == '%' && NameLen > 0 && NameLen < 128)
            {
                CHAR VarName[128];
                RtlCopyRawStringN(VarName, p + 1, NameLen);
                VarName[NameLen] = '\0';

                PCHAR Val = BaseGetEnvValue(EnvBlock, VarName);
                if (Val != NULL)
                {
                    for (ULONG i = 0; Val[i] != '\0'; i++)
                    {
                        if (lpDst && (OutPos + 1) < nSize)
                        {
                            lpDst[OutPos++] = Val[i];
                        }
                        Required++;
                    }
                    p = End + 1;
                    continue;
                }
            }
        }

        if (lpDst && (OutPos + 1) < nSize)
        {
            lpDst[OutPos++] = *p;
        }
        Required++;
        p++;
    }

    if (lpDst && nSize > 0)
    {
        lpDst[OutPos] = '\0';
    }

    /* Kontrak Win32: return total karakter TERMASUK null-terminator */
    return Required + 1;
}

PCHAR
VEAPI
GetEnvironmentStringsA(VOID)
{
    return BaseGetCurrentEnvBlock();
}

BOOL
VEAPI
FreeEnvironmentStringsA(
    IN PCHAR penv
)
{
    UNREFERENCED_PARAMETER(penv);
    return TRUE;
}

/* EOF */