#include "watches.h"
#include "variable_map.h"
#include <algorithm>
#include <cstdio>

#define ADDRESS_SPACE 0x10000
#define EYE_DIM_COLOR IM_COL32(105, 105, 105, 255)
#define EYE_HOVER_COLOR IM_COL32(190, 190, 190, 255)
#define EYE_LINE_THICKNESS 1.3f

static bool is_variable_watch(const MemoryWatch& watch) {
    return !watch.path.empty();
}

static bool is_range_watch(const MemoryWatch& watch) {
    return watch.path.empty() && watch.name.empty();
}

static bool is_symbol_watch(const MemoryWatch& watch) {
    return watch.path.empty() && !watch.name.empty();
}

// Removes the watches that match, and says whether there were any.
template <typename Matches>
static bool remove_watches(GameConfig& config, Matches matches) {
    auto& watches = config.watch_locations;
    auto removed = std::remove_if(watches.begin(), watches.end(), matches);
    bool any = (removed != watches.end());
    watches.erase(removed, watches.end());
    return any;
}

bool Watches::IsVariableWatched(const GameConfig& config, const std::string& path) {
    for(auto& watch : config.watch_locations) {
        if(is_variable_watch(watch) && (watch.path == path)) {
            return true;
        }
    }
    return false;
}

bool Watches::IsRangeWatched(const GameConfig& config, uint16_t address, uint32_t size) {
    for(auto& watch : config.watch_locations) {
        if(is_range_watch(watch) && (watch.address == address) && (watch.size == size)) {
            return true;
        }
    }
    return false;
}

bool Watches::IsSymbolWatched(const GameConfig& config, const std::string& name) {
    for(auto& watch : config.watch_locations) {
        if(is_symbol_watch(watch) && (watch.name == name)) {
            return true;
        }
    }
    return false;
}

void Watches::ToggleVariable(GameConfig& config, const std::string& path) {
    bool removed = remove_watches(config, [&path](const MemoryWatch& watch) {
        return is_variable_watch(watch) && (watch.path == path);
    });
    if(!removed) {
        MemoryWatch watch;
        watch.path = path;
        config.watch_locations.push_back(watch);
    }
    config.Save();
}

void Watches::ToggleRange(GameConfig& config, uint16_t address, uint32_t size) {
    bool removed = remove_watches(config, [address, size](const MemoryWatch& watch) {
        return is_range_watch(watch) && (watch.address == address) && (watch.size == size);
    });
    if(!removed) {
        MemoryWatch watch;
        watch.address = address;
        watch.size = size;
        watch.by_address = true;
        config.watch_locations.push_back(watch);
    }
    config.Save();
}

void Watches::ToggleSymbol(GameConfig& config, const std::string& name, uint16_t address) {
    bool removed = remove_watches(config, [&name](const MemoryWatch& watch) {
        return is_symbol_watch(watch) && (watch.name == name);
    });
    if(!removed) {
        MemoryWatch watch;
        watch.address = address;
        watch.name = name;
        watch.linked = true;
        config.watch_locations.push_back(watch);
    }
    config.Save();
}

std::string Watches::RangeName(uint16_t address, uint32_t size) {
    char text[32];
    if(size <= 1) {
        std::snprintf(text, sizeof(text), "$%04X", address);
    } else {
        std::snprintf(text, sizeof(text), "$%04X-$%04X", address, (unsigned) ((address + size - 1) & 0xFFFF));
    }
    return text;
}

std::vector<bool> Watches::WatchedBytes(const GameConfig& config, const MemoryMap* memorymap) {
    std::vector<bool> watched(ADDRESS_SPACE, false);
    auto mark = [&watched](uint32_t address, uint32_t size) {
        for(uint32_t byte = address; (byte < address + size) && (byte < ADDRESS_SPACE); ++byte) {
            watched[byte] = true;
        }
    };
    for(auto& watch : config.watch_locations) {
        if(is_variable_watch(watch)) {
            VariableMap::Node node;
            if((VariableMap::singleton != nullptr) && VariableMap::singleton->FindNode(watch.path, node)) {
                for(auto& run : VariableMap::singleton->NodeMemory(node)) {
                    mark(run.first, run.second);
                }
            }
        } else if(is_range_watch(watch)) {
            mark(watch.address, watch.size);
        } else {
            uint16_t address = watch.address;
            if((memorymap != nullptr) && memorymap->FindName(address, watch.name)) {
                mark(address, watch.word ? 2 : 1);
            }
        }
    }
    return watched;
}

bool Watches::EyeButton(const char* id, bool watched) {
    float height = ImGui::GetTextLineHeight();
    ImVec2 size(height * 1.5f, height);
    ImVec2 corner = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    bool hovered = ImGui::IsItemHovered();
    ImU32 color = watched ? COLOR : (hovered ? EYE_HOVER_COLOR : EYE_DIM_COLOR);

    // Two lids meeting in a point at each side, and the pupil: filled once it's watching.
    ImVec2 center(corner.x + size.x * 0.5f, corner.y + size.y * 0.5f);
    float half_width = size.x * 0.42f;
    float lid_height = size.y * 0.62f;
    float pupil_radius = size.y * 0.19f;
    ImVec2 left(center.x - half_width, center.y);
    ImVec2 right(center.x + half_width, center.y);
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->AddBezierQuadratic(left, ImVec2(center.x, center.y - lid_height), right, color, EYE_LINE_THICKNESS);
    draw_list->AddBezierQuadratic(left, ImVec2(center.x, center.y + lid_height), right, color, EYE_LINE_THICKNESS);
    if(watched) {
        draw_list->AddCircleFilled(center, pupil_radius, color);
    } else {
        draw_list->AddCircle(center, pupil_radius, color, 0, EYE_LINE_THICKNESS);
    }
    if(hovered) {
        ImGui::SetTooltip("%s", watched ? "Stop watching" : "Watch");
    }
    return clicked;
}

void Watches::VariableMenuItem(GameConfig& config, const std::string& path) {
    std::string label = (IsVariableWatched(config, path) ? "Stop watching " : "Watch ") + path;
    if(ImGui::MenuItem(label.c_str())) {
        ToggleVariable(config, path);
    }
}

void Watches::RangeMenuItem(GameConfig& config, uint16_t address, uint32_t size) {
    std::string what = ((size <= 1) ? "byte " : "bytes ") + RangeName(address, size);
    std::string label = (IsRangeWatched(config, address, size) ? "Stop watching " : "Watch ") + what;
    if(ImGui::MenuItem(label.c_str())) {
        ToggleRange(config, address, size);
    }
}
