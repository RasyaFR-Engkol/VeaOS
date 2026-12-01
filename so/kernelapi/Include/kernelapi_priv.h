#pragma once

#include <procbind.h>
#include <psdk/csrheader.h>
// FIXME: make userdef.h
#include <psdk/userapi.h>
#include <psdk/processthreadsapi.h>
#include <psdk/winuser.h>
#include <psdk/userapi.h>
#include <psdk/usererror.h>
#include <psdk/kernelapi.h>
#include <psdk/kernelapi.h>
#include <vz_wrappers.h>

#define UserSharedData          ((CONST KUSER_SHARED_DATA *)MM_SHARED_USER_DATA_VA)