```
    .-------.
   /  x   x  \
  |     ^     |
   \  '---'  /
    '-------'
```

# LomoLabs DeadPixel

A small interactive terminal photo editor. Live-adjust a photo with an ordered
filter stack and see the result in the terminal using the Kitty graphics
protocol. Part of the Lomo Labs family (with Film Roll).

- Language: **C++17** (a C-family language; required for the OpenCV C++ API
  and ncurses)
- Image work: OpenCV (`core`, `imgcodecs`, `imgproc`)
- Terminal UI: ncurses + Kitty graphics protocol
- Status: ordered non-destructive filter stack with vim-style controls

## Current state

A project opens with an **empty filter stack** and an immutable source image.
Every render starts from the original and applies filters sequentially in
stack order, so edits are non-destructive and order matters.

Initial filters (each stacks independently, with a display bar and value):

| filter | range | default | effect |
|---|---|---|---|
| red gain | 0–200% | 100% | red channel gain |
| green gain | 0–200% | 100% | green channel gain |
| blue gain | 0–200% | 100% | blue channel gain |
| grayscale | 0–100% | 100% | blend toward Rec.601 luminance |
| noise | 0–100% | 50% | deterministic monochrome grain |

On startup a splash screen shows the Dead Pixel logo and the
`LomoLabs DeadPixel` brand (press any key to continue). The brand also stays
visible in the side-pane title.

### Controls (vim-style)

- `j` / `k` or down/up — move selection down/up the filter stack
- `h` / `l` or left/right — decrease/increase selected filter's value (step 5)
- `a` — open the add-filter picker, then press:
  - `r` red gain, `g` green gain, `b` blue gain, `s` grayscale, `n` noise
  - `Esc` cancels
- `d` — delete selected filter and yank it into the register
- `y` — yank selected filter
- `p` / `P` — paste after / before selection
- `J` / `K` — move selected filter down / up in the stack
- `u` — undo; `Ctrl-r` — redo (filter-stack snapshots)
- `s` — save full-res PNG as `<name>_dead_pixel.png`
- `S` — save as (prompts for a path; see below)
- `Esc` — cancel picker / clear status
- `q` — quit

### Saving and the Save-as guide

Both save commands render the full-resolution original through the current
filter stack and write a PNG.

- `s` automatically saves next to the source image as
  `<source_stem>_dead_pixel.png` and reports the exact path in the status bar.
- `S` opens a `Save as PNG` prompt. The prompt itself shows the rules:
  - Type a **relative path** (for example `edited.png` or `out/shot.png`) to
    save from the folder where `dead_pixel` was launched.
  - Type an **absolute path** (starts with `/`, for example
    `/home/you/photos/edited.png`) to save elsewhere.
  - If you omit the extension (`edited`), `.png` is added automatically.
  - Only `.png` output is supported. A different extension (such as `.jpg`)
    is rejected with a clear error and nothing is written.
  - The destination folder must already exist.
  - Spaces in names are allowed; the path is passed directly to the writer.
  - Existing files with the same path are overwritten.
  - `Enter` saves, `Esc` cancels. Both success and failure reasons appear in
    the status bar.

### Layout

- **side pane** — `LomoLabs DeadPixel` title + ordered filter stack
- **main area** — live preview (downscaled render for speed)
- **bottom bar** — filename, dimensions, selected filter, key bindings,
  picker prompt, and status message

## Layout

```
dead_pixel/
  AGENTS.md          agent instructions for this repo
  src/
    filter_stack.*   variant-based filter parameter structs + stack type
    editor.*         selection, yank register, undo/redo stack snapshots
    renderer.*       immutable source image + non-destructive stack render
    ui.*             ncurses panes, splash, key handling, Kitty image output
    main.*           wiring + event loop + save/save-as
  CMakeLists.txt
  references/        old scratch code (untracked)
```

## Architecture rule

- **UI never touches image pixels.** It displays the filter stack and picture
  data, reads keys, and edits editor state.
- **Renderer** owns pixels: reads the filter stack, applies filters in order,
  returns a fresh `cv::Mat`, encodes PNG. Kitty escape output is emitted by the
  terminal UI layer.
- The original image is kept immutable; every render starts from it.
- Undo/redo snapshots only filter-stack state, never pixel buffers.
- Stack items are `std::variant` POD filter structs in a `std::vector`; order
  is the vector index.

## Build

Needs OpenCV (core, imgcodecs, imgproc) and ncurses.

```sh
cmake -S . -B build
cmake --build build
```

## Run

Run inside a Kitty-compatible terminal (at least 64 columns × 14 rows):

```sh
./build/dead_pixel path/to/photo.jpg
```

## Roadmap

- [x] Refactor flat adjustments into an ordered filter stack with an empty
      starting stack
- [x] Vim-style keys: add (`a`), select (`j`/`k`), adjust (`h`/`l`),
      delete/yank (`d`/`y`), paste (`p`/`P`), reorder (`J`/`K`), undo/redo
- [x] Side filter list + bottom keybind/picture-data bar
- [x] Display `LomoLabs DeadPixel` and startup logo art
- [x] Undo/redo via filter-stack snapshots
- [x] Save-as path prompt / configurable output
- [ ] More filters (brightness, contrast, saturation, crop, etc.)
- [ ] Terminal resize handling
- [ ] Presets / CLI flags
