// What a Windows PC has that a TV has not, and the other way round. Android and the tests on Linux see only the TV's side.
#pragma once
#if defined(_WIN32) || defined(COVE_STEAMOS)
constexpr bool PC = true;
#define TV_PC(tv, pc) pc
#else
constexpr bool PC = false;
#define TV_PC(tv, pc) tv
#endif
namespace pc {  // windows-games/main_windows.cpp fills these in
inline void (*fullscreen)() = nullptr;  // from a window to the whole screen and back
inline void (*store)() = nullptr;       // opens the game's page in the Microsoft Store. Only in the version that comes from there
}
