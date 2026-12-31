# AGENTS.md — dead_pixel

## Root boundary (hard rule)

This repository root (`dead_pixel/`) is the entire world you may touch.

- Never read, write, list, or execute anything outside `dead_pixel/`.
- No absolute paths outside root, no `..` traversal, no `~`, no `/tmp`, no `/etc`.
- Shell cwd is always `dead_pixel/`. Do not `cd` out of it.
- If a task seems to need a file outside `dead_pixel/`, stop and ask the owner.

## What this repo is

**Dead Pixel** (display name **LomoLabs DeadPixel**) is an interactive terminal
photo editor. It is a general-purpose editor, not the lomo batch tool. Its
sibling product is `film_roll` (display name **LomoLabs Film Roll**); the two
share the Lomo Labs brand only — no shared repo, no shared code.

- Language: C++17 (a C-family language; required for OpenCV and ncurses)
- Image processing: OpenCV (`core`, `imgcodecs`, `imgproc`)
- Terminal UI: ncurses
- Image preview: Kitty graphics protocol (`ESC_G ... ESC\`), not iTerm OSC 1337
- Build: CMake

## Current state

Working first-pass skeleton:

- `src/adjustments.*` — flat `Adjustments` struct: red/green/blue gains
  (0–200%), grayscale (0–100), noise (0–100)
- `src/renderer.*` — immutable source image, non-destructive render, PNG
  encode/save
- `src/ui.*` — ncurses panes, slider drawing, key handling, chunked Kitty
  image output
- `src/main.cpp` — wiring and event loop

This is the starting point. The owner wants the project to grow into the
filter-stack design below; do not treat the flat `Adjustments` sliders as the
final architecture.

## Target design (owner requirements)

- The UI must display the brand text **`LomoLabs DeadPixel`** somewhere.
- On startup, show the Dead Pixel logo characters/ASCII art (art TBD; current
  README has a placeholder).
- Start a project with an **empty filter list**. The original image stays
  immutable; all edits are non-destructive.
- Filters form an **ordered stack**: each added filter stacks on top of the
  previous ones and is applied sequentially. Order matters because image
  operations are not commutative.
- Filters can be added, rearranged, deleted, and duplicated.
- **Vim motions wherever reasonable.** Planned/expected semantics:
  - `j` / `k` — move selection down/up the filter list
  - `h` / `l` — decrease/increase the selected filter's strength/parameter
  - `a` — add a filter
  - `d` — delete the selected filter and yank/copy it into a register so it
    can be pasted elsewhere
  - `y` — yank/copy the selected filter
  - `p` / `P` — paste after / before the selection
  - `u` — undo (and redo key, likely `Ctrl-r`)
  - `s` / `S` — save / save as
  - `q` — quit
  - Reordering keys are TBD (likely `J` / `K` in vim spirit)
  - Exact keymap may evolve; preserve vim semantics and document changes in
    the README.
- Screen layout:
  - **side pane** — filter list/stack
  - **main area** — live image preview
  - **bottom bar** — key bindings and picture data (filename, dimensions,
    selected filter, status, etc.)
- Initial filters to support: simple RGB settings, grayscale slider, noise
  slider. More adjustments can follow (brightness, contrast, etc.).

## Architecture rules

- **UI never touches image pixels.** UI displays the filter stack, reads
  input, and edits filter-stack data.
- **Renderer owns pixels.** It reads the filter stack, produces the rendered
  image, encodes PNG, and provides preview data. Kitty terminal output belongs
  to the UI/terminal renderer layer.
- Each filter is a small parameter struct/type with no destructive image
  state. Represent stack items with `std::variant` (or equivalent); order is
  the vector index, not struct layout.
- Undo/redo snapshots filter-stack state, not pixel buffers.
- Presets/recipes are serialized filter stacks.
- Keep the original image immutable; render from it each time.

## File and directory naming

- Use lowercase `snake_case` (`word_word`) for all file and directory names.
- Never use spaces in file or directory names.
- Do not use hyphens as word separators; use `_` instead (not kebab-case).
- Hyphens are allowed only when grammatically part of a compound term or
  required by a tool/vendor identifier. Never use them as generic separators.
- Established uppercase names (`README.md`, `AGENTS.md`, `*_TEMPLATE.md`)
  follow the same underscore rule.
- This applies to all new dead_pixel files and directories.

## Build and run

```sh
cmake -S . -B build
cmake --build build
./build/dead_pixel path/to/photo.jpg
```

Run inside a Kitty-compatible terminal to see the image preview.

## Working style

- Do not run `git push`, `git commit --amend`, or rewrite history without
  asking.
- Do not read or write outside this repository; ask the owner if a task seems
  to need something outside `dead_pixel/`.
