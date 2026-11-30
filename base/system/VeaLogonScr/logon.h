#pragma once

#include <userapi.h>

#define ID_LBL_BANNER       100
#define ID_LBL_USER         101
#define ID_EDIT_USER        102
#define ID_LBL_PASS         103
#define ID_EDIT_PASS        104
#define ID_BTN_LOGIN        105
#define ID_BTN_SHUTDOWN     106
#define ID_LBL_STATUS       107

/* Shared Header: Include/vealogon_ipc.h */
#define VEALOGON_NOTIFY_CLASS   "VeaLogonNotifyClass"
#define VEA_LOGON_REG_PATH  "/REGISTRY/MACHINE/SOFTWARE/VeaTeam/VeaOS/CurrentVersion/VeaLogonScr"
#define LSASS_PATH          "D1P1:/VeaOS/SystemReserved/lsass.elf"
#define LSA_INIT_EVENT_NAME "/LsaAuthenticationInitialized"
#define VEALOGON_REG_PATH   "/REGISTRY/MACHINE/SOFTWARE/VeaTeam/VeaOS/CurrentVersion/VeaLogonScr"

/* Pesan dari VeaLogonScr -> VeaLogon (via WM_COPYDATA dwData) */
#define LGN_CMD_SUBMIT_CREDS    1   /* Payload: LGN_CREDENTIAL_PACKET */
#define LGN_CMD_SAS_ACTION      2   /* Payload: ULONG (Lock/Logoff/TaskMgr/Shutdown/Cancel) */
#define WM_LGN_SAS_ACTION       (WM_APP + 20)

/* Pesan dari VeaLogon -> VeaLogonScr (via PostMessageA) */
#define WM_UISCR_SHOW_LOGIN     (WM_APP + 10) /* wParam: PreserveUser (0/1) */
#define WM_UISCR_SHOW_SAS       (WM_APP + 11)
#define WM_UISCR_SET_STATUS     (WM_APP + 12) /* lParam: kode status error */
#define WM_UISCR_SYNC_USER      (WM_APP + 13) /* via WM_COPYDATA: isi gszActiveUser saat Lock */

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