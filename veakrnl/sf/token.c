#include <veakrnl.h>

static GENERIC_MAPPING SfpTokenMapping =
{
    VEA_STANDARD_RIGHTS_READ    | TOKEN_QUERY | TOKEN_QUERY_SOURCE,
    VEA_STANDARD_RIGHTS_WRITE   | TOKEN_ADJUST_PRIVILEGES | TOKEN_ADJUST_GROUPS | TOKEN_ADJUST_DEFAULT,
    VEA_STANDARD_RIGHTS_EXECUTE | TOKEN_IMPERSONATE,
    TOKEN_ALL_ACCESS
};

POBJECT_TYPE SfTokenObjectType = NULL;

static
VEASTATUS
SfpCopyTokenBody(
    IN OUT PVEA_TOKEN Destination,
    IN PVEA_TOKEN Source,
    IN BOOLEAN EffectiveOnly
)
{
    SIZE_T GroupArraySize;
    SIZE_T GroupSidSize;
    PUCHAR GroupBlock;
    PVEA_SID SidStorage;

    if (!Destination || !Source)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlCopyMemory(Destination, Source, sizeof(VEA_TOKEN));
    Destination->SupplementaryGroups = NULL;
    Destination->TokenId = SfpAllocateLocallyUniqueId();

    if (Source->GroupCount > 0)
    {
        if (!Source->SupplementaryGroups ||
            (SIZE_T)Source->GroupCount >
                ((SIZE_T)-1) / (sizeof(PVEA_SID) + sizeof(VEA_SID)))
        {
            return STATUS_INVALID_PARAMETER;
        }

        GroupArraySize = Source->GroupCount * sizeof(PVEA_SID);
        GroupSidSize = Source->GroupCount * sizeof(VEA_SID);
        GroupBlock = (PUCHAR)UlAllocatePoolZero(
            NonPagedPool,
            GroupArraySize + GroupSidSize,
            'PSID'
        );
        if (!GroupBlock)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        Destination->SupplementaryGroups = (PVEA_SID*)GroupBlock;
        SidStorage = (PVEA_SID)(GroupBlock + GroupArraySize);
        for (ULONG i = 0; i < Source->GroupCount; i++)
        {
            if (!Source->SupplementaryGroups[i])
            {
                UlFreePoolWithTag(GroupBlock, 'PSID');
                Destination->SupplementaryGroups = NULL;
                Destination->GroupCount = 0;
                return STATUS_INVALID_PARAMETER;
            }

            SidStorage[i] = *Source->SupplementaryGroups[i];
            Destination->SupplementaryGroups[i] = &SidStorage[i];
        }
    }
    else
    {
        Destination->GroupCount = 0;
    }

    if (EffectiveOnly)
    {
        Destination->PrivilegesPresent &= Destination->PrivilegesEnabled;
        Destination->PrivilegesEnabled = Destination->PrivilegesPresent;
    }

    return STATUS_SUCCESS;
}

PVEA_TOKEN
VEAPI
SfCreateSystemGenericToken(VOID)
{
    PVEA_TOKEN Token;

    Token = UlAllocatePoolZero(NonPagedPool, sizeof(VEA_TOKEN), 'Tkn ');
    if (!Token) return NULL;

    Token->UserSid = *SfSystemSid;

    // Grup Admin
    Token->GroupCount = 1;
    Token->SupplementaryGroups = UlAllocatePoolZero(NonPagedPool, sizeof(PVEA_SID), 'PSID');
    Token->SupplementaryGroups[0] = SfAdministratorSid;

    Token->PrivilegeMask     = 0xFFFFFFFF;
    Token->PrivilegesPresent = 0xFFFFFFFFFFFFFFFFULL;
    Token->PrivilegesEnabled = 0xFFFFFFFFFFFFFFFFULL; 

    Token->DefaultDacl = SfCreateDefaultSystemDacl();

    Token->AuthenticationId.LowPart = 999;
    Token->AuthenticationId.HighPart = 0;

    return Token;
}

PVEA_TOKEN
VEAPI
SfDuplicateToken(
    IN PVEA_TOKEN SourceToken
)
{
    PVEA_TOKEN NewToken = NULL;
    VEASTATUS Status;

    if (!SourceToken) return NULL;

    Status = ObCreateObject(
        KernelMode,
        SfTokenObjectType,
        NULL,
        KernelMode,
        NULL,
        sizeof(VEA_TOKEN),
        0,
        0,
        (PVOID*)&NewToken
    );
    if (!VEA_SUCCESS(Status) || !NewToken) return NULL;

    Status = SfpCopyTokenBody(NewToken, SourceToken, FALSE);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(NewToken);
        return NULL;
    }

    return NewToken;
}

VOID
VEAPI
SfpDeleteToken(
    IN PVOID Object
)
{
    PVEA_TOKEN Token = (PVEA_TOKEN)Object;
    if (!Token) return;

    if (Token->SupplementaryGroups)
    {
        UlFreePoolWithTag(Token->SupplementaryGroups, 'PSID');
        Token->SupplementaryGroups = NULL;
    }
}

VOID
VEAPI
SfpCreateTokenObjectType(VOID)
{
    OBJECT_TYPE_INITIALIZER Initializer;
    RtlZeroMemory(&Initializer, sizeof(Initializer));

    Initializer.Length = sizeof(OBJECT_TYPE_INITIALIZER);
    Initializer.DefaultNonPagedPoolCharge = sizeof(VEA_TOKEN);
    Initializer.ObjectSize = sizeof(VEA_TOKEN);
    Initializer.GenericMapping = SfpTokenMapping;
    Initializer.ValidAccessMask = TOKEN_ALL_ACCESS;
    Initializer.AllowAttachByDefault = FALSE;
    Initializer.DeleteRoutine = SfpDeleteToken;
    
    ObCreateObjectType("Token", &Initializer, &SfTokenObjectType);
}

VEASTATUS
VEAPI
SfpCreateToken(
    OUT PHANDLE TokenHandle,
    IN KPROCESSOR_MODE RequestorMode,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN TOKEN_TYPE TokenType,
    IN SECURITY_IMPERSONATION_LEVEL ImpersonationLevel,
    IN PLUID AuthenticationId,
    IN PLARGE_INTEGER ExpirationTime,
    IN PTOKEN_USER User,
    IN PTOKEN_GROUPS Groups OPTIONAL,
    IN PTOKEN_PRIVILEGES Privileges OPTIONAL,
    IN PTOKEN_OWNER Owner OPTIONAL,
    IN PTOKEN_PRIMARY_GROUP PrimaryGroup,
    IN PTOKEN_DEFAULT_DACL DefaultDacl OPTIONAL,
    IN PTOKEN_SOURCE TokenSource,
    IN BOOLEAN SystemToken,
    OUT PVEA_TOKEN *CreatedToken OPTIONAL
)
{
    PVEA_TOKEN Token = NULL;
    VEASTATUS Status;
    HANDLE hToken = NULL;

    /* 1. Validasi parameter dasar ala NT */
    if (!AuthenticationId || !ExpirationTime || !User || !User->User.Sid ||
        !PrimaryGroup || !PrimaryGroup->PrimaryGroup || !TokenSource)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!SystemToken && !TokenHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (TokenType != TokenPrimary && TokenType != TokenImpersonation)
    {
        return STATUS_BAD_TOKEN_TYPE;
    }

    if (TokenType == TokenImpersonation &&
        (ImpersonationLevel < SecurityAnonymous || ImpersonationLevel > SecurityDelegation))
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    if (!RtlValidSid(User->User.Sid) || !RtlValidSid(PrimaryGroup->PrimaryGroup))
    {
        return STATUS_INVALID_SID;
    }

    /* 2. Alokasi objek VEA_TOKEN lewat Object Manager */
    Status = ObCreateObject(
        RequestorMode,
        SfTokenObjectType,
        ObjectAttributes,
        RequestorMode,
        NULL,
        sizeof(VEA_TOKEN),
        0,
        0,
        (PVOID*)&Token
    );

    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    RtlZeroMemory(Token, sizeof(VEA_TOKEN));

    /* 3. Isi Identitas Utama, TokenId (dari SfGlobalLuidCounter), & Metadata */
    Token->TokenId            = SfpAllocateLocallyUniqueId();
    Token->AuthenticationId   = *AuthenticationId;
    Token->ExpirationTime     = *ExpirationTime;
    Token->TokenType          = TokenType;
    Token->ImpersonationLevel = (TokenType == TokenImpersonation) ? ImpersonationLevel : SecurityAnonymous;
    Token->TokenSource        = *TokenSource;

    RtlCopySid(sizeof(VEA_SID), &Token->UserSid, User->User.Sid);
    RtlCopySid(sizeof(VEA_SID), &Token->PrimaryGroup, PrimaryGroup->PrimaryGroup);

    if (Owner && Owner->Owner)
    {
        if (!RtlValidSid(Owner->Owner))
        {
            ObDereferenceObject(Token);
            return STATUS_INVALID_SID;
        }
        RtlCopySid(sizeof(VEA_SID), &Token->OwnerSid, Owner->Owner);
    }
    else
    {
        Token->OwnerSid = Token->UserSid;
    }

    /* 4. Salin Supplementary Groups (Pointer Array + Data SID dalam 1 alokasi) */
    if (Groups && Groups->GroupCount > 0)
    {
        ULONG Count = Groups->GroupCount;
        SIZE_T PtrArraySize = Count * sizeof(PVEA_SID);
        SIZE_T TotalGroupBytes = PtrArraySize + (Count * sizeof(VEA_SID));

        PUCHAR GroupBlock = (PUCHAR)UlAllocatePoolZero(NonPagedPool, TotalGroupBytes, 'PSID');
        if (!GroupBlock)
        {
            ObDereferenceObject(Token);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        Token->GroupCount = Count;
        Token->SupplementaryGroups = (PVEA_SID*)GroupBlock;
        PVEA_SID SidStorage = (PVEA_SID)(GroupBlock + PtrArraySize);

        for (ULONG i = 0; i < Count; i++)
        {
            if (!RtlValidSid(Groups->Groups[i].Sid))
            {
                UlFreePool(GroupBlock);
                Token->SupplementaryGroups = NULL;
                ObDereferenceObject(Token);
                return STATUS_INVALID_SID;
            }

            SidStorage[i] = *(Groups->Groups[i].Sid);
            Token->SupplementaryGroups[i] = &SidStorage[i];
        }
    }

    /* 5. Konversi array LUID_AND_ATTRIBUTES ke Bitmask Privilege 64-bit */
    if (Privileges && Privileges->PrivilegeCount > 0)
    {
        for (ULONG i = 0; i < Privileges->PrivilegeCount; i++)
        {
            LUID PrivLuid = Privileges->Privileges[i].Luid;
            ULONG Attr    = Privileges->Privileges[i].Attributes;

            if (PrivLuid.HighPart == 0 &&
                PrivLuid.LowPart >= SF_MIN_WELL_KNOWN_PRIVILEGE &&
                PrivLuid.LowPart <= SF_MAXIMUM_PRIVILEGE_LIMIT)
            {
                ULONGLONG Bit = SF_PRIVILEGE_BIT(PrivLuid.LowPart);
                Token->PrivilegesPresent |= Bit;

                if (Attr & (SE_PRIVILEGE_ENABLED | SE_PRIVILEGE_ENABLED_BY_DEFAULT))
                {
                    Token->PrivilegesEnabled |= Bit;
                }
            }
        }
    }

    /* 6. Salin DefaultDacl jika disertakan */
    if (DefaultDacl && DefaultDacl->DefaultDacl)
    {
        PVEA_ACL SrcDacl = DefaultDacl->DefaultDacl;
        if (!RtlValidAcl(SrcDacl))
        {
            if (Token->SupplementaryGroups) UlFreePool(Token->SupplementaryGroups);
            ObDereferenceObject(Token);
            return STATUS_INVALID_ACL;
        }

        Token->DefaultDacl = (PVEA_ACL)UlAllocatePoolWithTag(NonPagedPool, SrcDacl->AclSize, 'Vacl');
        if (!Token->DefaultDacl)
        {
            if (Token->SupplementaryGroups) UlFreePool(Token->SupplementaryGroups);
            ObDereferenceObject(Token);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        RtlCopyMemory(Token->DefaultDacl, SrcDacl, SrcDacl->AclSize);
    }

    /* 7. Kembalikan pointer langsung (SystemToken) atau terbitkan Handle ke proses */
    if (SystemToken)
    {
        if (CreatedToken) *CreatedToken = Token;
        return STATUS_SUCCESS;
    }

    Status = ObInsertObject(
        Token,
        NULL,
        DesiredAccess,
        0,
        NULL,
        &hToken
    );

    if (VEA_SUCCESS(Status))
    {
        *TokenHandle = hToken;
        if (CreatedToken) *CreatedToken = Token;
    }

    return Status;
}

VEASTATUS
VEAPI
VeaCreateToken(
    OUT PHANDLE TokenHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN TOKEN_TYPE TokenType,
    IN PLUID AuthenticationId,
    IN PLARGE_INTEGER ExpirationTime,
    IN PTOKEN_USER User,
    IN PTOKEN_GROUPS Groups OPTIONAL,
    IN PTOKEN_PRIVILEGES Privileges OPTIONAL,
    IN PTOKEN_OWNER Owner OPTIONAL,
    IN PTOKEN_PRIMARY_GROUP PrimaryGroup,
    IN PTOKEN_DEFAULT_DACL DefaultDacl OPTIONAL,
    IN PTOKEN_SOURCE TokenSource
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();

    if (!SfSinglePrivilegeCheck(SfCreateTokenPrivilege, PreviousMode))
    {
        return STATUS_PRIVILEGE_NOT_HELD;
    }

    return SfpCreateToken(
        TokenHandle,
        PreviousMode,
        DesiredAccess,
        ObjectAttributes,
        TokenType,
        SecurityAnonymous,
        AuthenticationId,
        ExpirationTime,
        User,
        Groups,
        Privileges,
        Owner,
        PrimaryGroup,
        DefaultDacl,
        TokenSource,
        FALSE,
        NULL
    );
}

PVEA_TOKEN
VEAPI
SfGetEffectiveToken(
    IN  PETHREAD                      Thread,
    OUT PSECURITY_IMPERSONATION_LEVEL OutLevel OPTIONAL,
    OUT PBOOLEAN                      OutIsImpersonation OPTIONAL
)
{
    if (!Thread)
    {
        Thread = (PETHREAD)PtGetCurrentThread();
    }

    if (OutLevel)           *OutLevel = SecurityImpersonation;
    if (OutIsImpersonation) *OutIsImpersonation = FALSE;

    if (Thread->ActiveImpersonationInfo && Thread->ImpersonationToken != NULL)
    {
        if (OutLevel)           *OutLevel = Thread->ImpersonationLevel;
        if (OutIsImpersonation) *OutIsImpersonation = TRUE;
        return Thread->ImpersonationToken;
    }

    PEPROCESS Proc = (PEPROCESS)Thread->Tcb.ApcState.Process;
    return Proc ? Proc->Token : NULL;
}

static
BOOLEAN
SfpTokenHasPrivilege(
    IN PVEA_TOKEN Token,
    IN LUID Privilege
)
{
    ULONGLONG PrivilegeBit;

    if (!Token ||
        Privilege.HighPart != 0 ||
        Privilege.LowPart < SF_MIN_WELL_KNOWN_PRIVILEGE ||
        Privilege.LowPart > SF_MAXIMUM_PRIVILEGE_LIMIT)
    {
        return FALSE;
    }

    PrivilegeBit = SF_PRIVILEGE_BIT(Privilege.LowPart);
    return ((Token->PrivilegesPresent & PrivilegeBit) != 0 &&
            (Token->PrivilegesEnabled & PrivilegeBit) != 0);
}

static
BOOLEAN
SfpTokenHasOnlyCallerGroups(
    IN PVEA_TOKEN Token,
    IN PVEA_TOKEN CallerToken
)
{
    if ((Token->GroupCount != 0 && !Token->SupplementaryGroups) ||
        (CallerToken->GroupCount != 0 && !CallerToken->SupplementaryGroups))
    {
        return FALSE;
    }

    for (ULONG i = 0; i < Token->GroupCount; i++)
    {
        BOOLEAN Found = FALSE;

        if (!Token->SupplementaryGroups[i])
        {
            return FALSE;
        }

        for (ULONG j = 0; j < CallerToken->GroupCount; j++)
        {
            if (CallerToken->SupplementaryGroups[j] &&
                SfEqualSid(Token->SupplementaryGroups[i], CallerToken->SupplementaryGroups[j]))
            {
                Found = TRUE;
                break;
            }
        }

        if (!Found)
        {
            return FALSE;
        }
    }

    return TRUE;
}

VEASTATUS
VEAPI
SfValidateImpersonationToken(
    IN PVEA_TOKEN ImpersonationToken,
    IN PETHREAD SubjectThread OPTIONAL
)
{
    PEPROCESS CallerProcess;
    PVEA_TOKEN CallerToken;
    BOOLEAN IsCallerToken;

    if (!ImpersonationToken)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (ImpersonationToken->TokenType != TokenImpersonation)
    {
        return STATUS_BAD_TOKEN_TYPE;
    }

    if (ImpersonationToken->ImpersonationLevel < SecurityImpersonation ||
        ImpersonationToken->ImpersonationLevel > SecurityDelegation)
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    if (KeGetPreviousMode() == KernelMode)
    {
        return STATUS_SUCCESS;
    }

    if (!SubjectThread)
    {
        SubjectThread = (PETHREAD)PtGetCurrentThread();
    }

    CallerProcess = (PEPROCESS)SubjectThread->Tcb.ApcState.Process;
    CallerToken = CallerProcess ? CallerProcess->Token : NULL;
    if (!CallerToken)
    {
        return STATUS_NO_TOKEN;
    }

    IsCallerToken =
        SfEqualSid(&ImpersonationToken->UserSid, &CallerToken->UserSid) &&
        ImpersonationToken->AuthenticationId.LowPart == CallerToken->AuthenticationId.LowPart &&
        ImpersonationToken->AuthenticationId.HighPart == CallerToken->AuthenticationId.HighPart &&
        (ImpersonationToken->PrivilegeMask & ~CallerToken->PrivilegeMask) == 0 &&
        (ImpersonationToken->PrivilegesPresent & ~CallerToken->PrivilegesPresent) == 0 &&
        (ImpersonationToken->PrivilegesEnabled & ~CallerToken->PrivilegesEnabled) == 0 &&
        SfpTokenHasOnlyCallerGroups(ImpersonationToken, CallerToken);

    if (!IsCallerToken && !SfpTokenHasPrivilege(CallerToken, SfImpersonatePrivilege))
    {
        return STATUS_PRIVILEGE_NOT_HELD;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
SfCreateClientSecurity(
    IN  PETHREAD                     ClientThread,
    IN  PSECURITY_QUALITY_OF_SERVICE SecurityQos,
    IN  BOOLEAN                      RemoteSession,
    OUT PSECURITY_CLIENT_CONTEXT     ClientContext
)
{
    SECURITY_QUALITY_OF_SERVICE LocalQos;
    SECURITY_IMPERSONATION_LEVEL CurrentLevel = SecurityImpersonation;
    BOOLEAN IsImp = FALSE;
    PVEA_TOKEN EffectiveToken;

    UNREFERENCED_PARAMETER(RemoteSession);

    if (!ClientThread || !ClientContext)
    {
        return STATUS_INVALID_PARAMETER;
    }

    RtlZeroMemory(ClientContext, sizeof(SECURITY_CLIENT_CONTEXT));

    if (SecurityQos != NULL)
    {
        LocalQos = *SecurityQos;
        if (LocalQos.Length != sizeof(SECURITY_QUALITY_OF_SERVICE))
        {
            return STATUS_INVALID_PARAMETER;
        }
    }
    else
    {
        LocalQos.Length              = sizeof(SECURITY_QUALITY_OF_SERVICE);
        LocalQos.ImpersonationLevel  = SecurityImpersonation;
        LocalQos.ContextTrackingMode = SECURITY_STATIC_TRACKING;
        LocalQos.EffectiveOnly       = FALSE;
    }

    if (LocalQos.ImpersonationLevel < SecurityAnonymous ||
        LocalQos.ImpersonationLevel > SecurityDelegation)
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    if (LocalQos.ContextTrackingMode != SECURITY_STATIC_TRACKING &&
        LocalQos.ContextTrackingMode != SECURITY_DYNAMIC_TRACKING)
    {
        return STATUS_INVALID_PARAMETER;
    }

    EffectiveToken = SfGetEffectiveToken(ClientThread, &CurrentLevel, &IsImp);
    if (!EffectiveToken)
    {
        return STATUS_NO_TOKEN;
    }

    /* Tidak boleh naikkan level impersonation melebihi token yang sedang aktif */
    if (IsImp && LocalQos.ImpersonationLevel > CurrentLevel)
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    ClientContext->SecurityQos = LocalQos;
    ClientContext->DirectAccessEffectiveOnly = LocalQos.EffectiveOnly;
    ClientContext->DirectlyAccessClientToken = FALSE;
    ClientContext->ClientToken = SfDuplicateToken(EffectiveToken);
    if (!ClientContext->ClientToken)
    {
        RtlZeroMemory(ClientContext, sizeof(*ClientContext));
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    ClientContext->ClientToken->TokenType = TokenImpersonation;
    ClientContext->ClientToken->ImpersonationLevel = LocalQos.ImpersonationLevel;
    if (LocalQos.EffectiveOnly)
    {
        ClientContext->ClientToken->PrivilegesPresent &=
            ClientContext->ClientToken->PrivilegesEnabled;
        ClientContext->ClientToken->PrivilegesEnabled =
            ClientContext->ClientToken->PrivilegesPresent;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
SfImpersonateClient(
    IN PSECURITY_CLIENT_CONTEXT ClientContext,
    IN PETHREAD ServerThread OPTIONAL
)
{
    PVEA_TOKEN TokenToUse = NULL;

    if (!ClientContext)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (!ServerThread)
    {
        ServerThread = (PETHREAD)PtGetCurrentThread();
    }

    if (ClientContext->SecurityQos.ImpersonationLevel == SecurityAnonymous)
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    TokenToUse = ClientContext->ClientToken;
    if (!TokenToUse)
    {
        return STATUS_NO_TOKEN;
    }

    if (ClientContext->SecurityQos.ImpersonationLevel < SecurityImpersonation ||
        ClientContext->SecurityQos.ImpersonationLevel > SecurityDelegation ||
        ClientContext->SecurityQos.ImpersonationLevel > TokenToUse->ImpersonationLevel)
    {
        return STATUS_BAD_IMPERSONATION_LEVEL;
    }

    VEASTATUS Status = SfValidateImpersonationToken(TokenToUse, ServerThread);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    ObReferenceObject(TokenToUse);

    /* Lepas impersonation lama jika thread ini sebelumnya sudah meng-impersonate client lain */
    if (ServerThread->ActiveImpersonationInfo && ServerThread->ImpersonationToken != NULL)
    {
        ObDereferenceObject(ServerThread->ImpersonationToken);
    }

    ServerThread->ImpersonationToken      = TokenToUse;
    ServerThread->ImpersonationLevel      = ClientContext->SecurityQos.ImpersonationLevel;
    ServerThread->ActiveImpersonationInfo = TRUE;

    return STATUS_SUCCESS;
}

VOID
VEAPI
SfRevertToSelf(
    IN PETHREAD Thread OPTIONAL
)
{
    if (!Thread)
    {
        Thread = (PETHREAD)PtGetCurrentThread();
    }

    if (Thread->ActiveImpersonationInfo)
    {
        PVEA_TOKEN OldToken = Thread->ImpersonationToken;
        Thread->ImpersonationToken      = NULL;
        Thread->ActiveImpersonationInfo = FALSE;

        if (OldToken != NULL)
        {
            ObDereferenceObject(OldToken);
        }
    }
}

VOID
VEAPI
SfDeleteClientSecurity(
    IN PSECURITY_CLIENT_CONTEXT ClientContext
)
{
    if (!ClientContext)
    {
        return;
    }

    if (ClientContext->ClientToken != NULL)
    {
        ObDereferenceObject(ClientContext->ClientToken);
        ClientContext->ClientToken = NULL;
    }
}

static
BOOLEAN
SfpIsUserBuffer(
    IN PVOID Buffer,
    IN SIZE_T Length
)
{
    ULONG_PTR Address = (ULONG_PTR)Buffer;
    ULONG_PTR HighestAddress = (ULONG_PTR)MM_HIGHEST_USER_ADDRESS;

    if (!Buffer)
    {
        return (Length == 0);
    }

    if (Address > HighestAddress)
    {
        return FALSE;
    }

    return (Length == 0 || Length - 1 <= HighestAddress - Address);
}

static
VEASTATUS
SfpProbeAndClearTokenHandle(
    OUT PHANDLE TokenHandle,
    IN KPROCESSOR_MODE PreviousMode
)
{
    if (!TokenHandle)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (PreviousMode == UserMode && !SfpIsUserBuffer(TokenHandle, sizeof(*TokenHandle)))
    {
        return STATUS_ACCESS_VIOLATION;
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            *TokenHandle = NULL;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        *TokenHandle = NULL;
    }

    return STATUS_SUCCESS;
}

static
VEASTATUS
SfpStoreTokenHandle(
    OUT PHANDLE TokenHandle,
    IN HANDLE LocalHandle,
    IN KPROCESSOR_MODE PreviousMode
)
{
    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            *TokenHandle = LocalHandle;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            ObCloseHandle(LocalHandle, PreviousMode);
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        *TokenHandle = LocalHandle;
    }

    return STATUS_SUCCESS;
}

static
VEASTATUS
SfpOpenTokenObject(
    IN PVEA_TOKEN Token,
    IN ACCESS_MASK DesiredAccess,
    IN PVEA_TOKEN AccessToken,
    IN KPROCESSOR_MODE PreviousMode,
    OUT PHANDLE TokenHandle
)
{
    ACCESS_STATE AccessState;

    if (PreviousMode == UserMode && !AccessToken)
    {
        return STATUS_NO_TOKEN;
    }

    RtlZeroMemory(&AccessState, sizeof(AccessState));
    AccessState.Token = AccessToken;

    return ObOpenObjectByPointer(
        Token,
        0,
        &AccessState,
        DesiredAccess,
        SfTokenObjectType,
        PreviousMode,
        TokenHandle
    );
}

VEASTATUS
VEAPI
VeaOpenProcessToken(
    IN HANDLE ProcessHandle,
    IN ACCESS_MASK DesiredAccess,
    OUT PHANDLE TokenHandle
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PEPROCESS Process = NULL;
    PVEA_TOKEN Token;
    PVEA_TOKEN AccessToken;
    HANDLE LocalTokenHandle = NULL;
    VEASTATUS Status;

    Status = SfpProbeAndClearTokenHandle(TokenHandle, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (ProcessHandle == NtCurrentProcess())
    {
        Process = (PEPROCESS)PtGetCurrentProcess();
        ObReferenceObject(Process);
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ProcessHandle,
            PROCESS_QUERY_INFORMATION,
            PtEprocessType,
            PreviousMode,
            (PVOID*)&Process
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    Token = Process->Token;
    if (!Token)
    {
        ObDereferenceObject(Process);
        return STATUS_NO_TOKEN;
    }
    ObReferenceObject(Token);
    AccessToken = SfGetEffectiveToken((PETHREAD)PtGetCurrentThread(), NULL, NULL);

    Status = SfpOpenTokenObject(
        Token,
        DesiredAccess,
        AccessToken,
        PreviousMode,
        &LocalTokenHandle
    );
    ObDereferenceObject(Token);
    ObDereferenceObject(Process);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    return SfpStoreTokenHandle(TokenHandle, LocalTokenHandle, PreviousMode);
}

VEASTATUS
VEAPI
VeaOpenThreadToken(
    IN HANDLE ThreadHandle,
    IN ACCESS_MASK DesiredAccess,
    IN BOOLEAN OpenAsSelf,
    OUT PHANDLE TokenHandle
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PETHREAD Thread = NULL;
    PVEA_TOKEN Token;
    PVEA_TOKEN AccessToken;
    HANDLE LocalTokenHandle = NULL;
    VEASTATUS Status;

    Status = SfpProbeAndClearTokenHandle(TokenHandle, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (ThreadHandle == NtCurrentThread())
    {
        Thread = CONTAINING_RECORD(PtGetCurrentThread(), ETHREAD, Tcb);
        ObReferenceObject(Thread);
    }
    else
    {
        Status = ObReferenceObjectByHandle(
            ThreadHandle,
            THREAD_QUERY_INFORMATION,
            PtEthreadType,
            PreviousMode,
            (PVOID*)&Thread
        );
        if (!VEA_SUCCESS(Status))
        {
            return Status;
        }
    }

    if (!Thread->ActiveImpersonationInfo || !Thread->ImpersonationToken)
    {
        ObDereferenceObject(Thread);
        return STATUS_NO_TOKEN;
    }

    if (Thread->ImpersonationLevel == SecurityAnonymous)
    {
        ObDereferenceObject(Thread);
        return STATUS_CANT_OPEN_ANONYMOUS;
    }

    Token = Thread->ImpersonationToken;
    ObReferenceObject(Token);

    if (OpenAsSelf)
    {
        PEPROCESS CurrentProcess = (PEPROCESS)PtGetCurrentProcess();
        AccessToken = CurrentProcess ? CurrentProcess->Token : NULL;
    }
    else
    {
        AccessToken = SfGetEffectiveToken((PETHREAD)PtGetCurrentThread(), NULL, NULL);
    }

    Status = SfpOpenTokenObject(
        Token,
        DesiredAccess,
        AccessToken,
        PreviousMode,
        &LocalTokenHandle
    );
    ObDereferenceObject(Token);
    ObDereferenceObject(Thread);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    return SfpStoreTokenHandle(TokenHandle, LocalTokenHandle, PreviousMode);
}

static
ULONG
SfpCountTokenPrivileges(
    IN PVEA_TOKEN Token
)
{
    ULONG Count = 0;

    for (ULONG Privilege = SF_MIN_WELL_KNOWN_PRIVILEGE;
         Privilege <= SF_MAXIMUM_PRIVILEGE_LIMIT;
         Privilege++)
    {
        if (Token->PrivilegesPresent & SF_PRIVILEGE_BIT(Privilege))
        {
            Count++;
        }
    }

    return Count;
}

static
VEASTATUS
SfpGetTokenInformationLength(
    IN PVEA_TOKEN Token,
    IN TOKEN_INFORMATION_CLASS InformationClass,
    OUT PULONG RequiredLength
)
{
    SIZE_T Length;
    ULONG PrivilegeCount;

    *RequiredLength = 0;

    switch (InformationClass)
    {
        case TokenUser:
            Length = sizeof(TOKEN_USER) + sizeof(VEA_SID);
            break;

        case TokenGroups:
            if (Token->GroupCount && !Token->SupplementaryGroups)
            {
                return STATUS_INVALID_PARAMETER;
            }
            Length = FIELD_OFFSET(TOKEN_GROUPS, Groups);
            if (Token->GroupCount > (0xFFFFFFFFUL - Length) / sizeof(SID_AND_ATTRIBUTES))
            {
                return STATUS_INTEGER_OVERFLOW;
            }
            Length += (SIZE_T)Token->GroupCount * sizeof(SID_AND_ATTRIBUTES);
            if (Token->GroupCount > (0xFFFFFFFFUL - Length) / sizeof(VEA_SID))
            {
                return STATUS_INTEGER_OVERFLOW;
            }
            Length += (SIZE_T)Token->GroupCount * sizeof(VEA_SID);
            break;

        case TokenPrivileges:
            PrivilegeCount = SfpCountTokenPrivileges(Token);
            Length = FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges);
            Length += (SIZE_T)PrivilegeCount * sizeof(LUID_AND_ATTRIBUTES);
            break;

        case TokenOwner:
            Length = sizeof(TOKEN_OWNER) + sizeof(VEA_SID);
            break;

        case TokenPrimaryGroup:
            Length = sizeof(TOKEN_PRIMARY_GROUP) + sizeof(VEA_SID);
            break;

        case TokenDefaultDacl:
            Length = sizeof(TOKEN_DEFAULT_DACL);
            if (Token->DefaultDacl)
            {
                if (!RtlValidAcl(Token->DefaultDacl))
                {
                    return STATUS_INVALID_ACL;
                }
                Length += Token->DefaultDacl->AclSize;
            }
            break;

        case TokenSource:
            Length = sizeof(TOKEN_SOURCE);
            break;

        case TokenType:
            Length = sizeof(TOKEN_TYPE);
            break;

        case TokenImpersonationLevel:
            if (Token->TokenType != TokenImpersonation)
            {
                return STATUS_BAD_TOKEN_TYPE;
            }
            Length = sizeof(SECURITY_IMPERSONATION_LEVEL);
            break;

        case TokenStatistics:
            Length = sizeof(TOKEN_STATISTICS);
            break;

        case TokenOrigin:
            Length = sizeof(TOKEN_ORIGIN);
            break;

        default:
            if (InformationClass > TokenUser && InformationClass < MaxTokenInfoClass)
            {
                return STATUS_NOT_SUPPORTED;
            }
            return STATUS_INVALID_INFO_CLASS;
    }

    if (Length > 0xFFFFFFFFUL)
    {
        return STATUS_INTEGER_OVERFLOW;
    }

    *RequiredLength = (ULONG)Length;
    return STATUS_SUCCESS;
}

static
VEASTATUS
SfpWriteReturnLength(
    OUT PULONG ReturnLength OPTIONAL,
    IN ULONG Length,
    IN KPROCESSOR_MODE PreviousMode
)
{
    if (!ReturnLength)
    {
        return STATUS_SUCCESS;
    }

    if (PreviousMode == UserMode && !SfpIsUserBuffer(ReturnLength, sizeof(*ReturnLength)))
    {
        return STATUS_ACCESS_VIOLATION;
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            *ReturnLength = Length;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        *ReturnLength = Length;
    }

    return STATUS_SUCCESS;
}

static
VEASTATUS
SfpBuildTokenInformation(
    IN PVEA_TOKEN Token,
    IN TOKEN_INFORMATION_CLASS InformationClass,
    IN PVOID OutputBuffer,
    IN PVOID CallerBuffer
)
{
    switch (InformationClass)
    {
        case TokenUser:
        {
            PTOKEN_USER User = (PTOKEN_USER)OutputBuffer;
            PVEA_SID Sid = (PVEA_SID)((PUCHAR)CallerBuffer + sizeof(TOKEN_USER));

            User->User.Sid = Sid;
            User->User.Attributes = SF_GROUP_ENABLED;
            RtlCopyMemory((PUCHAR)OutputBuffer + sizeof(TOKEN_USER), &Token->UserSid, sizeof(VEA_SID));
            break;
        }

        case TokenGroups:
        {
            PTOKEN_GROUPS Groups = (PTOKEN_GROUPS)OutputBuffer;
            ULONG SidOffset = FIELD_OFFSET(TOKEN_GROUPS, Groups) +
                              Token->GroupCount * sizeof(SID_AND_ATTRIBUTES);

            Groups->GroupCount = Token->GroupCount;
            for (ULONG i = 0; i < Token->GroupCount; i++)
            {
                if (!Token->SupplementaryGroups[i])
                {
                    return STATUS_INVALID_PARAMETER;
                }

                Groups->Groups[i].Sid = (PVEA_SID)((PUCHAR)CallerBuffer + SidOffset);
                Groups->Groups[i].Attributes = SF_GROUP_ENABLED;
                RtlCopyMemory(
                    (PUCHAR)OutputBuffer + SidOffset,
                    Token->SupplementaryGroups[i],
                    sizeof(VEA_SID)
                );
                SidOffset += sizeof(VEA_SID);
            }
            break;
        }

        case TokenPrivileges:
        {
            PTOKEN_PRIVILEGES Privileges = (PTOKEN_PRIVILEGES)OutputBuffer;
            ULONG Index = 0;

            Privileges->PrivilegeCount = SfpCountTokenPrivileges(Token);
            for (ULONG Privilege = SF_MIN_WELL_KNOWN_PRIVILEGE;
                 Privilege <= SF_MAXIMUM_PRIVILEGE_LIMIT;
                 Privilege++)
            {
                ULONGLONG Bit = SF_PRIVILEGE_BIT(Privilege);
                if (!(Token->PrivilegesPresent & Bit))
                {
                    continue;
                }

                Privileges->Privileges[Index].Luid.LowPart = Privilege;
                Privileges->Privileges[Index].Luid.HighPart = 0;
                Privileges->Privileges[Index].Attributes =
                    (Token->PrivilegesEnabled & Bit)
                        ? SE_PRIVILEGE_ENABLED
                        : 0;
                Index++;
            }
            break;
        }

        case TokenOwner:
        {
            PTOKEN_OWNER Owner = (PTOKEN_OWNER)OutputBuffer;
            Owner->Owner = (PVEA_SID)((PUCHAR)CallerBuffer + sizeof(TOKEN_OWNER));
            RtlCopyMemory((PUCHAR)OutputBuffer + sizeof(TOKEN_OWNER), &Token->OwnerSid, sizeof(VEA_SID));
            break;
        }

        case TokenPrimaryGroup:
        {
            PTOKEN_PRIMARY_GROUP PrimaryGroup = (PTOKEN_PRIMARY_GROUP)OutputBuffer;
            PrimaryGroup->PrimaryGroup =
                (PVEA_SID)((PUCHAR)CallerBuffer + sizeof(TOKEN_PRIMARY_GROUP));
            RtlCopyMemory(
                (PUCHAR)OutputBuffer + sizeof(TOKEN_PRIMARY_GROUP),
                &Token->PrimaryGroup,
                sizeof(VEA_SID)
            );
            break;
        }

        case TokenDefaultDacl:
        {
            PTOKEN_DEFAULT_DACL DefaultDacl = (PTOKEN_DEFAULT_DACL)OutputBuffer;
            if (Token->DefaultDacl)
            {
                DefaultDacl->DefaultDacl =
                    (PVEA_ACL)((PUCHAR)CallerBuffer + sizeof(TOKEN_DEFAULT_DACL));
                RtlCopyMemory(
                    (PUCHAR)OutputBuffer + sizeof(TOKEN_DEFAULT_DACL),
                    Token->DefaultDacl,
                    Token->DefaultDacl->AclSize
                );
            }
            else
            {
                DefaultDacl->DefaultDacl = NULL;
            }
            break;
        }

        case TokenSource:
            *(PTOKEN_SOURCE)OutputBuffer = Token->TokenSource;
            break;

        case TokenType:
            *(PTOKEN_TYPE)OutputBuffer = Token->TokenType;
            break;

        case TokenImpersonationLevel:
            *(PSECURITY_IMPERSONATION_LEVEL)OutputBuffer = Token->ImpersonationLevel;
            break;

        case TokenStatistics:
        {
            PTOKEN_STATISTICS Statistics = (PTOKEN_STATISTICS)OutputBuffer;

            Statistics->TokenId = Token->TokenId;
            Statistics->AuthenticationId = Token->AuthenticationId;
            Statistics->ExpirationTime = Token->ExpirationTime;
            Statistics->TokenType = Token->TokenType;
            Statistics->ImpersonationLevel = Token->ImpersonationLevel;
            Statistics->DynamicCharged = 0;
            Statistics->DynamicAvailable = 0;
            Statistics->GroupCount = Token->GroupCount;
            Statistics->PrivilegeCount = SfpCountTokenPrivileges(Token);
            Statistics->ModifiedId = Token->TokenId;
            break;
        }

        case TokenOrigin:
        {
            PTOKEN_ORIGIN Origin = (PTOKEN_ORIGIN)OutputBuffer;
            Origin->OriginatingLogonSession = Token->AuthenticationId;
            break;
        }

        default:
            return STATUS_INVALID_INFO_CLASS;
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
VeaQueryInformationToken(
    IN HANDLE TokenHandle,
    IN TOKEN_INFORMATION_CLASS TokenInformationClass,
    OUT PVOID TokenInformation,
    IN ULONG TokenInformationLength,
    OUT PULONG ReturnLength OPTIONAL
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    PVEA_TOKEN Token = NULL;
    PVOID LocalInformation = NULL;
    ULONG RequiredLength = 0;
    VEASTATUS Status;

    if (!TokenInformation && TokenInformationLength > 0)
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (PreviousMode == UserMode)
    {
        if (TokenInformationLength &&
            !SfpIsUserBuffer(TokenInformation, TokenInformationLength))
        {
            return STATUS_ACCESS_VIOLATION;
        }
        if (ReturnLength && !SfpIsUserBuffer(ReturnLength, sizeof(*ReturnLength)))
        {
            return STATUS_ACCESS_VIOLATION;
        }
        if (TokenInformationLength)
        {
            _VEA_TRY
            {
                UCHAR Probe = *(volatile UCHAR*)TokenInformation;
                *(volatile UCHAR*)TokenInformation = Probe;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;
        }
    }

    Status = SfpWriteReturnLength(ReturnLength, 0, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = ObReferenceObjectByHandle(
        TokenHandle,
        TOKEN_QUERY,
        SfTokenObjectType,
        PreviousMode,
        (PVOID*)&Token
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    Status = SfpGetTokenInformationLength(Token, TokenInformationClass, &RequiredLength);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(Token);
        return Status;
    }

    Status = SfpWriteReturnLength(ReturnLength, RequiredLength, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(Token);
        return Status;
    }

    if (TokenInformationLength < RequiredLength)
    {
        ObDereferenceObject(Token);
        return STATUS_BUFFER_TOO_SMALL;
    }

    LocalInformation = UlAllocatePoolZero(NonPagedPool, RequiredLength, 'TInf');
    if (!LocalInformation)
    {
        ObDereferenceObject(Token);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Status = SfpBuildTokenInformation(
        Token,
        TokenInformationClass,
        LocalInformation,
        TokenInformation
    );
    if (VEA_SUCCESS(Status))
    {
        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                RtlCopyMemory(TokenInformation, LocalInformation, RequiredLength);
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Status = STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;
        }
        else
        {
            RtlCopyMemory(TokenInformation, LocalInformation, RequiredLength);
        }
    }

    UlFreePoolWithTag(LocalInformation, 'TInf');
    ObDereferenceObject(Token);
    return Status;
}

VEASTATUS
VEAPI
VeaAdjustPrivilegesToken(
    IN HANDLE TokenHandle,
    IN BOOLEAN DisableAllPrivileges,
    IN PTOKEN_PRIVILEGES NewState OPTIONAL,
    IN ULONG BufferLength,
    OUT PTOKEN_PRIVILEGES PreviousState OPTIONAL,
    OUT PULONG ReturnLength OPTIONAL
)
{
    enum
    {
        MaximumPrivilegeCount =
            SF_MAXIMUM_PRIVILEGE_LIMIT - SF_MIN_WELL_KNOWN_PRIVILEGE + 1
    };

    struct
    {
        ULONG PrivilegeCount;
        LUID_AND_ATTRIBUTES Privileges[MaximumPrivilegeCount];
    } LocalPreviousState;

    LUID_AND_ATTRIBUTES RequestedPrivileges[MaximumPrivilegeCount];
    ULONG RequestedPrivilegeCount = 0;
    ULONG PreviousPrivilegeCount = 0;
    ULONG PreviousStateLength;
    ULONGLONG NewPrivilegesPresent;
    ULONGLONG NewPrivilegesEnabled;
    PVEA_TOKEN Token = NULL;
    BOOLEAN NotAllAssigned = FALSE;
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    VEASTATUS Status;

    RtlZeroMemory(&LocalPreviousState, sizeof(LocalPreviousState));
    RtlZeroMemory(RequestedPrivileges, sizeof(RequestedPrivileges));

    if (!DisableAllPrivileges && !NewState)
    {
        return STATUS_INVALID_PARAMETER;
    }

    Status = SfpWriteReturnLength(ReturnLength, 0, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (!DisableAllPrivileges)
    {
        ULONG InputPrivilegeCount;
        SIZE_T InputLength;

        if (PreviousMode == UserMode &&
            !SfpIsUserBuffer(NewState, FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges)))
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                InputPrivilegeCount = NewState->PrivilegeCount;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;
        }
        else
        {
            InputPrivilegeCount = NewState->PrivilegeCount;
        }

        if (InputPrivilegeCount > MaximumPrivilegeCount)
        {
            return STATUS_INVALID_PARAMETER;
        }

        InputLength = (SIZE_T)InputPrivilegeCount * sizeof(LUID_AND_ATTRIBUTES);
        if (PreviousMode == UserMode &&
            !SfpIsUserBuffer(
                (PUCHAR)NewState + FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges),
                InputLength
            ))
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (InputLength != 0)
        {
            if (PreviousMode == UserMode)
            {
                _VEA_TRY
                {
                    RtlCopyMemory(
                        RequestedPrivileges,
                        (PUCHAR)NewState + FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges),
                        InputLength
                    );
                }
                _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
                {
                    return STATUS_ACCESS_VIOLATION;
                }
                _VEA_END;
            }
            else
            {
                RtlCopyMemory(
                    RequestedPrivileges,
                    (PUCHAR)NewState + FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges),
                    InputLength
                );
            }
        }

        RequestedPrivilegeCount = InputPrivilegeCount;

        for (ULONG i = 0; i < RequestedPrivilegeCount; i++)
        {
            ULONG Attributes = RequestedPrivileges[i].Attributes;

            if ((Attributes & ~(SE_PRIVILEGE_ENABLED | SE_PRIVILEGE_REMOVED)) != 0 ||
                (Attributes & (SE_PRIVILEGE_ENABLED | SE_PRIVILEGE_REMOVED)) ==
                    (SE_PRIVILEGE_ENABLED | SE_PRIVILEGE_REMOVED))
            {
                return STATUS_INVALID_PARAMETER;
            }

            for (ULONG j = 0; j < i; j++)
            {
                if (RequestedPrivileges[i].Luid.LowPart ==
                        RequestedPrivileges[j].Luid.LowPart &&
                    RequestedPrivileges[i].Luid.HighPart ==
                        RequestedPrivileges[j].Luid.HighPart)
                {
                    return STATUS_INVALID_PARAMETER;
                }
            }
        }
    }

    Status = ObReferenceObjectByHandle(
        TokenHandle,
        TOKEN_ADJUST_PRIVILEGES,
        SfTokenObjectType,
        PreviousMode,
        (PVOID*)&Token
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    NewPrivilegesPresent = Token->PrivilegesPresent;
    NewPrivilegesEnabled = Token->PrivilegesEnabled;

    if (DisableAllPrivileges)
    {
        for (ULONG Privilege = SF_MIN_WELL_KNOWN_PRIVILEGE;
             Privilege <= SF_MAXIMUM_PRIVILEGE_LIMIT;
             Privilege++)
        {
            ULONGLONG PrivilegeBit = SF_PRIVILEGE_BIT(Privilege);

            if ((NewPrivilegesPresent & PrivilegeBit) != 0 &&
                (NewPrivilegesEnabled & PrivilegeBit) != 0)
            {
                LocalPreviousState.Privileges[PreviousPrivilegeCount].Luid.LowPart =
                    Privilege;
                LocalPreviousState.Privileges[PreviousPrivilegeCount].Luid.HighPart = 0;
                LocalPreviousState.Privileges[PreviousPrivilegeCount].Attributes =
                    SE_PRIVILEGE_ENABLED;
                PreviousPrivilegeCount++;
            }
        }

        NewPrivilegesEnabled = 0;
    }
    else
    {
        for (ULONG i = 0; i < RequestedPrivilegeCount; i++)
        {
            LUID_AND_ATTRIBUTES Requested = RequestedPrivileges[i];
            ULONGLONG PrivilegeBit;
            ULONG Privilege = Requested.Luid.LowPart;
            BOOLEAN RemovePrivilege;
            BOOLEAN EnablePrivilege;
            BOOLEAN WasEnabled;

            if (Requested.Luid.HighPart != 0 ||
                Privilege < SF_MIN_WELL_KNOWN_PRIVILEGE ||
                Privilege > SF_MAXIMUM_PRIVILEGE_LIMIT)
            {
                NotAllAssigned = TRUE;
                continue;
            }

            PrivilegeBit = SF_PRIVILEGE_BIT(Privilege);
            if ((NewPrivilegesPresent & PrivilegeBit) == 0)
            {
                NotAllAssigned = TRUE;
                continue;
            }

            RemovePrivilege = (Requested.Attributes & SE_PRIVILEGE_REMOVED) != 0;
            EnablePrivilege = (Requested.Attributes & SE_PRIVILEGE_ENABLED) != 0;
            WasEnabled = (NewPrivilegesEnabled & PrivilegeBit) != 0;

            if (!RemovePrivilege && WasEnabled == EnablePrivilege)
            {
                continue;
            }

            LocalPreviousState.Privileges[PreviousPrivilegeCount].Luid = Requested.Luid;
            LocalPreviousState.Privileges[PreviousPrivilegeCount].Attributes =
                WasEnabled ? SE_PRIVILEGE_ENABLED : 0;
            PreviousPrivilegeCount++;

            if (RemovePrivilege)
            {
                NewPrivilegesPresent &= ~PrivilegeBit;
                NewPrivilegesEnabled &= ~PrivilegeBit;
            }
            else if (EnablePrivilege)
            {
                NewPrivilegesEnabled |= PrivilegeBit;
            }
            else
            {
                NewPrivilegesEnabled &= ~PrivilegeBit;
            }
        }
    }

    LocalPreviousState.PrivilegeCount = PreviousPrivilegeCount;
    PreviousStateLength =
        FIELD_OFFSET(TOKEN_PRIVILEGES, Privileges) +
        PreviousPrivilegeCount * sizeof(LUID_AND_ATTRIBUTES);

    Status = SfpWriteReturnLength(ReturnLength, PreviousStateLength, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(Token);
        return Status;
    }

    if (PreviousState)
    {
        if (BufferLength < PreviousStateLength)
        {
            ObDereferenceObject(Token);
            return STATUS_BUFFER_TOO_SMALL;
        }

        if (PreviousMode == UserMode &&
            !SfpIsUserBuffer(PreviousState, PreviousStateLength))
        {
            ObDereferenceObject(Token);
            return STATUS_ACCESS_VIOLATION;
        }

        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                RtlCopyMemory(PreviousState, &LocalPreviousState, PreviousStateLength);
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                ObDereferenceObject(Token);
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;
        }
        else
        {
            RtlCopyMemory(PreviousState, &LocalPreviousState, PreviousStateLength);
        }
    }

    Token->PrivilegesEnabled = NewPrivilegesEnabled;
    Token->PrivilegesPresent = NewPrivilegesPresent;

    ObDereferenceObject(Token);
    return NotAllAssigned ? STATUS_NOT_ALL_ASSIGNED : STATUS_SUCCESS;
}

static
VEASTATUS
SfpCaptureDuplicateObjectAttributes(
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN KPROCESSOR_MODE PreviousMode,
    OUT POBJECT_ATTRIBUTES LocalAttributes,
    OUT POBJECT_ATTRIBUTES *CapturedAttributes,
    OUT PANSI_STRING LocalObjectName,
    OUT PSECURITY_QUALITY_OF_SERVICE LocalQos,
    OUT PCHAR *ObjectNameBuffer
)
{
    ANSI_STRING SourceName;
    VEASTATUS Status = STATUS_SUCCESS;

    RtlZeroMemory(LocalAttributes, sizeof(*LocalAttributes));
    RtlZeroMemory(LocalObjectName, sizeof(*LocalObjectName));
    RtlZeroMemory(LocalQos, sizeof(*LocalQos));
    *CapturedAttributes = NULL;
    *ObjectNameBuffer = NULL;

    if (!ObjectAttributes)
    {
        return STATUS_SUCCESS;
    }

    if (PreviousMode == UserMode && !SfpIsUserBuffer(ObjectAttributes, sizeof(*ObjectAttributes)))
    {
        return STATUS_ACCESS_VIOLATION;
    }

    if (PreviousMode == UserMode)
    {
        _VEA_TRY
        {
            *LocalAttributes = *ObjectAttributes;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            return STATUS_ACCESS_VIOLATION;
        }
        _VEA_END;
    }
    else
    {
        *LocalAttributes = *ObjectAttributes;
    }

    if (LocalAttributes->Length != sizeof(OBJECT_ATTRIBUTES))
    {
        return STATUS_INVALID_PARAMETER;
    }

    if (LocalAttributes->SecurityDescriptor)
    {
        return STATUS_NOT_SUPPORTED;
    }

    if (LocalAttributes->ObjectName)
    {
        if (PreviousMode == UserMode &&
            !SfpIsUserBuffer(LocalAttributes->ObjectName, sizeof(ANSI_STRING)))
        {
            return STATUS_ACCESS_VIOLATION;
        }

        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                SourceName = *LocalAttributes->ObjectName;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                return STATUS_ACCESS_VIOLATION;
            }
            _VEA_END;
        }
        else
        {
            SourceName = *LocalAttributes->ObjectName;
        }

        if (SourceName.Length == 0xFFFF ||
            SourceName.Length > SourceName.MaximumLength ||
            (SourceName.Length > 0 && !SourceName.Buffer))
        {
            return STATUS_INVALID_PARAMETER;
        }

        if (SourceName.Length > 0)
        {
            if (PreviousMode == UserMode &&
                !SfpIsUserBuffer(SourceName.Buffer, SourceName.Length))
            {
                return STATUS_ACCESS_VIOLATION;
            }

            *ObjectNameBuffer = (PCHAR)UlAllocatePoolWithTag(
                NonPagedPool,
                SourceName.Length + 1,
                'TkNm'
            );
            if (!*ObjectNameBuffer)
            {
                return STATUS_INSUFFICIENT_RESOURCES;
            }

            if (PreviousMode == UserMode)
            {
                _VEA_TRY
                {
                    RtlCopyMemory(*ObjectNameBuffer, SourceName.Buffer, SourceName.Length);
                }
                _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
                {
                    UlFreePoolWithTag(*ObjectNameBuffer, 'TkNm');
                    *ObjectNameBuffer = NULL;
                    return STATUS_ACCESS_VIOLATION;
                }
                _VEA_END;
            }
            else
            {
                RtlCopyMemory(*ObjectNameBuffer, SourceName.Buffer, SourceName.Length);
            }

            (*ObjectNameBuffer)[SourceName.Length] = '\0';
            LocalObjectName->Buffer = *ObjectNameBuffer;
            LocalObjectName->Length = SourceName.Length;
            LocalObjectName->MaximumLength = SourceName.Length + 1;
            LocalAttributes->ObjectName = LocalObjectName;
        }
        else
        {
            LocalAttributes->ObjectName = NULL;
        }
    }

    if (LocalAttributes->SecurityQualityOfServiceLife)
    {
        PSECURITY_QUALITY_OF_SERVICE SourceQos =
            (PSECURITY_QUALITY_OF_SERVICE)LocalAttributes->SecurityQualityOfServiceLife;

        if (PreviousMode == UserMode && !SfpIsUserBuffer(SourceQos, sizeof(*LocalQos)))
        {
            Status = STATUS_ACCESS_VIOLATION;
            goto Failure;
        }

        if (PreviousMode == UserMode)
        {
            _VEA_TRY
            {
                *LocalQos = *SourceQos;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                Status = STATUS_ACCESS_VIOLATION;
                goto Failure;
            }
            _VEA_END;
        }
        else
        {
            *LocalQos = *SourceQos;
        }

        if (LocalQos->Length != sizeof(*LocalQos))
        {
            Status = STATUS_INVALID_PARAMETER;
            goto Failure;
        }
    }
    else
    {
        LocalQos->Length = sizeof(*LocalQos);
        LocalQos->ImpersonationLevel = SecurityImpersonation;
    }

    LocalAttributes->SecurityQualityOfServiceLife = NULL;
    *CapturedAttributes = LocalAttributes;
    return STATUS_SUCCESS;

Failure:
    if (*ObjectNameBuffer)
    {
        UlFreePoolWithTag(*ObjectNameBuffer, 'TkNm');
        *ObjectNameBuffer = NULL;
    }
    return Status;
}

VEASTATUS
VEAPI
VeaDuplicateToken(
    IN HANDLE ExistingTokenHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN BOOLEAN EffectiveOnly,
    IN TOKEN_TYPE TokenType,
    OUT PHANDLE NewTokenHandle
)
{
    KPROCESSOR_MODE PreviousMode = KeGetPreviousMode();
    OBJECT_ATTRIBUTES LocalAttributes;
    POBJECT_ATTRIBUTES CapturedAttributes;
    ANSI_STRING LocalObjectName;
    SECURITY_QUALITY_OF_SERVICE LocalQos;
    PCHAR ObjectNameBuffer = NULL;
    PVEA_TOKEN SourceToken = NULL;
    PVEA_TOKEN NewToken = NULL;
    PVEA_TOKEN AccessToken;
    ACCESS_STATE AccessState;
    HANDLE LocalTokenHandle = NULL;
    SECURITY_IMPERSONATION_LEVEL ImpersonationLevel;
    VEASTATUS Status;

    Status = SfpProbeAndClearTokenHandle(NewTokenHandle, PreviousMode);
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    if (TokenType != TokenPrimary && TokenType != TokenImpersonation)
    {
        return STATUS_BAD_TOKEN_TYPE;
    }

    Status = SfpCaptureDuplicateObjectAttributes(
        ObjectAttributes,
        PreviousMode,
        &LocalAttributes,
        &CapturedAttributes,
        &LocalObjectName,
        &LocalQos,
        &ObjectNameBuffer
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    ImpersonationLevel = (TokenType == TokenImpersonation)
                             ? LocalQos.ImpersonationLevel
                             : SecurityAnonymous;
    if (TokenType == TokenImpersonation &&
        (ImpersonationLevel < SecurityAnonymous || ImpersonationLevel > SecurityDelegation))
    {
        Status = STATUS_BAD_IMPERSONATION_LEVEL;
        goto Exit;
    }

    Status = ObReferenceObjectByHandle(
        ExistingTokenHandle,
        TOKEN_DUPLICATE,
        SfTokenObjectType,
        PreviousMode,
        (PVOID*)&SourceToken
    );
    if (!VEA_SUCCESS(Status))
    {
        goto Exit;
    }

    if (TokenType == TokenImpersonation &&
        SourceToken->TokenType == TokenImpersonation &&
        ImpersonationLevel > SourceToken->ImpersonationLevel)
    {
        Status = STATUS_BAD_IMPERSONATION_LEVEL;
        goto Exit;
    }

    Status = ObCreateObject(
        PreviousMode,
        SfTokenObjectType,
        CapturedAttributes,
        PreviousMode,
        NULL,
        sizeof(VEA_TOKEN),
        0,
        0,
        (PVOID*)&NewToken
    );
    if (!VEA_SUCCESS(Status))
    {
        goto Exit;
    }

    RtlZeroMemory(NewToken, sizeof(*NewToken));
    Status = SfpCopyTokenBody(NewToken, SourceToken, EffectiveOnly);
    if (!VEA_SUCCESS(Status))
    {
        ObDereferenceObject(NewToken);
        NewToken = NULL;
        goto Exit;
    }

    NewToken->TokenType = TokenType;
    NewToken->ImpersonationLevel = ImpersonationLevel;

    AccessToken = SfGetEffectiveToken((PETHREAD)PtGetCurrentThread(), NULL, NULL);
    if (PreviousMode == UserMode && !AccessToken)
    {
        ObDereferenceObject(NewToken);
        NewToken = NULL;
        Status = STATUS_NO_TOKEN;
        goto Exit;
    }

    RtlZeroMemory(&AccessState, sizeof(AccessState));
    AccessState.Token = AccessToken;
    Status = ObInsertObject(
        NewToken,
        &AccessState,
        DesiredAccess,
        0,
        NULL,
        &LocalTokenHandle
    );
    NewToken = NULL;
    if (!VEA_SUCCESS(Status))
    {
        goto Exit;
    }

    Status = SfpStoreTokenHandle(NewTokenHandle, LocalTokenHandle, PreviousMode);

Exit:
    if (NewToken)
    {
        ObDereferenceObject(NewToken);
    }
    if (SourceToken)
    {
        ObDereferenceObject(SourceToken);
    }
    if (ObjectNameBuffer)
    {
        UlFreePoolWithTag(ObjectNameBuffer, 'TkNm');
    }
    return Status;
}

/* EOF */