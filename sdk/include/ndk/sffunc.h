#pragma once

#include "sftypes.h"

PVEA_SID
VEAPI
SfAllocateAndInitializeSid(
    ULONG MachineID, 
    ULONG UserID,
    ULONG Authority
);

PVEA_TOKEN
VEAPI
SfCreateSystemGenericToken(VOID);

BOOLEAN
VEAPI
SfEqualSid(PVEA_SID SidTarget, PVEA_SID SidSource);

#define ACL_TO_ACE(Acl) \
    ((PUCHAR)Acl + Acl->AclSize);

PVEA_ACL
VEAPI
SfCreateDefaultSystemDacl(VOID);

BOOLEAN
VEAPI
SfInitSystem(ULONG BootPhase);

PVEA_SECURITY_DESCRIPTOR
VEAPI
SfCreateNormalSecurityDescriptor(VOID);

BOOLEAN
VEAPI
SfAccessCheck(
    PVEA_SECURITY_DESCRIPTOR SecurityDescriptor,
    PVEA_TOKEN Token,
    ULONG DesiredAccess,
    PGENERIC_MAPPING GenericMapping,
    PULONG GrantedAccess
);

PVEA_TOKEN
VEAPI
SfDuplicateToken(
    IN PVEA_TOKEN SourceToken
);

VEASTATUS
VEAPI
SfCreateAccessStateEx(
    IN PETHREAD Thread OPTIONAL,
    IN PEPROCESS Process,
    IN OUT PACCESS_STATE AccessState,
    IN OUT PAUX_ACCESS_DATA AuxData,
    IN ACCESS_MASK DesiredAccess,
    IN PGENERIC_MAPPING GenericMapping OPTIONAL
);

VOID
VEAPI
SfDeleteAccessState(
    IN PACCESS_STATE AccessState
);

BOOLEAN
VEAPI
SfSinglePrivilegeCheck(
    IN LUID PrivilegeValue,
    IN KPROCESSOR_MODE PreviousMode
);

VOID
VEAPI
SfpCreateTokenObjectType(VOID);

LUID
VEAPI
SfpAllocateLocallyUniqueId(VOID);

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
);

VEASTATUS
VEAPI
VeaOpenProcessToken(
    IN HANDLE ProcessHandle,
    IN ACCESS_MASK DesiredAccess,
    OUT PHANDLE TokenHandle
);

VEASTATUS
VEAPI
VeaOpenThreadToken(
    IN HANDLE ThreadHandle,
    IN ACCESS_MASK DesiredAccess,
    IN BOOLEAN OpenAsSelf,
    OUT PHANDLE TokenHandle
);

VEASTATUS
VEAPI
VeaQueryInformationToken(
    IN HANDLE TokenHandle,
    IN TOKEN_INFORMATION_CLASS TokenInformationClass,
    OUT PVOID TokenInformation,
    IN ULONG TokenInformationLength,
    OUT PULONG ReturnLength OPTIONAL
);

VEASTATUS
VEAPI
VeaAdjustPrivilegesToken(
    IN HANDLE TokenHandle,
    IN BOOLEAN DisableAllPrivileges,
    IN PTOKEN_PRIVILEGES NewState OPTIONAL,
    IN ULONG BufferLength,
    OUT PTOKEN_PRIVILEGES PreviousState OPTIONAL,
    OUT PULONG ReturnLength OPTIONAL
);

VEASTATUS
VEAPI
VeaDuplicateToken(
    IN HANDLE ExistingTokenHandle,
    IN ACCESS_MASK DesiredAccess,
    IN POBJECT_ATTRIBUTES ObjectAttributes OPTIONAL,
    IN BOOLEAN EffectiveOnly,
    IN TOKEN_TYPE TokenType,
    OUT PHANDLE NewTokenHandle
);

VOID
VEAPI
SfMapGenericMask(
    PULONG AccessMask,
    PGENERIC_MAPPING GenericMapping
);

VOID
VEAPI
SfDeleteClientSecurity(
    IN PSECURITY_CLIENT_CONTEXT ClientContext
);

VOID
VEAPI
SfRevertToSelf(
    IN PETHREAD Thread OPTIONAL
);

VEASTATUS
VEAPI
SfImpersonateClient(
    IN PSECURITY_CLIENT_CONTEXT ClientContext,
    IN PETHREAD ServerThread OPTIONAL
);

VEASTATUS
VEAPI
SfCreateClientSecurity(
    IN  PETHREAD                     ClientThread,
    IN  PSECURITY_QUALITY_OF_SERVICE SecurityQos,
    IN  BOOLEAN                      RemoteSession,
    OUT PSECURITY_CLIENT_CONTEXT     ClientContext
);

PVEA_TOKEN
VEAPI
SfGetEffectiveToken(
    IN  PETHREAD                      Thread,
    OUT PSECURITY_IMPERSONATION_LEVEL OutLevel OPTIONAL,
    OUT PBOOLEAN                      OutIsImpersonation OPTIONAL
);

VEASTATUS
VEAPI
SfValidateImpersonationToken(
    IN PVEA_TOKEN ImpersonationToken,
    IN PETHREAD SubjectThread OPTIONAL
);

/* EOF */