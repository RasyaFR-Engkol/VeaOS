/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : handle.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Handling Serial command task
 ----- Effective since 09-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 12-09-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file handle.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static BOOLEAN
KdpCommandEquals(
    IN PCHAR String,
    IN PCHAR Command
)
{
    ULONG CommandLength;
    ULONG InputLength = 0;
    ULONG TailIndex;

    if (!String || !Command)
    {
        return FALSE;
    }

    CommandLength = (ULONG)RtlRawStringLength(Command);

    /* Hitung panjang token pertama */
    while (String[InputLength] != '\0' &&
           String[InputLength] != ' ' &&
           String[InputLength] != '\t')
    {
        InputLength++;
    }

    if (InputLength != CommandLength)
    {
        return FALSE;
    }

    /* Abaikan spasi/tab di akhir, tapi tolak kalau masih ada argumen lain */
    TailIndex = InputLength;
    while (String[TailIndex] == ' ' || String[TailIndex] == '\t')
    {
        TailIndex++;
    }

    if (String[TailIndex] != '\0')
    {
        return FALSE;
    }

    return (RtlRawStringCompareN(String, Command, CommandLength) == 0);
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
KdpDumpRegisters(PKTRAP_FRAME Frame)
{
    if (!Frame)
    {
        KdPrintf("[KDP] Register frame not available.\n");
        return;
    }

    KdPrintf("\n=== CPU REGISTER STATE ===\n");
    // Format 64-bit (sesuaikan tipe data di PKREGISTER_FRAME VeaOS)
    KdPrintf(" EAX: 0x%X  EBX: 0x%X\n", Frame->Eax, Frame->Ebx);
    KdPrintf(" ECX: 0x%X  EDX: 0x%X\n", Frame->Ecx, Frame->Edx);
    KdPrintf(" ESI: 0x%X  EDI: 0x%X\n", Frame->Esi, Frame->Edi);
    KdPrintf(" EBP: 0x%X  ESP: 0x%X\n", Frame->Ebp, Frame->HardwareEsp);
    KdPrintf(" EIP: 0x%X  EFLAGS: 0x%08X\n", Frame->Eip, Frame->EFlags);
    KdPrintf(" CS : 0x%04X  SS: 0x%04X  DS: 0x%04X  ES: 0x%04X\n", 
             Frame->SegCs, Frame->HardwareSegSs, Frame->SegDs, Frame->SegEs);
    KdPrintf("==========================\n\n");
}

BOOLEAN
VEAPI
KdpProcessInput(
    PCHAR String,
    PKTRAP_FRAME Frame
)
{
    /* Continue */
    if (KdpCommandEquals(String, "ok") ||
    KdpCommandEquals(String, "c"))
    {
        if (KdpLastStatus == DEBUG_BREAK_BUG_CHECK)
        {
            KdPrintf("Debugger error: Can't proceed after bug check.\n");
            return FALSE;
        }

        return TRUE;
    }

    /* Regs */
    if (KdpCommandEquals(String, "regs"))
    {
        KdpDumpRegisters(Frame);
        return FALSE;
    }

    /* Helpme */
    if (KdpCommandEquals(String, "helpme"))
    {
        KdPrintf("\nVeaKDProtocol Commands:\n");
        KdPrintf("  ok / c   - Resume execution\n");
        KdPrintf("  regs     - Dump CPU registers state\n");
        KdPrintf("  helpme   - Show this help message\n");
        KdPrintf("  reboot   - Cold reboot this machine\n");
        KdPrintf("  dump     - Dumping usage help\n");
        return FALSE;
    }

    /* Reboot (TODO: Put this at debugging power utility)*/
    if (KdpCommandEquals(String, "reboot"))
    {
        /* TODO: We should call HctPowerRoutine. Maybe we could back via ACPI? */
        outb(0x64, 0xFE);

        return FALSE;
    }

    /* Dump */
    if (KdpCommandEquals(String, "dump"))
    {
        KdPrintf("DumpInfo: \n");
        KdPrintf("Use dump to dump some info about Kernel Subsystem\n");
        KdPrintf("e.g \"Pt dump process\" or \"Ob dump lifecycle\"\n");
         
        return FALSE;
    }

    /* Lets put the rest to subsystem dumping */
    if (!KdpSubsystemDump(String))
    {
        goto done;
    }
    else
    {
        return FALSE;
    }
    
done:
    KdPrintf("VeaKDProtocol: Unknown command '%s'. Type 'helpme' for help.\n", String);
    return FALSE;
}

VOID
VEAPI
KdpMailboxDelayMessage(PCHAR String)
{
    ULONG StringLength;
    ULONG MustInsert;

    /* Make sure it isn't full */
    if (KdpPendingMessageIndex >= 256)
    {
        /* Its full. return */
        return;
    }

    /* Count on string length */
    StringLength = RtlRawStringLength(String);
    if (StringLength == 0)
    {
        return;
    }

    /* String is valid. Mark it */
    KdpTheresPendingMesssage = TRUE;

    /* Maybe can overflow index? */
    if (StringLength + KdpPendingMessageIndex > 250)
    {
        /* count how much we cap to insert */
        MustInsert = MAXIMUM_PENDING_MESSAGE_DEBUGGER - KdpPendingMessageIndex;
    }
    else
    {
        /* Insert all */
        MustInsert = StringLength;
    }
    
    /* Insert all char */
    RtlCopyMemory(KdpPendingMessage, String, MustInsert);
    KdpPendingMessageIndex += MustInsert;

    /* End It */
    KdpPendingMessage[KdpPendingMessageIndex] = '\0';
}

VOID
VEAPI
KdpAssertFailedDebug(
   const PCHAR Expression,
   const PCHAR File, 
   const PCHAR Function, 
   ULONG Line
)
{
   CHAR StackString[KDP_MAXIMUM];

   /* We can't use Memory after assertation because we can't trust it again */
   RtlZeroMemory(StackString, 256);

   /* RtlString */
   RtlStringCbPrintfA(
      StackString,
      KDP_MAXIMUM,
      " ** ASSERTATION FAILED ** \n"
              " EXPRESSION: %s \n\n"
              " ASSERTATION FAILED AT \n"
              " FILE: %s \n"
              " FUNCTION: %s \n"
              " LINE: %d \n\n"
              " There is a risk of system failing if you continue. You're here because"
              " of some reason.\n\n",
   Expression, File, Function, Line);

   /* Pass it to mailbox */
   KdpMailboxDelayMessage(StackString);

   /* TRIGGER IT NOW */
   __asm__ __volatile__ ("int $3");
}

VOID
KdpDebugMailboxPrint(
   PCHAR String,
   ...
)
{
    va_list args;
    va_start(args, String);

    CHAR StackString[KDP_MAXIMUM];

    /* We can't use Memory after assertation because we can't trust it again */
    RtlZeroMemory(StackString, 256);

    /* RtlString */
    RtlStringCbPrintfAImpl(
        StackString,
        KDP_MAXIMUM,
        String,
        args
    );

    va_end(args);

   /* Pass it to mailbox */
    KdpMailboxDelayMessage(StackString);

    /* TRIGGER IT NOW */
    __asm__ __volatile__ ("int $3");
}

VEASTATUS
VEAPI
VeaKdPrint(
    IN PCHAR Message
)
{
    CHAR SafeBuffer[512];
    SIZE_T i;

    if (!Message)
    {
        return STATUS_INVALID_PARAMETER;
    }

    _VEA_TRY
    {
        if ((ULONG_PTR)Message >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return STATUS_ACCESS_VIOLATION;
        }

        for (i = 0; i < sizeof(SafeBuffer) - 1; i++)
        {
            CHAR ch = Message[i];
            SafeBuffer[i] = ch;
            if (ch == '\0')
            {
                break;
            }
        }
        SafeBuffer[sizeof(SafeBuffer) - 1] = '\0';
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        _VEA_YIELD(return STATUS_ACCESS_VIOLATION);
    }
    _VEA_END

    KdPrintf("%s", SafeBuffer);
    return STATUS_SUCCESS;
}

/* EOF */