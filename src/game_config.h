#include <string>
#include <vector>
#pragma once
#include <stdint.h>

typedef struct BinFileBinding {
    uint16_t address;
    uint8_t bank;
    std::string path;
} BinFileBinding;

// A watch (devtools/watches.h): of a variable from the debug info when it has a path, else of a
// linker map name when it has one, else of size bytes at an address.
typedef struct MemoryWatch {
    uint16_t address = 0;
    std::string name;
    bool by_address = false;
    bool word = false;
    // A variable at a fixed address, or a member or element of one: "g_well.Blocks[2][3].Timer".
    std::string path;
    // How many bytes, for a watch by address.
    uint32_t size = 1;
    //not persisted below:
    bool linked = false; //flag for whether the var name has been searched and refreshed
    bool linkFailed = false;
} MemoryWatch;

class GameConfig {
public:
    GameConfig(const char* path);
    void Save();
    void UpdateAllPatches(uint8_t* romdata);
    std::vector<BinFileBinding> bin_bindings;
    std::vector<MemoryWatch> watch_locations;
private:
    std::string cfg_path;
};
