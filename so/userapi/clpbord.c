/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : clpbord.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Clipboard
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi_priv.h>
#include <userapi.h>
#include <kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 14-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file clpbord.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

static HGLOBAL g_CachedGetDataMem = NULL;

/* PRIVATE ****************************************************************/

static VOID
ClpReleaseCachedGetMem(
    VOID
)
{
    if (g_CachedGetDataMem != NULL)
    {
        GlobalFree(g_CachedGetDataMem);
        g_CachedGetDataMem = NULL;
    }
}

/* PUBLIC *****************************************************************/

BOOL
WINAPI
OpenClipboard(
    IN HWND hWndNewOwner
)
{
    return VeaUserOpenClipboard(hWndNewOwner) ? TRUE : FALSE;
}

BOOL
WINAPI
CloseClipboard(
    VOID
)
{
    BOOL Ok = VeaUserCloseClipboard() ? TRUE : FALSE;
    if (Ok)
    {
        ClpReleaseCachedGetMem();
    }
    return Ok;
}

BOOL
WINAPI
EmptyClipboard(
    VOID
)
{
    ClpReleaseCachedGetMem();
    return VeaUserEmptyClipboard() ? TRUE : FALSE;
}

HANDLE
WINAPI
SetClipboardData(
    IN UINT   uFormat,
    IN HANDLE hMem
)
{
    if (uFormat == 0 || hMem == NULL)
    {
        return NULL;
    }

    SIZE_T Size = GlobalSize((HGLOBAL)hMem);
    BOOL IsGlobalMem = (Size > 0);

    if (!IsGlobalMem)
    {
        /* Toleransi jika caller langsung mengoper C-string mentah untuk CF_TEXT / CF_OEMTEXT */
        if (uFormat == CF_TEXT || uFormat == CF_OEMTEXT)
        {
            Size = RtlRawStringLength((PCSTR)hMem) + 1;
        }
        else
        {
            return NULL;
        }
    }

    if (!VeaUserSetClipboardData(uFormat, (PVOID)hMem, Size))
    {
        return NULL;
    }

    /* Sesuai kontrak Win32, ownership hMem pindah ke sistem saat sukses */
    if (IsGlobalMem)
    {
        GlobalFree((HGLOBAL)hMem);
    }

    return hMem;
}

HANDLE
WINAPI
GetClipboardData(
    IN UINT uFormat
)
{
    SIZE_T Needed = 0;
    if (!VeaUserGetClipboardData(uFormat, NULL, 0, &Needed) || Needed == 0)
    {
        return NULL;
    }

    ClpReleaseCachedGetMem();

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, Needed);
    if (!hMem)
    {
        return NULL;
    }

    if (!VeaUserGetClipboardData(uFormat, (PVOID)hMem, Needed, &Needed))
    {
        GlobalFree(hMem);
        return NULL;
    }

    g_CachedGetDataMem = hMem;
    return (HANDLE)hMem;
}

BOOL
WINAPI
IsClipboardFormatAvailable(
    IN UINT uFormat
)
{
    return VeaUserIsClipboardFormatAvailable(uFormat) ? TRUE : FALSE;
}