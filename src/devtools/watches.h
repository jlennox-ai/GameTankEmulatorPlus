#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "imgui.h"
#include "memory_map.h"
#include "../game_config.h"

// The watch list (GameConfig::watch_locations, kept in the game's config), for everything that
// shows or changes it: the memory browser's Variables and Watch tabs, the memory views and the
// debugger's source view. A watch is one of three things:
//   a variable   a variable at a fixed address, or a member or element inside one, by its path
//                ("g_well.Blocks[2][3].Timer"), found again in each build's debug info
//   a range      some bytes of memory, by address
//   a symbol     a name from the linker map, shown as a byte or a word (what a watch was before
//                there were the other two)
class Watches {
public:
    // The eye's colour when something is watched, and the memory views' mark under watched bytes.
    static const ImU32 COLOR = IM_COL32(255, 215, 80, 255);

    static bool IsVariableWatched(const GameConfig& config, const std::string& path);
    static bool IsRangeWatched(const GameConfig& config, uint16_t address, uint32_t size);
    static bool IsSymbolWatched(const GameConfig& config, const std::string& name);
    // Each adds the watch, or removes it if it's there, and saves the config.
    static void ToggleVariable(GameConfig& config, const std::string& path);
    static void ToggleRange(GameConfig& config, uint16_t address, uint32_t size);
    static void ToggleSymbol(GameConfig& config, const std::string& name, uint16_t address);

    // "$0458", or "$0458-$045B" for more than a byte.
    static std::string RangeName(uint16_t address, uint32_t size);
    // Which bytes of memory some watch covers: a flag for each of the 64K. memorymap (which can
    // be null) finds the watched linker map names.
    static std::vector<bool> WatchedBytes(const GameConfig& config, const MemoryMap* memorymap);

    // The eye: a small button, dim until what it's beside is watched. True when clicked.
    static bool EyeButton(const char* id, bool watched);
    // A trash can: a small button, dim until hovered, that removes a watch. True when clicked.
    static bool TrashButton(const char* id);
    // Menu items that add or remove a watch: "Watch x", or "Stop watching x".
    static void VariableMenuItem(GameConfig& config, const std::string& path);
    static void RangeMenuItem(GameConfig& config, uint16_t address, uint32_t size);
};
