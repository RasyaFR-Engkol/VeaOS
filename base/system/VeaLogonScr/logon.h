#pragma once

#include <userapi.h>
#include <ndk/kpctypes.h>

#define ID_LBL_BANNER       100
#define ID_LBL_USER         101
#define ID_EDIT_USER        102
#define ID_LBL_PASS         103
#define ID_EDIT_PASS        104
#define ID_BTN_LOGIN        105
#define ID_BTN_SHUTDOWN     106
#define ID_LBL_STATUS       107

/* Shared Header: Include/vealogon_ipc.h */
#define VEA_LOGON_REGPATH  "/REGISTRY/MACHINE/SOFTWARE/VeaTeam/VeaOS/CurrentVersion/VeaLogonScr"
#define VEALOGON_REG_PATH VEA_LOGON_REGPATH
#define LSASS_PATH          "D1P1:/VeaOS/SystemReserved/lsass.elf"
#define LSA_INIT_EVENT_NAME "/LsaAuthenticationInitialized"
#define VEALOGON_UI_PORT_NAME   "/VeaLogonUiPort"

#define ID_LBL_SAS_TITLE        201
#define ID_BTN_SAS_LOCK         202
#define ID_BTN_SAS_LOGOFF       203
#define ID_BTN_SAS_TASKMGR      204
#define ID_BTN_SAS_SHUTDOWN     205
#define ID_BTN_SAS_CANCEL       206

typedef struct _LGN_CREDENTIAL_PACKET
{
    CHAR UserName[64];
    CHAR Password[64];
} LGN_CREDENTIAL_PACKET, *PLGN_CREDENTIAL_PACKET;

typedef enum _LGN_UI_MODE {
    LgnUiModeLogin = 0,
    LgnUiModeLock  = 1,
    LgnUiModeSas   = 2
} LGN_UI_MODE;

#define LGN_KPC_SUBMIT_CREDS    1
#define LGN_KPC_SAS_ACTION      2

typedef struct _LGN_UI_KPC_MSG {
    KPC_MESSAGE_HEADER Header;
    ULONG        Command;
    VEASTATUS    ReplyStatus; /* Diisi VeaLogon saat reply */
    union {
        struct {
            CHAR UserName[64];
            CHAR Password[64];
        } Creds;
        struct {
            WORD CtrlId;
        } Sas;
    } Data;
} LGN_UI_KPC_MSG, *PLGN_UI_KPC_MSG;

ULONG
LogonQueryRegDword(
    IN HANDLE KeyHandle,
    IN PCSTR  ValueName,
    IN ULONG  DefaultValue
);

BOOLEAN
LogonQueryRegString(
    IN  HANDLE KeyHandle,
    IN  PCSTR  ValueName,
    OUT PCHAR  OutBuffer,
    IN  ULONG  BufferSize,
    IN  PCSTR  DefaultValue
);

VEASTATUS
LogonOpenRegKey(
    OUT PHANDLE KeyHandle,
    IN  PCSTR   KeyPath
);