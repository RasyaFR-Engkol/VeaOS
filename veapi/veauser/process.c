/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : process.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : VEAPI Process Handling
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veapi.h>
#include <psdk/w32thread.h>

/* Revision History ------------------------------------------------------
 * DATE       : 21-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file process.c
 * --------------------------------------------------------------------- */

VOID
VEAPI
UserCleanupHandleObject(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE Type,
    IN PVOID           Object
)
{
    if (!Object)
    {
        return;
    }

    switch (Type)
    {
        case VEA_TYPE_CURSOR:
        case VEA_TYPE_ICON:
        {
            if (Type == VEA_TYPE_CURSOR &&
                gCurrentCursorHandle == (HCURSOR)hObj)
            {
                VeaUserSetCursor(gDefaultArrowCursor);
            }
            PCUR_OBJECT Cur = (PCUR_OBJECT)Object;
            Cur->Magic = 0;
            WND_POOL_FREE(Cur);
            break;
        }

        case VEA_TYPE_WINDOW:
            WndDereference((PWND_OBJECT)Object);
            break;

        case VEA_TYPE_MENU:
            MenupFreeObject((PMENU_OBJECT)Object);
            break;

        default:
            WND_POOL_FREE(Object);
            break;
    }
}

VEASTATUS
VEAPI
UserProcessCallout(
    IN PEPROCESS Process,
    IN BOOLEAN Create
)
{
    if (!Create && Process != NULL)
    {
        WndCleanupProcessWindows(Process);
        WndCleanupProcessClasses(Process);
        VpDestroyProcessHandles(Process);
    }
    // TODO

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
UserThreadCallout(
    IN PETHREAD Thread,
    IN VEAPI_THREAD_CALLOUT_TYPE Type
)
{
    if (!Thread)
    {
        return STATUS_INVALID_PARAMETER;
    }

    PKTHREAD KThread = (PKTHREAD)Thread;

    if (Type == VeapiThreadCalloutInitialize)
    {
        if (KThread->Win32Thread != NULL)
        {
            return STATUS_SUCCESS;
        }

        PTHREADINFO pti = (PTHREADINFO)UlAllocatePoolWithTag(
            NonPagedPool,
            sizeof(THREADINFO),
            TAG_VEAPI_THREAD
        );
        if (!pti)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        RtlZeroMemory(pti, sizeof(THREADINFO));
        pti->pEThread = Thread;
        pti->RefCount = 1;
        InitializeListHead(&pti->WindowListHead);

        /* Default: ikat ke GpActiveDesktop sampai thread memanggil SetThreadDesktop */
        if (GpActiveDesktop != NULL)
        {
            ObReferenceObject(GpActiveDesktop);
            pti->rpdesk = GpActiveDesktop;
        }

        KThread->Win32Thread = pti;
        return STATUS_SUCCESS;
    }
    else if (Type == VeapiThreadCalloutExit)
    {
        //
        // Destroy timer and thread queue
        //
        
        TimerCleanupThreadTimers(Thread);

        MsgDestroyThreadQueue(Thread);

        PTHREADINFO pti = (PTHREADINFO)KThread->Win32Thread;
        if (pti != NULL)
        {
            KThread->Win32Thread = NULL;

            if (pti->rpdesk != NULL)
            {
                ObDereferenceObject(pti->rpdesk);
                pti->rpdesk = NULL;
            }

            UlFreePoolWithTag(pti, TAG_VEAPI_THREAD);
        }

        return STATUS_SUCCESS;
    }

    return STATUS_INVALID_PARAMETER;
}

