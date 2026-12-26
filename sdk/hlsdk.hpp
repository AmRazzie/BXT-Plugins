#pragma once

// The parts of the Half-Life SDK that Bunnymod XT uses, in an order that works.

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

typedef unsigned long long steamid_t;

#include "HLSDK/dlls/extdll.h"
#include "HLSDK/cl_dll/wrect.h"
#include "HLSDK/common/ref_params.h"
#include "HLSDK/common/usercmd.h"
#include "HLSDK/common/com_model.h"
#include "HLSDK/common/cl_entity.h"
#include "HLSDK/common/demo_api.h"
#include "HLSDK/common/event_api.h"
#include "HLSDK/common/r_efx.h"
#include "HLSDK/engine/usermsg.h"
#include "HLSDK/engine/cdll_int.h"
