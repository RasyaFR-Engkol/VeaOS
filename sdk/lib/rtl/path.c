/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : path.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Path Translator
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <rtl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file path.c
 * --------------------------------------------------------------------- */

#define VEA_MAX_NORMALIZED_PATH 255

//#ifdef BUILD_USER

static BOOLEAN
RtlpMatchPrefixCaseInsensitive(
    IN PCSTR Str,
    IN PCSTR Prefix4
)
{
    ULONG i;
    for (i = 0; i < 4; i++)
    {
        CHAR c1 = Str[i];
        CHAR c2 = Prefix4[i];
        if (c1 == '\0') return FALSE;
        if (c1 >= 'A' && c1 <= 'Z') c1 = (CHAR)(c1 + ('a' - 'A'));
        if (c2 >= 'A' && c2 <= 'Z') c2 = (CHAR)(c2 + ('a' - 'A'));
        if (c1 != c2) return FALSE;
    }
    return TRUE;
}

VEASTATUS
VEAPI
RtlNormalizePath(
    IN PCHAR PointerPath,
    OUT PCHAR NewPath
)
{
    //
    // VeaOS Conversion Path:
    // 1. obj:
    //    redirect to object directory. need higher permission
    // 
    //    example usage:
    //    a. obj:/Device/PrimitiveDevice
    //    b. obj:/Types/Event
    // 
    // 2. dev:
    //    redirect to /Device/
    // 
    //    example usage:
    //    a. dev:PrimitiveDevice
    //    b. dev:BeepSerial
    //
    // 3. %SYSTEMROOT%:
    //    redirect to /SystemRoot/
    // 

    PCSTR Src;
    ULONG DstIdx = 0;
    ULONG i;

    if (!PointerPath || !NewPath || PointerPath[0] == '\0')
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* 1. obj: -> redirect ke root Object Directory '/' */
    if (RtlpMatchPrefixCaseInsensitive(PointerPath, "obj:"))
    {
        Src = PointerPath + 4;
        if (*Src == '\0')
        {
            return STATUS_OBJECT_NAME_INVALID;
        }

        /* Pastikan selalu diawali '/' tunggal */
        if (*Src != '/' && *Src != '\\')
        {
            NewPath[DstIdx++] = '/';
        }

        for (i = 0; Src[i] != '\0'; i++)
        {
            if (DstIdx >= VEA_MAX_NORMALIZED_PATH - 1)
            {
                return STATUS_NAME_TOO_LONG;
            }
            NewPath[DstIdx++] = (Src[i] == '\\') ? '/' : Src[i];
        }
        NewPath[DstIdx] = '\0';
        return STATUS_SUCCESS;
    }

    /* 2. dev: -> redirect ke '/Device/' */
    if (RtlpMatchPrefixCaseInsensitive(PointerPath, "dev:"))
    {
        const CHAR DevRoot[] = "/Device/";
        Src = PointerPath + 4;

        /* Skip leading slash jika user menulis "dev:/KStream0" */
        while (*Src == '/' || *Src == '\\')
        {
            Src++;
        }

        if (*Src == '\0')
        {
            return STATUS_OBJECT_NAME_INVALID;
        }

        for (i = 0; DevRoot[i] != '\0'; i++)
        {
            NewPath[DstIdx++] = DevRoot[i];
        }

        for (i = 0; Src[i] != '\0'; i++)
        {
            if (DstIdx >= VEA_MAX_NORMALIZED_PATH - 1)
            {
                return STATUS_NAME_TOO_LONG;
            }
            NewPath[DstIdx++] = (Src[i] == '\\') ? '/' : Src[i];
        }
        NewPath[DstIdx] = '\0';
        return STATUS_SUCCESS;
    }

    if (RtlpMatchPrefixCaseInsensitive(PointerPath, "%SYSTEMROOT%"))
    {
        const CHAR SysRoot[] = "/SystemRoot/";
        Src = PointerPath + 12;

        if (*Src != '\0' && *Src != '/' && *Src != '\\')
        {
            return STATUS_OBJECT_NAME_INVALID;
        }

        while (*Src == '/' || *Src == '\\')
        {
            Src++;
        }

        for (i = 0; SysRoot[i] != '\0'; i++)
        {
            if (DstIdx >= VEA_MAX_NORMALIZED_PATH - 1)
            {
                return STATUS_NAME_TOO_LONG;
            }
            NewPath[DstIdx++] = SysRoot[i];
        }

        for (i = 0; Src[i] != '\0'; i++)
        {
            if (DstIdx >= VEA_MAX_NORMALIZED_PATH - 1)
            {
                return STATUS_NAME_TOO_LONG;
            }
            NewPath[DstIdx++] = (Src[i] == '\\') ? '/' : Src[i];
        }
        NewPath[DstIdx] = '\0';
        return STATUS_SUCCESS;
    }

    /* 3. Passthrough untuk volume path (D1P1:/...) atau path absolut (/Device/...) */
    for (i = 0; PointerPath[i] != '\0'; i++)
    {
        if (DstIdx >= VEA_MAX_NORMALIZED_PATH - 1)
        {
            return STATUS_NAME_TOO_LONG;
        }
        NewPath[DstIdx++] = (PointerPath[i] == '\\') ? '/' : PointerPath[i];
    }
    NewPath[DstIdx] = '\0';

    return STATUS_SUCCESS;
}

// #endif

/* EOF */