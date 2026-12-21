#pragma once

// The one owner of the Windows macro family (AGENTS.md §4). Anything that needs <windows.h> includes
// this header and never defines these itself: a second definition is C4005, and /WX makes that fatal.

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOMCX
#define NOSERVICE
#define NOHELP

#include <windows.h>
