---
project: deadpixel
lesson: 07
title: Ncurses UI and Kitty Graphics
topics: [ncurses, terminal_ui, kitty_graphics_protocol, modal_ui, event_handling]
status: unread
updated: 2027-01-01
---

# Lesson 07: Ncurses UI and Kitty Graphics

## Goal

Understand how DeadPixel lays out its four-pane ncurses interface, routes key
input through modal modes, and displays PNG images through the Kitty graphics
protocol without confusing ncurses into losing cursor state.

## Big picture

The interface has two rendering technologies working together:

- **ncurses** draws text: boxes, labels, the filter stack with slider bars,
  help, prompts, and status messages.
- **Kitty graphics protocol** draws images: the startup logo and the photo
  preview. The image bytes are PNG-encoded, base64-encoded, and sent as terminal
  escape sequences.

The screen is a four-box layout: filter list (top-left), compact keys
(bottom-left), preview (top-right), and details/prompts (bottom-right). The
terminal must be at least 68 columns × 16 rows. The UI is immediate in the sense
that `ui_draw_panes()` redraws the current `Editor` and `PictureInfo` state, and
modal state lives in UI-level variables (`modal_mode`, indices, prompt buffers).

## Key terms

- **ncurses window** — a rectangular drawing surface (`WINDOW*`) for a pane or
  modal box.
- **Kitty graphics protocol** — terminal escape protocol for sending images with
  `ESC_G` sequences, including chunked base64 data.
- **Placement/delete** — Kitty commands to draw an image at the cursor or remove
  previous images; DeadPixel deletes previous placements before drawing a new
  preview.
- **Modal mode** — UI state where keys belong to a picker, help, save format,
  crop editing, or prompt instead of normal editor control.
- **`UiEvent` / `UiAction`** — return value from `ui_handle_key()` telling
  `main.cpp` whether to redraw, re-render, save, prompt, or quit.

## Diagram

```text
terminal
├── top-left: filter list         top-right: preview
│    (or modal picker/help)        (Kitty PNG image)
│
├── bottom-left: key hints         bottom-right: details/prompts
│
└── bottom: status text inside Details box

key press ──► ui_handle_key() ──► Editor method / modal state
                    │
                    └── UiAction event ──► main.cpp
                                             │
                          Changed ──► redraw panes + render/encode PNG
                                             │
                                      ui_show_preview() ──► ESC_G output
```

## How it works in this project

### Initialization and layout

`ui_init()` (in [`src/ui.cpp`](../src/ui.cpp)) sets up ncurses, checks the
terminal size (minimum 68 columns × 16 rows), configures theme color pairs,
and creates the pane windows. `ui_resize()` recalculates the layout after
terminal resize events; if the terminal is too small, the UI reports it and
keeps the previous usable layout where possible.

The side pane has a fixed width (the preview area starts after it). The detail
box shows picture info, the selected filter description, geometry summary,
status messages, and prompts. `ui_draw_panes()` composes `draw_side_pane()`,
`draw_keys_box()`, and `draw_details_box()`.

### Drawing the filter list

`draw_side_pane()` renders the **LomoLabs DeadPixel** brand and the ordered
stack. Each row shows a selection marker, enabled/disabled state, name, a
slider bar (`slider_bar(value, min, max)`), and numeric value. Add-filter and
save-format modals replace the side pane content while active; the highlighted
row uses the theme's selected background.

### Modal key handling

`ui_handle_key()` is a state machine over `ModalMode`:

| Mode | Keys | Result |
| --- | --- | --- |
| `None` | Normal vim-style keys | Mutate `Editor` or open a modal |
| `AddFilter` | `j`/`k` move, Enter/`l` open category/add, `h`/Esc back | Choose a `FilterKind`, call `editor.add_filter()` |
| `SaveFormat` | `j`/`k`, Enter | Return `Save`/`SaveAs` action or enter `SaveQuality` |
| `SaveQuality` | `h`/`l` ±5, `H`/`L` ±1, Enter/Esc | Return Save/SaveAs with quality or cancel |
| `Help` | `j`/`k` scroll, Esc close, `:` command | Redraw or return `Command` |
| `Crop` | crop movement/resize/aspect/straighten/rotate/flip | Update transform session; Enter commits, Esc cancels |

Prompt input for paths, save-as, and commands is handled by dedicated ncurses
functions (`ui_prompt_save_path()`, `ui_prompt_open_path()`,
`ui_prompt_command()`, `ui_confirm_overwrite()`). Tab path completion is
implemented in UI code against the filesystem. Modal highlights tint only the
active box foreground/border using theme accent or alert colors.

### Encoding and sending Kitty images

`base64_encode()` converts PNG bytes to base64. `append_kitty_image()` writes
one or more `ESC_G` chunks (4096 base64 bytes per chunk) with:

- `f=100` (PNG format)
- `a=T` (transmit and display)
- `q=2` (quiet response)
- `C=1` (do not move the cursor)
- `c=<columns>, r=<rows>` display cell size
- `m=1` on non-final chunks, `m=0` on the final chunk

Before drawing a new preview, `ui_show_preview()` erases the preview window,
draws the border/title (changing color and title for bypass/crop modes), moves
the cursor to the centered image origin, refreshes ncurses, then emits a delete
placement command (`ESC_Ga=d,d=AESC\`) followed by the new image chunks. It
flushes stdout. Because `C=1` tells Kitty not to move the cursor, ncurses's own
cursor tracking stays consistent for later text updates.

### Splash screen and embedded logo

`ui_show_splash()` centers the `LomoLabs DeadPixel` title and a "press any key
to continue" hint, computes an image size that fits the terminal and respects
approximate cell aspect (two columns per row for the square logo), positions
the cursor, and emits the embedded logo PNG with Kitty. The logo bytes come
from `logo_image::png` in a generated header: `CMakeLists.txt` reads
`assets/deadpixel_logo.png` at configure time and writes its bytes into
`build/logo_image.hpp`, so the binary does not need a runtime asset path.
After a keypress the splash deletes its placement and clears ncurses.

### Balancing image and text state

Mixing raw escape output with ncurses can desynchronize the screen if the
cursor moves or text is written without telling ncurses. DeadPixel handles this
by letting ncurses position the cursor and refresh first, drawing Kitty images
with `C=1`, and calling `ui_set_status()` plus pane redraws for textual
feedback. `ui_shutdown()` restores the terminal and frees ncurses state.

## Why we chose it / tradeoffs

- **ncurses for text:** robust terminal handling, color pairs, window
  clipping, and key reading without hand-writing ANSI text positioning.
- **Kitty protocol for images:** direct PNG display in compatible terminals;
  no need to convert to sixel/ANSI pixels.
- **Four-pane layout:** keeps stack, keys, preview, and details visible so the
  user can see both controls and effects.
- **Modal pickers implemented with ncurses text windows:** no extra UI toolkit
  dependency and consistent vim-style navigation (`j`/`k`, Enter, Esc).
- **Embedded logo bytes:** the installed binary and release tarball remain
  self-contained; the build converts the PNG to a C++ header at configure time.
- **Terminal size guard:** a fixed minimum prevents panes collapsing into
  unusable rectangles.

## Common gotchas

- Image preview requires a Kitty-compatible terminal (Kitty, Ghostty, WezTerm,
  etc.); ncurses text still works elsewhere, but images will be blank.
- ncurses must be told about cursor positions before emitting Kitty escapes;
  `C=1` and `refresh()` ordering matter.
- The splash waits for any key; it is not the editor event loop yet.
- `ui_handle_key()` returns events rather than performing file I/O. Save and
  save-as prompts are coordinated in `main.cpp`.
- Modal state (`modal_mode`, picker index, prompt focus) lives in the UI file;
  different modes consume keys before normal-mode bindings apply.
- Resizing below 68×16 is rejected with a status message rather than drawing a
  broken layout.
- The logo size is chosen from terminal cell geometry; grossly non-standard
  cell aspect ratios can make it look stretched, but `c`/`r` let Kitty map it
  into cells.

## Check yourself

- Which parts of the screen are drawn by ncurses and which by Kitty?
- Why does `append_kitty_image()` split base64 data into chunks with `m=1` and
  `m=0`?
- What does `C=1` do, and why does it keep ncurses cursor state correct?
- How does `ui_handle_key()` decide whether a key belongs to a modal or the
  editor?
- Where does the splash logo come from at runtime, and when is it embedded?
- What is the minimum terminal size and why is it enforced?

## Optional hands-on

Run DeadPixel in a Kitty-compatible terminal and resize the window: observe the
preview pane and image size changing. Press `?` to open help, `:` to run a
command from help, then `c` to enter crop mode and note the preview border/title
color change. If you inspect `src/ui.cpp`, trace `ui_show_preview()` from cursor
move through the final `fwrite()`.
