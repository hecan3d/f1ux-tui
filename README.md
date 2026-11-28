# f1ux-tui

Fast, zero-dependency C++20 terminal IDE for the **F1ux** programming language.

## Features

- **3-Pane Industrial Dark Layout:**
  - **Project Tree** (`20%` width): browse `.f1x`, `.f1xh`, `project.f1xproj`, create (`n`), rename (`r`/`F2`), delete (`d`/`Del`).
  - **Code Editor** (`80%` width, `75%` height): line numbers, current line highlight, 4-space smart indentation (`Tab`, `Enter` after `:`, 4-space `Backspace`), **F1ux v1.1** syntax highlighting (keywords, types, stdlib modules/builtins, `#` comments, `"..."` and `"""..."""` strings, numeric suffixes like `_u8`/`_i32`, `@attributes`).
  - **Terminal & Diagnostics** (`25%` height): compiler `stdout`/`stderr` output with inline error markers.
- **Compiler CLI Integration:**
  - `Ctrl+S` — Save & run `f1ux check <file>` (highlights error lines)
  - `F5` — Save & run `f1ux run`
  - `F6` — `f1ux build --release`
  - `F7` — `f1ux bench <file>`
  - `Ctrl+B` — Toggle project tree
  - `F1` — Cycle pane focus
  - `Ctrl+Q` — Quit (prompts if unsaved)

## Quick Install

**Linux / macOS:**
```sh
curl -fsSL https://raw.githubusercontent.com/hecan3d/f1ux-tui/main/install.sh | sh
```

**Windows (PowerShell):**
```powershell
irm https://raw.githubusercontent.com/hecan3d/f1ux-tui/main/install.ps1 | iex
```

## Build

```sh
cmake -S . -B build
cmake --build build --config Release
```
