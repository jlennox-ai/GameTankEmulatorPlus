#include "debug_window.h"
#include "memory_map.h"
#include "memory_view.h"
#include "settings.h"
#include "variable_map.h"
#include "../game_config.h"
#include <functional>
#include <string>

class MemBrowserWindow : public DebugWindow {
private:
    static constexpr const char* SIZE_NAME = "mem_browser";
    static constexpr const char* TAB_KEY = "tab";
    enum Tab { TAB_NONE = -1, TAB_EXPLORER = 0, TAB_VARIABLES = 1, TAB_WATCH = 2 };
    // The Variables tab's two lists.
    enum VariablesView { VIEW_VARIABLES = 0, VIEW_SYMBOLS = 1 };

    MemoryMap*& memorymap;
    const std::function<uint8_t(uint16_t, bool)> mem_read;
    const std::function<uint8_t*(uint16_t)> ram_read;
    bool decimal = false;
    GameConfig &gameconfig;
    // The Explorer tab.
    MemoryView explorer;
    // The tab shown, kept between runs: the one to go back to when the window opens (TAB_NONE
    // once it's shown), and the one last seen.
    int tab_to_restore = TAB_NONE;
    int restore_frames = 0;
    int shown_tab = TAB_NONE;
    int variables_view = VIEW_VARIABLES;
    char variable_filter[64] = { 0 };
    // An eye or trash can clicked in a row: its variable's watch is added or removed once the
    // tables are drawn, since the Watch tab's rows are the watch list.
    bool toggle_pending = false;
    std::string path_to_toggle;

    // The tree tables (the Variables tab's and the Watch tab's): an eye or a trash can, then a
    // row's name, value, type and address. False when it's clipped away, like BeginTable.
    bool BeginNodeTable(const char* id);
    // A variable's row, or a member's or element's, with the rows under it when it's open.
    // In the Variables tab every row has an eye; in the Watch tab a watch's own row has a trash
    // can that removes it, and the rows inside it have nothing. depth: how many rows it's inside
    // (0: a watch's own row, in the Watch tab).
    void RenderNodeRow(const VariableMap& variables, const VariableMap::Node& node, const char* label, bool openAtFirst,
        bool inWatchTab, int depth);
    void RenderVariablesTab();
    // The Variables tab without debug info, or on request: every name in the linker map.
    void RenderSymbolTable();
    void RenderWatchTab();
    // The Watch tab's rows for a watch of some bytes, and of a linker map name. Each is true
    // when its trash can was clicked: the watch is to be removed.
    bool RenderRangeWatch(const MemoryWatch& watch);
    bool RenderSymbolWatch(MemoryWatch& watch, bool& changed);
protected:
    ImVec2 Render();
public:
    MemBrowserWindow(MemoryMap*& map, std::function<uint8_t(uint16_t, bool)> reader,
    std::function<uint8_t*(uint16_t)> ram_read, GameConfig &gameconfig):
        DebugWindow("Memory Browser", SIZE_NAME),
        memorymap(map),
        mem_read(reader),
        ram_read(ram_read),
        gameconfig(gameconfig),
        explorer(map, reader, gameconfig, SIZE_NAME, "top_row") {
        Settings::LoadValue(SIZE_NAME, TAB_KEY, tab_to_restore);
    };
    // Scrolls the Explorer tab to size bytes at address, and highlights them.
    void ShowMemory(uint16_t address, uint32_t size);
};
