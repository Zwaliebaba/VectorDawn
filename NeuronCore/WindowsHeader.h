#pragma once

// The one owner of the Windows macro family (AGENTS.md §4). Anything that needs <windows.h> includes
// this header first, and nothing else defines one of these: not a project file, and not another header.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOMCX
#define NOSERVICE
#define NOHELP

#include <windows.h>
