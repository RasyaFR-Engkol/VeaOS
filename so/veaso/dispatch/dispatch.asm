[BITS 32]

GLOBAL LdrInitializeThunk
GLOBAL KsiUserApcDispatcher
GLOBAL KsiUserExceptionDispatcher
GLOBAL KsiUserCallbackDispatcher
GLOBAL KsiRaiseUserExceptionDispatcher
EXTERN LdrpInit
EXTERN VzContinue
EXTERN VzCallbackReturn
EXTERN VeaCallbackWndProc

SECTION .code

LdrInitializeThunk:
    XOR ebp, ebp
    JMP LdrpInit

ALIGN 16
KsiUserApcDispatcher:
    CLD
    POP eax                     ; Ambil NormalRoutine dari [NewEsp + 0]
                                ; Sekarang [esp+0]=NormalContext, [esp+4]=SysArg1, [esp+8]=SysArg2
    CALL eax                    ; Panggil NormalRoutine(NormalContext, SysArg1, SysArg2)

    ; Jika NormalRoutine adalah User APC biasa yang return (bukan LdrInitializeThunk),
    ; konvensi VEAPI (__stdcall) sudah membersihkan 3 argumen (12 byte), sehingga ESP
    ; kini menunjuk tepat ke UserTrapFrame (NewEsp + 16).
    MOV ecx, esp                ; ECX = &UserTrapFrame
    PUSH DWORD 1                ; TestAlert = TRUE
    PUSH ecx                    ; ContextFrame = &UserTrapFrame
    CALL VzContinue

    ; Fallback pengaman jika VzContinue gagal
    INT 3

KsiUserExceptionDispatcher:
    XOR eax, eax
    RET

KsiUserCallbackDispatcher:
    ; [esp + 0]  = Fake return address (0)
    ; [esp + 4]  = RoutineIndex (0 = USER_CALLBACK_WNDPROC)
    ; [esp + 8]  = InputBuffer (PWNDPROC_CALLBACK_ARGS)
    ; [esp + 12] = InputLength
    mov eax, [esp + 4]
    test eax, eax
    jnz .unsupported

    mov ecx, [esp + 8]          ; ecx = InputBuffer (Args)
    mov edx, [esp + 12]         ; edx = InputLength
    push edx                    ; Arg 2: InputLength
    push ecx                    ; Arg 1: Args
    call VeaCallbackWndProc     ; __stdcall (ret 0x8 membersihkan stack)

    push dword 0                ; CallbackStatus = STATUS_SUCCESS
    push dword 4                ; ResultLength = 4
    push eax                    ; Result = LRESULT
    call VzCallbackReturn

.unsupported:
    push dword 0xC0000002       ; STATUS_NOT_IMPLEMENTED
    push dword 0
    push dword 0
    call VzCallbackReturn

KsiRaiseUserExceptionDispatcher:
    XOR eax, eax
    RET

