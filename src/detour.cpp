// Detour class from Claude Pck (made by iMoD1998, see detour.h).
#include <xtl.h>
#include "detour.h"

#pragma section(".text")
__declspec(allocate(".text")) BYTE Detour::TrampolineBuffer[200 * 20] = {};
SIZE_T Detour::TrampolineSize = 0;
