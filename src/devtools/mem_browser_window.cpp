#include "imgui.h"
#include "mem_browser_window.h"
#include "watches.h"
#include "../tinyfd/tinyfiledialogs.h"

#include "./imgui-combo-filter.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

static const char* var_headers[3] = {
    "Address",
    "Name",
    "Value"
};

static char const * mapFilterPatterns[1] = {"*.map"};

// Each table is the last item in its tab: with ScrollY, a (0, 0) size fills the rest of the
// window and scrolls inside it (which also keeps the frozen header row in view).
static const ImGuiTableFlags table_flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY;
static const ImVec2 table_fill_size = ImVec2(0, 0);

// An array opened in a tree shows this many elements, and says how many more there are: the
// memory view has the rest.
#define MAX_CHILD_ROWS 256
// How many frames the tab kept from the last run is asked for before giving up on it.
#define TAB_RESTORE_FRAMES 3
// How many of a watched range's bytes its row shows.
#define MAX_RANGE_BYTES_SHOWN 16

// The end of every reason a watch isn't found.
static const char* const UNMATCHED_WATCH_KEPT = "\nThe watch is kept, and shows again in a build that has it.";

// Why a variable watch's path finds nothing in this build: how much of it the build does have.
static std::string unmatched_variable_reason(const VariableMap* variables, const std::string& path) {
    if(variables == nullptr) {
        return "No debug info is loaded (no variables.dbg beside the ROM or in ../build), so " + path
            + " can't be looked up." + UNMATCHED_WATCH_KEPT;
    }
    // The longest part of the path that's there: the variable, then each member or element of it.
    std::string found;
    for(size_t at = path.find_first_of(".["); at != std::string::npos; at = path.find_first_of(".[", at + 1)) {
        VariableMap::Node node;
        if(variables->FindNode(path.substr(0, at), node)) {
            found = path.substr(0, at);
        }
    }
    if(found.empty()) {
        return "This build's debug info has no variable for " + path + ": it was renamed or removed, or the optimizer"
            " removed it." + UNMATCHED_WATCH_KEPT;
    }
    return found + " is in this build, but " + path + " isn't: a member was renamed or removed, or an array made"
        " smaller." + UNMATCHED_WATCH_KEPT;
}

// Why a linker map name's watch finds nothing in this build.
static std::string unmatched_symbol_reason(const MemoryMap* memorymap, const std::string& name) {
    if((memorymap == nullptr) || (memorymap->GetCount() == 0)) {
        return "No linker map is loaded (no out.map beside the ROM or in ../build), so " + name + " can't be looked up."
            + UNMATCHED_WATCH_KEPT;
    }
    return "This build's linker map has no " + name + ": it was renamed or removed." + UNMATCHED_WATCH_KEPT;
}

// A watch row's name and value cells when the build has nothing for it: dimmed, with why in a
// tooltip.
static void render_unmatched_watch_cells(const std::string& label, const std::string& reason) {
    ImGui::TableSetColumnIndex(1);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TreeNodeEx("##node", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen
        | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", label.c_str());
    ImGui::PopStyleColor();
    bool hovered = ImGui::IsItemHovered();
    ImGui::TableSetColumnIndex(2);
    ImGui::TextDisabled("(not in this build)");
    if(hovered || ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", reason.c_str());
    }
}

static bool contains_ignoring_case(const std::string& text, const char* part) {
    std::string wanted(part);
    auto found = std::search(text.begin(), text.end(), wanted.begin(), wanted.end(), [](char first, char second) {
        return std::tolower((unsigned char) first) == std::tolower((unsigned char) second);
    });
    return found != text.end();
}

void MemBrowserWindow::ShowMemory(uint16_t address, uint32_t size) {
    explorer.ShowMemory(address, size);
}

ImVec2 MemBrowserWindow::Render() {
    ImVec2 sizeOut = {0, 0};
    // Fill the SDL window, whatever size it has been resized to.
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Mem Browser", NULL, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar
        | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::BeginTabBar("memtabs", 0);
    // Memory asked to be shown goes before the tab the window was last left on.
    bool show_pending = explorer.IsShowPending();
    if(show_pending) {
        tab_to_restore = TAB_NONE;
    }
    auto tab_flags = [this](int tab) {
        return (tab_to_restore == tab) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    };
    int tab = TAB_NONE;
    if(ImGui::BeginTabItem("Explorer", nullptr, show_pending ? ImGuiTabItemFlags_SetSelected : tab_flags(TAB_EXPLORER))) {
        tab = TAB_EXPLORER;
        explorer.Render();
        ImGui::EndTabItem();
    }

    if(ImGui::BeginTabItem("Variables", nullptr, tab_flags(TAB_VARIABLES))) {
        tab = TAB_VARIABLES;
        RenderVariablesTab();
        ImGui::EndTabItem();
    }

    if(ImGui::BeginTabItem("Watch", nullptr, tab_flags(TAB_WATCH))) {
        tab = TAB_WATCH;
        RenderWatchTab();
        ImGui::EndTabItem();
    }

    ImGui::EndTabBar();

    if(toggle_pending) {
        Watches::ToggleVariable(gameconfig, path_to_toggle);
        toggle_pending = false;
    }
    if(tab_to_restore != TAB_NONE) {
        // A tab asked for is shown a frame later.
        ++restore_frames;
        if((tab == tab_to_restore) || (restore_frames >= TAB_RESTORE_FRAMES)) {
            tab_to_restore = TAB_NONE;
            shown_tab = tab;
        }
    } else if((tab != TAB_NONE) && (tab != shown_tab)) {
        shown_tab = tab;
        Settings::SaveValue(SIZE_NAME, TAB_KEY, tab);
    }

    // The initial size; the window can be resized from there.
    sizeOut.x = 432;
    sizeOut.y = 800;
    ImGui::End();
    return sizeOut;
}

bool MemBrowserWindow::BeginNodeTable(const char* id) {
    ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable
        | ImGuiTableFlags_BordersInnerV;
    if(!ImGui::BeginTable(id, 5, flags, table_fill_size)) {
        return false;
    }
    float eye_width = ImGui::GetTextLineHeight() * 1.5f;
    ImGui::TableSetupScrollFreeze(0, 1);
    // A table indents only the columns flagged for it, the first by default: the tree's nesting
    // shows in the names, and the buttons stay put.
    ImGui::TableSetupColumn("##watch", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize
        | ImGuiTableColumnFlags_IndentDisable, eye_width);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_IndentEnable, 3.0f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 3.0f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("$0000-$0000").x);
    ImGui::TableHeadersRow();
    return true;
}

void MemBrowserWindow::RenderNodeRow(const VariableMap& variables, const VariableMap::Node& node, const char* label,
    bool openAtFirst, bool inWatchTab, int depth) {
    ImGui::TableNextRow();
    ImGui::PushID(node.path.c_str());
    auto read = [this](uint16_t address) { return mem_read(address, false); };
    // The Watch tab: a watch's own row has a trash can, and the rows inside it nothing. The
    // Variables tab: an eye, but not on what a pointer points at, which can't be watched.
    bool hasButton = inWatchTab ? (depth == 0) : (node.targetAddress < 0);
    if(hasButton) {
        ImGui::TableSetColumnIndex(0);
        bool clicked = inWatchTab ? Watches::TrashButton("##trash")
            : Watches::EyeButton("##eye", Watches::IsVariableWatched(gameconfig, node.path));
        if(clicked) {
            toggle_pending = true;
            path_to_toggle = node.path;
        }
    }

    ImGui::TableSetColumnIndex(1);
    // Lines from each opened row down to the rows inside it, to show what's in what.
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DrawLinesToNodes;
    if(!node.expandable) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    } else if(openAtFirst) {
        flags |= ImGuiTreeNodeFlags_DefaultOpen;
    }
    bool open = ImGui::TreeNodeEx("##node", flags, "%s", label);
    bool name_hovered = ImGui::IsItemHovered();

    ImGui::TableSetColumnIndex(2);
    std::string value = variables.NodeValue(node, read);
    ImGui::TextUnformatted(value.c_str());
    if(name_hovered || ImGui::IsItemHovered()) {
        // The columns are narrow: the whole of what the row is cut short of.
        ImGui::SetTooltip("%s = %s\n%s", node.path.c_str(), value.c_str(), node.typeName.c_str());
    }
    ImGui::TableSetColumnIndex(3);
    ImGui::TextUnformatted(node.typeName.c_str());
    ImGui::TableSetColumnIndex(4);
    ImGui::TextUnformatted(variables.NodeWhere(node).c_str());

    if(open && node.expandable) {
        uint32_t count = variables.ChildCount(node);
        std::vector<VariableMap::Node> children = variables.ChildNodes(node, MAX_CHILD_ROWS, read);
        for(auto& child : children) {
            RenderNodeRow(variables, child, child.label.c_str(), false, inWatchTab, depth + 1);
        }
        if(children.empty()) {
            // Only a pointer has nothing under it when it's opened.
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("%s", (value == VariableMap::NOT_IN_MEMORY) ? "not in memory" : "null pointer");
        } else if(count > MAX_CHILD_ROWS) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("... and %u more", count - MAX_CHILD_ROWS);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void MemBrowserWindow::RenderVariablesTab() {
    VariableMap* variables = VariableMap::singleton;
    if(variables == nullptr) {
        // No debug info (a cc65 build, or no variables.dbg): the linker map's names are all there is.
        RenderSymbolTable();
        return;
    }
    ImGui::RadioButton("Variables", &variables_view, VIEW_VARIABLES);
    if(ImGui::IsItemHovered()) {
        ImGui::SetTooltip("The variables at fixed addresses, from the debug info, with their members and elements");
    }
    ImGui::SameLine();
    ImGui::RadioButton("Linker symbols", &variables_view, VIEW_SYMBOLS);
    if(ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Every name in the linker map, as a byte or a word that can be edited");
    }
    if(variables_view == VIEW_SYMBOLS) {
        RenderSymbolTable();
        return;
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "filter by name", variable_filter, sizeof(variable_filter));
    if(BeginNodeTable("variabletree")) {
        for(auto& root : variables->RootNodes()) {
            if((variable_filter[0] != '\0') && !contains_ignoring_case(root.label, variable_filter)) {
                continue;
            }
            RenderNodeRow(*variables, root, root.label.c_str(), false, false, 0);
        }
        ImGui::EndTable();
    }
}

void MemBrowserWindow::RenderSymbolTable() {
    if(memorymap == NULL) {
        ImGui::Text("Variables will go here if a cc65 linker map file is loaded.");
        if(ImGui::Button("Load")) {
            char* mapFileName = tinyfd_openFileDialog(
                "Select a map file from a cc65 project",
                "",
                1,
                mapFilterPatterns,
                "LD65 map file",
                0
            );
            if(mapFileName) {
                memorymap = new MemoryMap(std::string(mapFileName));
            }
        }
        return;
    }
    static int selected_search_item = -1;
    bool searched = false;
    if(ImGui::ComboFilter("##variable names", selected_search_item, *memorymap, memory_map_getter, ImGuiComboFlags_HeightRegular )) {
        searched = true;
    }
    ImGui::Checkbox("Decimal", &decimal);
    if(!ImGui::BeginTable("vartable", 4, table_flags, table_fill_size)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("##watch", ImGuiTableColumnFlags_None);
    ImGui::TableSetupColumn(var_headers[0], ImGuiTableColumnFlags_None);
    ImGui::TableSetupColumn(var_headers[1], ImGuiTableColumnFlags_None);
    ImGui::TableSetupColumn(var_headers[2], ImGuiTableColumnFlags_None, 100);
    ImGui::TableHeadersRow();

    ImGuiListClipper clipper;
    clipper.Begin(memorymap->GetCount());
    if(selected_search_item != -1) {
        clipper.IncludeItemByIndex(selected_search_item);
    }
    while(clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
            ImGui::TableNextRow();
            const Symbol& sym = memorymap->GetAt(row);
            size_t size = (row < (memorymap->GetCount()-2)) ? memorymap->GetAt(row+1).address - sym.address : 1;
            ImGui::PushID(row);
            ImGui::TableSetColumnIndex(0);
            if(Watches::EyeButton("##eye", Watches::IsSymbolWatched(gameconfig, sym.name))) {
                Watches::ToggleSymbol(gameconfig, sym.name, (uint16_t) sym.address);
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%04x", sym.address);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%s",sym.name.c_str());
            ImGui::TableSetColumnIndex(3);
            if(sym.address < 0x2000) {
                ImGui::InputScalar("", (size == 1) ? ImGuiDataType_U8 : ImGuiDataType_U16, ram_read(sym.address), NULL, NULL, decimal ? "%d" : "%x", ImGuiInputTextFlags_CharsHexadecimal);
            } else {
                ImGui::Text(decimal ? "%d" : "%02x", mem_read(sym.address, false));
            }
            ImGui::PopID();
            if(searched && (row == selected_search_item)) {
                ImGui::ScrollToItem();
            }
        }
    }
    clipper.End();
    ImGui::EndTable();
}

bool MemBrowserWindow::RenderRangeWatch(const MemoryWatch& watch) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    bool remove = Watches::TrashButton("##trash");
    ImGui::TableSetColumnIndex(1);
    std::string name = Watches::RangeName(watch.address, watch.size);
    ImGui::TreeNodeEx("##node", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen
        | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", name.c_str());
    ImGui::TableSetColumnIndex(2);
    std::string bytes;
    for(uint32_t byte = 0; (byte < watch.size) && (byte < MAX_RANGE_BYTES_SHOWN); ++byte) {
        char text[8];
        std::snprintf(text, sizeof(text), byte ? " %02x" : "%02x", mem_read((uint16_t) (watch.address + byte), false));
        bytes += text;
    }
    if(watch.size > MAX_RANGE_BYTES_SHOWN) {
        bytes += " ...";
    }
    ImGui::TextUnformatted(bytes.c_str());
    ImGui::TableSetColumnIndex(3);
    if(watch.size <= 1) {
        ImGui::TextUnformatted("byte");
    } else {
        ImGui::Text("%u bytes", watch.size);
    }
    ImGui::TableSetColumnIndex(4);
    ImGui::TextUnformatted(name.c_str());
    return remove;
}

bool MemBrowserWindow::RenderSymbolWatch(MemoryWatch& watch, bool& changed) {
    if((!watch.linked) && !(watch.linkFailed)) {
        if((memorymap != NULL) && memorymap->FindName(watch.address, watch.name)) {
            watch.linked = true;
        } else {
            watch.linkFailed = true;
        }
    }
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    bool remove = Watches::TrashButton("##trash");
    if(watch.linkFailed) {
        render_unmatched_watch_cells(watch.name, unmatched_symbol_reason(memorymap, watch.name));
    } else {
        ImGui::TableSetColumnIndex(1);
        ImGui::TreeNodeEx("##node", ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen
            | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", watch.name.c_str());
        ImGui::TableSetColumnIndex(2);
        if(watch.address < 0x2000) {
            ImGui::SetNextItemWidth(-1);
            ImGui::InputScalar("##edit", (!watch.word) ? ImGuiDataType_U8 : ImGuiDataType_U16, ram_read(watch.address), NULL, NULL, decimal ? "%d" : "%x", ImGuiInputTextFlags_CharsHexadecimal);
        } else {
            ImGui::Text(decimal ? "%d" : "%02x", mem_read(watch.address, false));
        }
    }
    ImGui::TableSetColumnIndex(3);
    if(ImGui::Checkbox("word", &(watch.word))) {
        changed = true;
    }
    ImGui::TableSetColumnIndex(4);
    ImGui::Text("$%04X", watch.address);
    return remove;
}

void MemBrowserWindow::RenderWatchTab() {
    static int selected_item = -1;
    if(memorymap != NULL) {
        // A name from the linker map, watched as a byte or a word.
        if(ImGui::ComboFilter("##variable names", selected_item, *memorymap, memory_map_getter, ImGuiComboFlags_HeightRegular )) {
            if(selected_item != -1) {
                const Symbol& symbol = memorymap->GetAt(selected_item);
                if(!Watches::IsSymbolWatched(gameconfig, symbol.name)) {
                    Watches::ToggleSymbol(gameconfig, symbol.name, (uint16_t) symbol.address);
                }
            }
        }
    }

    if(ImGui::Button("Clear watches")) {
        ImGui::OpenPopup("clearwatches");
    }

    if(ImGui::BeginPopup("clearwatches")) {
        ImGui::Text("Are you sure?");
        if(ImGui::Button("Yes##clear")) {
            gameconfig.watch_locations.clear();
            gameconfig.Save();
            ImGui::CloseCurrentPopup();
        }
        if(ImGui::Button("No##clear")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    ImGui::Checkbox("Decimal", &decimal);
    if(gameconfig.watch_locations.empty()) {
        ImGui::TextDisabled("Nothing is watched. Click the eye beside a variable in the Variables tab,");
        ImGui::TextDisabled("or right-click a byte in a memory view or a variable in the debugger's source.");
        return;
    }
    if(!BeginNodeTable("watchtable")) {
        return;
    }
    VariableMap* variables = VariableMap::singleton;
    int delete_item = -1;
    bool changed = false;
    for(int row = 0; row < (int) gameconfig.watch_locations.size(); row++) {
        MemoryWatch& watch = gameconfig.watch_locations.at(row);
        ImGui::PushID(row);
        if(!watch.path.empty()) {
            VariableMap::Node node;
            if((variables != nullptr) && variables->FindNode(watch.path, node)) {
                // A watched struct or array is shown opened, to see what's in it.
                RenderNodeRow(*variables, node, node.path.c_str(), true, true, 0);
            } else {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if(Watches::TrashButton("##trash")) {
                    delete_item = row;
                }
                render_unmatched_watch_cells(watch.path, unmatched_variable_reason(variables, watch.path));
            }
        } else if(watch.name.empty()) {
            if(RenderRangeWatch(watch)) {
                delete_item = row;
            }
        } else if(RenderSymbolWatch(watch, changed)) {
            delete_item = row;
        }
        ImGui::PopID();
    }
    ImGui::EndTable();

    if(delete_item != -1) {
        gameconfig.watch_locations.erase(std::next(gameconfig.watch_locations.begin(), delete_item));
        changed = true;
    }
    if(changed) {
        gameconfig.Save();
    }
}
