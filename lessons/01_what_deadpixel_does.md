---
project: deadpixel
lesson: 01
title: What DeadPixel Does and Architecture Overview
topics: [non_destructive_editing, modular_architecture, terminal_ui, cpp17]
status: unread
updated: 2027-01-01
---

# Lesson 01: What DeadPixel Does and Architecture Overview

## Goal

Understand what LomoLabs DeadPixel does, how its major modules fit together,
and why the code keeps UI, editing state, and pixel rendering separate.

## Big picture

DeadPixel is a terminal photo editor. A photo is opened once as an immutable
source image. The user builds an ordered stack of filters and an optional
geometry transform (crop, rotate, flip, straighten). Every preview and every
save starts from the original source, applies the geometry, then applies each
enabled filter in stack order.

The UI shows the filter list and image preview in separate ncurses panes. The
preview is rendered to a small PNG, base64-encoded, and drawn in the terminal
using the Kitty graphics protocol. The same pipeline renders full-resolution
output when saving.

## Key terms

- **Source image** — the original `cv::Mat` loaded from disk. It is never
  modified after loading.
- **Filter stack** — an ordered list of filter entries. Order matters because
  image operations do not commute.
- **Geometry transform** — crop/rotate/flip/straighten settings stored as data,
  separate from the filter stack.
- **Preview render** — a downscaled render sized to fit the terminal preview
  pane for live editing.
- **Kitty graphics protocol** — terminal escape sequence protocol used to show
  PNG images in Kitty-compatible terminals.

## Diagram

```text
                  ┌──────────────────────────────┐
                  │            main              │
                  │ CLI parsing, event loop,     │
                  │ save/command handling        │
                  └──────────────┬───────────────┘
                                 │
          ┌──────────────────────┼──────────────────────┐
          ▼                      ▼                      ▼
   ┌────────────┐         ┌────────────┐         ┌────────────┐
   │     ui     │────────►│   editor   │────────►│  renderer  │
   │ ncurses,   │  keys   │ stack +    │  state  │ immutable  │
   │ modals,    │◄────────│ transform  │         │ source +   │
   │ Kitty I/O  │ events  │ undo/redo  │         │ render     │
   └────────────┘         └─────┬──────┘         └─────┬──────┘
                                │                      │
                          ┌─────▼─────┐          ┌─────▼─────┐
                          │filter_stack│          │transform  │
                          │variant data│          │geometry   │
                          └───────────┘          └───────────┘
```

## How it works in this project

- [`src/main.cpp`](../src/main.cpp) wires everything together: parses CLI
  options, loads the source image, runs the event loop, handles save/save-as
  and command mode, and refreshes the preview.
- [`src/ui.cpp`](../src/ui.cpp) owns ncurses windows, themes, modal pickers,
  path prompts, key reading, and Kitty graphics output.
- [`src/editor.cpp`](../src/editor.cpp) is the editable document state: filter
  stack, selection, clipboard, geometry transform, undo/redo snapshots, and
  preview bypass. It never touches pixels.
- [`src/renderer.cpp`](../src/renderer.cpp) owns image pixels: loads the source
  image, applies geometry and enabled filters, caches preview base/transform
  stages, encodes PNG previews, and saves output images.
- [`src/filter_stack.cpp`](../src/filter_stack.cpp) defines the filter types
  and their metadata (names, categories, ranges, defaults, descriptions).
- [`src/transform.hpp`](../src/transform.hpp) defines the non-destructive
  geometry data and identity check.
- [`src/recipe.cpp`](../src/recipe.cpp) serializes and parses filter stacks as
  text recipes.
- [`src/theme.cpp`](../src/theme.cpp) defines the xterm-256 palettes and saved
  theme setting.

The project README ([`README.md`](../README.md)) describes the user-facing
features, controls, CLI flags, build steps, and release packaging.

## Why we chose it / tradeoffs

- **UI never touches pixels:** keeping ncurses/input code away from OpenCV
  image data makes the renderer testable and the UI easier to change.
- **Non-destructive state:** storing filter parameters and geometry instead of
  edited pixels means previews can restart from the original at any time and
  undo snapshots are small.
- **Ordered stack:** a vector of filter entries directly models "apply these in
  order", which is the core mental model of the editor.
- **Separate geometry transform:** crop/rotate/flip straighten change image
  dimensions and aspect, unlike per-pixel filters; keeping them separate avoids
  special cases in the filter stack.
- **Terminal choice:** ncurses handles text layout and input; Kitty's graphics
  protocol handles images. The two protocols compose through careful cursor
  handling rather than a single GUI toolkit.

## Common gotchas

- The preview is not the source: it is downscaled before filters for speed.
  Saving renders at full resolution.
- Filter order is the vector index. Reordering can visibly change the result.
- The original image is kept immutable; every render starts from it.
- `ui_handle_key()` changes `Editor` state and returns an event for `main`;
  `main` performs I/O and rendering. Do not move pixel work into the UI layer.
- DeadPixel needs a Kitty-compatible terminal for image output; plain ncurses
  terminals still show the text UI but not the splash/preview images.

## Check yourself

- Which module owns the source image, and which module owns filter parameters?
- Why is geometry kept separate from the filter stack?
- What happens to the original image when a filter is changed?
- Where does Kitty graphics output belong, and why not in the renderer?

## Optional hands-on

Open `src/main.cpp` and follow the `UiEvent::Changed` path after a key press:
from `ui_read_key()` through `ui_handle_key()`, preview rendering, and
`ui_show_preview()`. Then run `./build/deadpixel --list-filters` to see how the
filter_stack metadata is exposed without starting the UI.
