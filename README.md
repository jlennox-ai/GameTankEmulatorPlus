# GameTank Emulator Plus

A fork of [clydeshaffer/GameTankEmulator](https://github.com/clydeshaffer/GameTankEmulator) with more debugging tools. See that repo for how to build and use the emulator.

![The emulator with its toolbar](docs/main-window.png)

## What's new

### v1.1

On upstream as of December 2026 (`fe1fff3`).

- **Memory browser changes**: Hovering now shows the underlying data structure owned by the memory address, with pointer dereferencing. Added a "goto" box with history preservation. [screenshot](docs/memory-browser.png)
- **Watches changes**: Added watch by variable name, struct expansion, pointer dereferencing. Can be added by right clicking in either memory viewer. Automatically saved/loaded. [screenshot](docs/memory-watcher.png)
- **Break on uninitialized memory reads toggle** (Tools menu): reading any RAM that has not been written to will cause a debugger break when enabled.
- **Debugger**: The Memory button shows a memory pane at the window's right, and clicking a variable in the Source tab jumps to it. [screenshot](docs/debugger-memory-deref.png)
- **VRAM viewer**: a resizable window with zoom and a grid over each bank's quadrants. [screenshot](docs/vram-viewer.png)
- **Profiler**: a Call Tree tab with each function's self and total time. Start and Stop record a deep profile of any length. [screenshot](docs/profiler.png)
- **Tools > Display Screen Sides** shows or hides the stretched margins beside the screen.
- From upstream: no audio pop when starting or quitting, a fix for a crash when closing a tool window from the menu bar, and text boxes no longer drive the game controls.

### v1.0

On upstream as of November 2026 (`1caf09e`).

- **Source-level debugging**: Step src, Step over and Step out step by C source line, and run through interrupts.
- **Variable hovers**: hover a variable in the Source tab to see its value. Structs, pointers, enums, bit-fields and array indexes (`g_well.Blocks[y][x]`) all work. Click one to show it in the memory browser. This needs a `variables.dbg` next to the ROM, written from the build's DWARF info.
- **Breakpoints**: click the Source tab's margin to set one. Each one stays on its source line through edits and rebuilds. Click a breakpoint in the list to jump to its code.
- **Memory browser**: go to an address or symbol (Ctrl+G), select and copy bytes, and see the hovered byte's address and binary in a status bar. It remembers where it was scrolled.
- **Save states**: F4 saves, F5 loads (one slot, `<rom>.state`).
- **Ctrl+R** reloads the ROM and its debug files, so a rebuild shows up in the open emulator.
- **Space/Pause** pauses and resumes.
- **Menu bar and toolbar** are always shown.
- **Tool windows** resize and remember their size and position.
- Debug files (`out.map`, `sourcemap.dbg`) are found next to the ROM as well as in `../build`.

<table>
  <tr>
    <td width="50%" valign="top"><a href="docs/debugger.png"><img src="docs/debugger.png" width="420" alt="The debugger stopped at a breakpoint, hovering a variable"></a><br>Debugger: a variable hover</td>
    <td width="50%" valign="top"><a href="docs/debugger-memory-deref.png"><img src="docs/debugger-memory-deref.png" width="420" alt="The memory browser beside the debugger, hovering g_mutation_list: each pointer is named by what it points at, and the hovered one is followed"></a><br>Debugger's memory pane: pointers followed</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><a href="docs/memory-watcher.png"><img src="docs/memory-watcher.png" width="420" alt="The Watch tab over the debugger: a member, a null pointer, a struct and an array element watched and opened, with the watched bytes underlined in the debugger's memory pane"></a><br>Watches</td>
    <td width="50%" valign="top"><a href="docs/memory-browser.png"><img src="docs/memory-browser.png" width="420" alt="The memory browser hovering a struct"></a><br>Memory browser</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><a href="docs/vram-viewer.png"><img src="docs/vram-viewer.png" width="420" alt="The VRAM viewer at 2x zoom with the quadrant grid: both framebuffers and the graphics RAM banks; banks the game hasn't written show random power-on contents"></a><br>VRAM viewer</td>
    <td width="50%" valign="top"><a href="docs/profiler.png"><img src="docs/profiler.png" width="420" alt="The profiler's Call Tree: each function's calls, self time and total time, opened down through update_well"></a><br>Profiler: Call Tree</td>
  </tr>
</table>

If you are using [game-tankllvm-mos](https://github.com/jlennox-ai/gametank-llvm-mos), a function may need to be marked with `DEBUG_FUNCTION` for all variables to show.

🤖 These enhancements are AI created.
