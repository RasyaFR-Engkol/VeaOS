/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : menu.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : HMENU
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 11-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file menu.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

/* PRIVATE ****************************************************************/

static
PMENU_OBJECT
MenupLookup(
    IN HMENU   hMenu,
    IN BOOLEAN EnforceOwner
)
{
    PMENU_OBJECT Menu = (PMENU_OBJECT)VpLookupHandle(hMenu, VEA_TYPE_MENU, EnforceOwner);
    if (!Menu || Menu->Magic != MENU_MAGIC)
    {
        return NULL;
    }
    return Menu;
}

static
BOOLEAN
MenupEnsureCapacity(
    IN PMENU_OBJECT Menu,
    IN ULONG        NeededCount
)
{
    if (NeededCount <= Menu->ItemCapacity)
    {
        return TRUE;
    }

    if (NeededCount > MENU_MAX_ITEMS)
    {
        return FALSE;
    }

    ULONG NewCap = (Menu->ItemCapacity == 0) ? MENU_INITIAL_CAP : (Menu->ItemCapacity * 2);
    while (NewCap < NeededCount)
    {
        NewCap *= 2;
    }
    if (NewCap > MENU_MAX_ITEMS)
    {
        NewCap = MENU_MAX_ITEMS;
    }

    SIZE_T NewBytes = sizeof(MENU_ITEM) * NewCap;
    PMENU_ITEM NewItems = (PMENU_ITEM)WND_POOL_ALLOC(NewBytes);
    if (!NewItems)
    {
        return FALSE;
    }

    RtlZeroMemory(NewItems, NewBytes);

    if (Menu->Items && Menu->ItemCount > 0)
    {
        RtlCopyMemory(NewItems, Menu->Items, sizeof(MENU_ITEM) * Menu->ItemCount);
        WND_POOL_FREE(Menu->Items);
    }

    Menu->Items        = NewItems;
    Menu->ItemCapacity = NewCap;
    return TRUE;
}

static
PSTR
MenupDuplicateUserText(
    IN  PCSTR  UserText,
    OUT PULONG OutLen
)
{
    if (!UserText)
    {
        if (OutLen) *OutLen = 0;
        return NULL;
    }

    ULONG Len = 0;
    while (Len < (MENU_MAX_TEXT_LEN - 1) && UserText[Len] != '\0')
    {
        Len++;
    }

    PSTR Copy = (PSTR)WND_POOL_ALLOC(Len + 1);
    if (!Copy)
    {
        if (OutLen) *OutLen = 0;
        return NULL;
    }

    if (Len > 0)
    {
        RtlCopyMemory(Copy, UserText, Len);
    }
    Copy[Len] = '\0';

    if (OutLen) *OutLen = Len;
    return Copy;
}

VOID
VEAPI
MenupFreeObject(
    IN PMENU_OBJECT Menu
)
{
    if (!Menu)
    {
        return;
    }

    if (Menu->Items)
    {
        for (ULONG i = 0; i < Menu->ItemCount; i++)
        {
            if (Menu->Items[i].Text)
            {
                WND_POOL_FREE(Menu->Items[i].Text);
                Menu->Items[i].Text = NULL;
            }
            if ((Menu->Items[i].Flags & MF_POPUP) && Menu->Items[i].hSubMenu)
            {
                VeaUserDestroyMenu(Menu->Items[i].hSubMenu);
            }
        }
        WND_POOL_FREE(Menu->Items);
        Menu->Items = NULL;
    }

    Menu->Magic = 0;
    WND_POOL_FREE(Menu);
}

/* PUBLIC *****************************************************************/

HMENU
VEAPI
VeaUserCreateMenu(
    IN BOOLEAN IsPopup
)
{
    PMENU_OBJECT Menu = (PMENU_OBJECT)WND_POOL_ALLOC(sizeof(MENU_OBJECT));
    if (!Menu)
    {
        return NULL;
    }

    RtlZeroMemory(Menu, sizeof(MENU_OBJECT));
    Menu->Magic         = MENU_MAGIC;
    Menu->OwnerProcess  = (PEPROCESS)PtGetCurrentProcess();
    Menu->IsPopup       = IsPopup;
    Menu->SelectedIndex = -1;

    HMENU hMenu = (HMENU)VpCreateHandle(Menu, VEA_TYPE_MENU, 0);
    if (!hMenu)
    {
        WND_POOL_FREE(Menu);
        return NULL;
    }

    Menu->hMenu = hMenu;
    return hMenu;
}

BOOLEAN
VEAPI
VeaUserDestroyMenu(
    IN HMENU hMenu
)
{
    PMENU_OBJECT Menu = MenupLookup(hMenu, TRUE);
    if (!Menu)
    {
        return FALSE;
    }

    /* Cabut handle dulu agar tidak bisa di-lookup lagi (anti-UAF), baru free objeknya */
    if (!VpDestroyHandle(hMenu, VEA_TYPE_MENU, TRUE))
    {
        return FALSE;
    }

    MenupFreeObject(Menu);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserInsertMenuItemA(
    IN HMENU    hMenu,
    IN ULONG    Position,
    IN BOOLEAN  ByPosition,
    IN ULONG    Flags,
    IN UINT_PTR IdOrSubMenu,
    IN PCSTR    Text,
    IN HICON    hIcon
)
{
    PMENU_OBJECT Menu = MenupLookup(hMenu, TRUE);
    if (!Menu)
    {
        return FALSE;
    }

    ULONG InsertIdx = Menu->ItemCount;

    if (Position != (ULONG)-1)
    {
        if (ByPosition)
        {
            if (Position < Menu->ItemCount)
            {
                InsertIdx = Position;
            }
        }
        else
        {
            for (ULONG i = 0; i < Menu->ItemCount; i++)
            {
                if (Menu->Items[i].Id == Position)
                {
                    InsertIdx = i;
                    break;
                }
            }
        }
    }

    if (!MenupEnsureCapacity(Menu, Menu->ItemCount + 1))
    {
        return FALSE;
    }

    /* Geser item ke kanan kalau menyisipkan di tengah */
    for (ULONG i = Menu->ItemCount; i > InsertIdx; i--)
    {
        Menu->Items[i] = Menu->Items[i - 1];
    }

    PMENU_ITEM Item = &Menu->Items[InsertIdx];
    RtlZeroMemory(Item, sizeof(MENU_ITEM));

    Item->Flags = Flags;
    Item->Id    = IdOrSubMenu;
    Item->hIcon = hIcon;

    if (Flags & MF_POPUP)
    {
        Item->hSubMenu = (HMENU)IdOrSubMenu;
    }

    if (!(Flags & MF_SEPARATOR) && Text != NULL)
    {
        Item->Text = MenupDuplicateUserText(Text, &Item->TextLen);
        if (!Item->Text)
        {
            /* Rollback geseran jika gagal alokasi teks */
            for (ULONG i = InsertIdx; i + 1 < Menu->ItemCount; i++)
            {
                Menu->Items[i] = Menu->Items[i + 1];
            }
            return FALSE;
        }
    }

    Menu->ItemCount++;
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserModifyMenuFlags(
    IN HMENU   hMenu,
    IN UINT    ItemIdOrPos,
    IN BOOLEAN ByPosition,
    IN ULONG   ClearMask,
    IN ULONG   SetMask
)
{
    PMENU_OBJECT Menu = MenupLookup(hMenu, TRUE);
    if (!Menu)
    {
        return FALSE;
    }

    PMENU_ITEM Target = NULL;
    if (ByPosition)
    {
        if (ItemIdOrPos < Menu->ItemCount)
        {
            Target = &Menu->Items[ItemIdOrPos];
        }
    }
    else
    {
        for (ULONG i = 0; i < Menu->ItemCount; i++)
        {
            if (Menu->Items[i].Id == ItemIdOrPos)
            {
                Target = &Menu->Items[i];
                break;
            }
        }
    }

    if (!Target)
    {
        return FALSE;
    }

    Target->Flags = (Target->Flags & ~ClearMask) | SetMask;
    return TRUE;
}

ULONG
VEAPI
VeaUserGetMenuItemCount(
    IN HMENU hMenu
)
{
    PMENU_OBJECT Menu = MenupLookup(hMenu, FALSE);
    if (!Menu)
    {
        return (ULONG)-1;
    }
    return Menu->ItemCount;
}

BOOLEAN
VEAPI
VeaUserGetMenuItemData(
    IN     HMENU      hMenu,
    IN     ULONG      Index,
    IN OUT PMENU_ITEM OutItem
)
{
    if (!OutItem)
    {
        return FALSE;
    }

    PMENU_OBJECT Menu = MenupLookup(hMenu, FALSE);
    if (!Menu || Index >= Menu->ItemCount)
    {
        return FALSE;
    }

    /* Simpan pointer buffer user-space & kapasitasnya sebelum OutItem ditimpa */
    PSTR  UserTextBuf = OutItem->Text;
    ULONG UserBufCap  = OutItem->TextLen;

    PMENU_ITEM Src = &Menu->Items[Index];
    *OutItem = *Src;

    /* Kembalikan pointer Text ke buffer user-space (jangan bocorkan pointer kernel!) */
    OutItem->Text = UserTextBuf;

    if (UserTextBuf && UserBufCap > 0)
    {
        if (Src->Text && Src->TextLen > 0)
        {
            ULONG CopyLen = (Src->TextLen < UserBufCap - 1) ? Src->TextLen : (UserBufCap - 1);
            RtlCopyMemory(UserTextBuf, Src->Text, CopyLen);
            UserTextBuf[CopyLen] = '\0';
            OutItem->TextLen = CopyLen;
        }
        else
        {
            UserTextBuf[0] = '\0';
            OutItem->TextLen = 0;
        }
    }
    else
    {
        OutItem->TextLen = 0;
    }

    return TRUE;
}

BOOLEAN
VEAPI
VeaUserSetMenu(
    IN HWND  hWnd,
    IN HMENU hMenu
)
{
    PWND_OBJECT Wnd = (PWND_OBJECT)VpLookupHandle(hWnd, VEA_TYPE_WINDOW, TRUE);
    if (!Wnd)
    {
        return FALSE;
    }

    /* WS_CHILD memakai field hMenu sebagai Control ID, bukan HMENU bar */
    if (Wnd->Style & WS_CHILD)
    {
        return FALSE;
    }

    if (hMenu != NULL)
    {
        PMENU_OBJECT Menu = MenupLookup(hMenu, TRUE);
        if (!Menu || Menu->IsPopup)
        {
            return FALSE;
        }
        Menu->hWndOwner = hWnd;
    }

    Wnd->hMenu      = hMenu;
    Wnd->NeedsPaint = TRUE;
    return TRUE;
}

/* EOF */