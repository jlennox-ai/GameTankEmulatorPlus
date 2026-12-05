#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// The variables in a build's variables.dbg (written from its DWARF debug info by the
// project's tools/llvm_variables.py): which are in scope at a PC, where each one is there (a
// register, the compiler's zero-page registers, the C stack, an address, or a constant), and
// how to show its value with its type. Used by the code stepper's source view.
class VariableMap {
public:
    struct Registers {
        uint8_t a;
        uint8_t x;
        uint8_t y;
    };
    // Reads emulated memory without side effects.
    typedef std::function<uint8_t(uint16_t)> MemoryReader;
    // One step of a hovered expression: the separator before the name ('\0' for the variable
    // itself, '.' for a member, '>' for "->", '[' for an index), and the name (an index's text).
    typedef std::vector<std::pair<char, std::string>> Chain;

    static VariableMap* singleton;

    explicit VariableMap(const std::string& path);

    // Whether name is a variable (local, parameter or global) in scope at pc.
    bool IsVisible(const std::string& name, uint16_t pc) const;
    // The chain's value at pc, for a tooltip: "<expression> = <value>  <type>, <where>", with a
    // struct's fields on the lines after. Empty if the chain's first name isn't in scope.
    std::string Describe(const Chain& chain, uint16_t pc, const Registers& registers, const MemoryReader& read) const;
    // Where the chain's value is in memory at pc: its address and size in bytes. False if it
    // isn't in scope, or isn't in memory (a register, a bit-field, optimized out).
    bool Locate(const Chain& chain, uint16_t pc, const Registers& registers, const MemoryReader& read,
        uint16_t& address, uint32_t& size) const;
    // An array index's value at pc: a number (decimal, or hex with 0x) or a variable in scope.
    // False for anything else (an expression, a macro).
    bool ResolveIndex(const std::string& text, uint16_t pc, const Registers& registers, const MemoryReader& read,
        int64_t& index) const;

    // What a byte of memory is, by the variables at fixed addresses (globals and static locals,
    // including ones the optimizer split into pieces at different addresses), for the memory
    // browser: the innermost part of one it's in, and the struct around that.
    struct MemoryOwner {
        // The innermost variable, member or element the byte is in: "g_well.Blocks[2][3].Timer".
        // Bit-fields sharing the byte are all named: "g_well.Blocks[2][3] (State, Color)".
        std::string part;
        // The innermost struct around it, or the part itself when it's in none.
        std::string container;
        std::string containerType;
        // Where the container is: "$0200-$0233", or that the optimizer spread it out.
        std::string containerWhere;
        // The container's value a line at a time, each marked when it's (in) the part.
        std::vector<std::pair<std::string, bool>> lines;
        // Which bytes of the variable they are, for ByteRole.
        size_t variable = 0;
        uint32_t containerOffset = 0;
        uint32_t containerSize = 0;
        uint32_t partOffset = 0;
        uint32_t partSize = 0;
    };
    // False if no variable at a fixed address covers the byte.
    bool FindOwner(uint16_t address, const MemoryReader& read, MemoryOwner& owner) const;
    enum class ByteRole { None, Container, Part };
    // What another byte is to an owner found by FindOwner: in its part, elsewhere in its
    // container, or neither.
    ByteRole RoleOf(const MemoryOwner& owner, uint16_t address) const;

    // A row of the memory browser's Variables and Watch tabs: a variable at a fixed address, a
    // member or element somewhere inside one, or what a pointer among those points at.
    struct Node {
        // The whole expression, "g_well.Blocks[2][3].Timer": what a watch of it is saved as.
        // Variables that share a name (static locals) are told apart as "name#2", "name#3".
        std::string path;
        // The row's own name: "g_well", "Timer", "[3]".
        std::string label;
        std::string typeName;
        // Whether it has members or elements to open into.
        bool expandable = false;
        // Which variable it's in, and which of its bits it is.
        size_t variable = 0;
        uint32_t type = 0;
        uint32_t bitOffset = 0; // from the variable's start
        uint32_t bitSize = 0;   // 0: whole bytes
        // Part of a multi-dimensional array: the dimensions left under it (type is the element's).
        std::vector<uint32_t> arrayCounts;
        // -1: it's in its variable (variable and bitOffset say where). Otherwise it's what a
        // pointer points at, or a part of that: the memory from this address on, bitOffset into
        // it. That's no variable's, so it can't be watched, and its path ("p->Color") can't be
        // found again with FindNode.
        int32_t targetAddress = -1;
    };
    // The variables at fixed addresses, by name.
    const std::vector<Node>& RootNodes() const { return rootNodes; }
    // How many members a node has, or elements (in the first of an array's dimensions). A
    // pointer's are what it points at: a struct's members, or else that one thing.
    uint32_t ChildCount(const Node& node) const;
    // The first of them, up to limit. A pointer's are found from where it points now (by read):
    // a struct's members ("p->Color"), or else the one thing ("*p"); none while it's null or
    // isn't in memory.
    std::vector<Node> ChildNodes(const Node& node, uint32_t limit, const MemoryReader& read) const;
    // The node a path names. False when there's none: this build has no such variable.
    bool FindNode(const std::string& path, Node& node) const;
    // From a variable down to the innermost part of it with this byte of memory: the variable
    // first. Bit-fields that share the byte are all at the end. Empty: no variable has it.
    std::vector<Node> NodesAt(uint16_t address) const;
    // Whether a variable at a fixed address (a global or static local) has the byte.
    bool IsStaticVariableByte(uint16_t address) const {
        return !byteOwners.empty() && (byteOwners[address].first >= 0);
    }
    // Its value in one line: NOT_IN_MEMORY when the optimizer keeps it elsewhere.
    std::string NodeValue(const Node& node, const MemoryReader& read) const;
    static constexpr const char* NOT_IN_MEMORY = "(not in memory)";
    // Where it is: "$0200-$0233", or that the optimizer spread it out.
    std::string NodeWhere(const Node& node) const;
    // The runs of memory it's in: each an address and a count of bytes.
    std::vector<std::pair<uint16_t, uint32_t>> NodeMemory(const Node& node) const;

    // What a byte of memory is, to name it in a message: the innermost part of a variable at a
    // fixed address it's in ("g_well.Blocks[2][3].Timer"), or else of a local or parameter in
    // scope at pc that's in memory there ("local block.Color"). Empty when neither has it, which
    // includes a local in a static stack frame (the build doesn't say where those are).
    std::string NameOfByte(uint16_t address, uint16_t pc, const Registers& registers, const MemoryReader& read) const;

private:
    struct Member {
        std::string name;
        uint32_t type;
        uint32_t bitOffset; // from the start of the struct
        uint32_t bitSize;   // 0: not a bit-field
    };
    struct Type {
        std::string kind; // base, pointer, typedef, struct, union, enum, array, function
        std::string name;
        uint32_t size = 0;
        uint32_t target = 0; // pointer, typedef, enum (underlying), array (element); 0: none
        std::string encoding;
        std::vector<Member> members;
        std::vector<std::pair<int64_t, std::string>> enumerators;
        std::vector<uint32_t> counts; // array dimensions
    };
    struct Location {
        uint32_t low;
        uint32_t high;
        std::vector<std::string> operations;
    };
    struct Variable {
        std::string name;
        uint32_t type;
        uint32_t scope;
        std::vector<Location> locations;
    };
    struct Scope {
        uint32_t parent;
        std::vector<std::pair<uint32_t, uint32_t>> ranges;
    };
    // A run of a variable's bytes in memory: the whole variable, or one piece of one the
    // optimizer split up.
    struct MemoryPiece {
        uint16_t address;
        uint32_t size;
        uint32_t offset; // into the variable
    };
    // A value read for display: its bytes (little-endian), and its address when it's in memory.
    struct Value {
        bool available = false;
        std::vector<uint8_t> bytes;
        int32_t address = -1;
        std::string where;
        // Each run of its bytes that's in memory (all of it when address is set).
        std::vector<MemoryPiece> memory;
    };

    // A chain followed from its variable through its members.
    struct ChainValue {
        std::string expression; // the chain as C: "block->Color"
        std::string error;      // why it has no value (starting with the line break or spacing to show it with)
        Value value;
        uint32_t type = 0;
        // Part of a multi-dimensional array: its dimensions left (type is the element type).
        std::vector<uint32_t> arrayCounts;
        std::string where;
    };

    // One step down into a fixed-address variable: the variable itself, one of its structs'
    // members, or one of its arrays' elements.
    struct Level {
        std::string path;    // "g_well.Blocks[2][3]"
        uint32_t type;       // 0: bit-fields (or a union's members) sharing a byte, named in path
        uint32_t start;      // offset into the variable
        uint32_t size;
        int64_t index = -1;  // an array's element: which, counting through every dimension
    };

    // A value on lines of its own (a struct a member a line), or in one line, shorter (numbers
    // without their hex, pointers named but not followed when they can be).
    enum class Layout { Lines, OneLine };

    // Each fixed-address variable's pieces in memory, by variable index (empty: not one).
    std::unordered_map<size_t, std::vector<MemoryPiece>> memoryPieces;
    // Each byte of memory's variable (index, or -1) and offset into it, for the memory browser.
    std::vector<std::pair<int32_t, uint32_t>> byteOwners;

    // The Variables tab's rows: the fixed-address variables, by name and then address.
    std::vector<Node> rootNodes;
    // An array's element type and dimensions, when the node is one (or the rest of one).
    bool ArrayShape(const Node& node, uint32_t& element, std::vector<uint32_t>& counts) const;
    // How many bytes it's in (all of those a bit-field touches).
    uint32_t NodeSize(const Node& node) const;
    // Its bytes, and whether all of them are in memory.
    std::vector<uint8_t> NodeBytes(const Node& node, const MemoryReader& read, bool& inMemory) const;
    // The type a pointer node points at, when that's something to show: 0 when the node isn't a
    // pointer, or points at void or a function.
    uint32_t PointeeType(const Node& node) const;
    bool IsExpandable(const Node& node) const;
    // False when the parent isn't an array, or has no such element.
    bool ElementNode(const Node& parent, uint32_t index, Node& child) const;
    Node MemberNode(const Node& parent, const Member& member) const;

    uint16_t registerBase = 0;
    std::unordered_map<uint32_t, Type> types;
    std::unordered_map<uint32_t, Scope> scopes;
    std::vector<Variable> variables;

    const Variable* Find(const std::string& name, uint16_t pc) const;
    // False if the chain's first name isn't in scope at pc.
    bool Follow(const Chain& chain, uint16_t pc, const Registers& registers, const MemoryReader& read, ChainValue& result) const;
    bool InScope(uint32_t scope, uint16_t pc, int& depth) const;
    const Type* Resolve(uint32_t type) const;
    uint32_t SizeOf(uint32_t type) const;
    std::string TypeName(uint32_t type) const;
    std::string ArrayTypeName(uint32_t element, const std::vector<uint32_t>& counts) const;
    // An array's value: its numbers in a row when there are few ("{ 1, 2, 3 }"), or else a line
    // an element, the first few; in one line, how many there are.
    std::string FormatArray(uint32_t element, const std::vector<uint32_t>& counts, const std::vector<uint8_t>& bytes,
        const MemoryReader& read, int depth, Layout layout) const;
    // An array's elements a line each ("[2][3] = value"), indented to depth: the first few, or
    // (focus >= 0) those around the focus element, which is in full and marked. Lines say how
    // many more there are before and after.
    std::vector<std::pair<std::string, bool>> ElementLines(uint32_t element, const std::vector<uint32_t>& counts,
        const std::vector<uint8_t>& bytes, const MemoryReader& read, int64_t focus, int depth) const;
    // From a fixed-address variable down to the innermost part of it with the byte at offset:
    // the variable first.
    std::vector<Level> Descend(size_t variable, uint32_t offset) const;
    // What a pointer to type at address points at, by the fixed-address variables:
    // "g_well.Blocks[2][3]". Empty if it's none of theirs, or not the start of something of type.
    std::string NameAt(uint16_t address, uint32_t type) const;
    // The members of a struct that take up its byte at offset (several when bit-fields share it,
    // or in a union).
    std::vector<const Member*> MembersAt(const Type& structType, uint32_t offset) const;
    // A fixed-address variable's bytes at offset (0 where a byte isn't in memory: optimized into
    // a computed value), and which were in memory.
    std::vector<uint8_t> ReadPieces(size_t variable, uint32_t offset, uint32_t size, const MemoryReader& read,
        std::vector<bool>& inMemory) const;
    // Where the bytes at offset are: "$0200-$0233", or that they're spread out, or not in memory.
    std::string PiecesWhere(size_t variable, uint32_t offset, uint32_t size) const;
    Value Evaluate(const Variable& variable, uint16_t pc, const Registers& registers, const MemoryReader& read) const;
    int64_t RegisterValue(const std::string& name, const Registers& registers, const MemoryReader& read) const;
    std::vector<uint8_t> RegisterBytes(const std::string& name, uint32_t size, const Registers& registers, const MemoryReader& read) const;
    std::string Format(uint32_t type, const std::vector<uint8_t>& bytes, const MemoryReader& read, int depth,
        Layout layout = Layout::Lines) const;
};
