> **AI disclosure:** Built as part of my personal learning program with heavy AI assistance. [Read the full AI disclosure](AI_DISCLAIMER.md).

![LomoLabs DeadPixel logo](assets/deadpixel_logo.png)

# LomoLabs DeadPixel

A small interactive terminal photo editor. Live-adjust a photo with an ordered
filter stack and see the result in the terminal using the Kitty graphics
protocol. Part of the Lomo Labs family (with Film Roll).

- Language: **C++17** (a C-family language; required for the OpenCV C++ API
  and ncurses)
- Image work: OpenCV (`core`, `imgcodecs`, `imgproc`)
- Terminal UI: ncurses + Kitty graphics protocol
- License: **GPL-3.0-or-later** (see [LICENSE](LICENSE))
- Version: **1.0.1**

## Quick start

Needs Linux, a C++17 compiler, CMake 3.16+, OpenCV (`core`, `imgcodecs`,
`imgproc`), ncursesw, and a **Kitty graphics protocol** terminal (Kitty,
Ghostty, WezTerm, etc.) for the logo and image preview.

On Debian/Ubuntu:

```sh
sudo apt install build-essential cmake libopencv-dev libncurses-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/deadpixel path/to/photo.jpg
```

Other distros and install steps are in [Build](#build). Prebuilt Linux x86_64
tarballs and `.deb` packages are attached to
[GitHub Releases](https://github.com/satanicllamaplaza/lomolabs-deadpixel/releases).
The `.deb` installs `/usr/bin/deadpixel` directly into `PATH`:

```sh
sudo apt install ./deadpixel_1.0.1_amd64_ubuntu24.04.deb   # or ubuntu22.04
deadpixel path/to/photo.jpg
```

Packages are built natively for the Ubuntu release in their filename and
depend on that release's OpenCV/ncursesw libraries. Tarballs expect system
OpenCV/ncursesw runtime libraries too; building from source is the most
portable option if a binary does not load. To remove the `.deb`:
`sudo apt remove deadpixel`.

## Current state

A project opens with an **empty filter stack** and an immutable source image.
Every render starts from the original and applies filters sequentially in
stack order, so edits are non-destructive and order matters.

Initial filters (each stacks independently, with a display bar and value):

| filter | range | default | effect |
|---|---|---|---|
| **Color** | | | |
| red / green / blue gain | 0–200% | 100% | per-channel gain |
| saturation | 0–200% | 100% | HSV saturation scale |
| temperature | -100–100% | 0% | cool/warm white balance |
| tint | -100–100% | 0% | green/magenta balance |
| hue rotate | -180–180° | 0° | HSV hue rotation |
| grayscale | 0–100% | 100% | blend toward Rec.601 luminance |
| sepia | 0–100% | 100% | sepia matrix blend |
| duotone | 0–100% | 100% | map luminance to purple/cream gradient |
| split tone | 0–100% | 50% | cool shadows / warm highlights |
| cross-proc | 0–100% | 100% | cross-processed channel curves |
| **Tone** | | | |
| brightness | -100–100% | 0% | additive lighten/darken |
| contrast | 0–200% | 100% | scale around mid-gray |
| exposure | -100–100% | 0% | gain in stops (±2 EV) |
| gamma | 20–300% | 100% | midtone gamma curve |
| highlights | -100–100% | 0% | lift/recover highlights |
| shadows | -100–100% | 0% | lift/deepen shadows |
| s-curve | 0–100% | 100% | smooth S contrast curve |
| fade curve | 0–100% | 50% | lifted blacks / faded highlights |
| **Detail** | | | |
| noise | 0–100% | 50% | deterministic monochrome grain |
| blur | 0–100% | 30% | Gaussian blur |
| box blur | 0–100% | 30% | box blur |
| motion blur | 0–100% | 30% | horizontal motion blur |
| radial blur | 0–100% | 30% | radial zoom blur |
| sharpen | 0–100% | 50% | unsharp mask |
| **Effects** | | | |
| vignette | 0–100% | 50% | radial corner darkening |
| light leak | 0–100% | 50% | warm corner leak overlay |
| bloom | 0–100% | 50% | bright-area glow |
| chroma ab. | 0–100% | 50% | red/blue radial channel shift |
| crt | 0–100% | 50% | scanlines + soft vignette |
| glitch | 0–100% | 50% | deterministic horizontal band shifts |
| border | width 0–20%, shade 0–100%, side all/bottom/left/top/right, radius 0–100% | 5%, 95%, all, 0% | frame around the image; shade fades black→white; side isolates one edge; radius rounds the inner corners with the same shade (100% = max radius) |
| **Text** | | | |
| text | vertical/horizontal 0–100%, shade 0–100%, size 1–100% | 50%, 50%, 95%, 10% | draws ASCII text with OpenCV Hershey font |

Startup opens directly into the editor. When no image is given, the Dead
Pixel logo is shown centered in the preview pane while the image-path prompt
is active. The logo is `deadPixel_logo_reference.png` resized to a compact
400×400 PNG at `assets/deadpixel_logo.png` and embedded into the binary at
configure time; it is drawn with the Kitty graphics protocol like the preview.
Once an image is loaded, the preview shows the image normally. The brand also
stays visible in the side-pane title.

### Controls (vim-style)

- `j` / `k` or down/up — move selection down/up the filter stack (including
  indented sub-rows such as Border's shade and side)
- `h` / `l` or left/right — decrease/increase selected slider's value (step 5);
  on selector rows like Border's side, cycles the value
- `H` / `L` — fine adjustment (step 1)
- `a` — open the nested add-filter picker in the side pane
  - `j` / `k` or down/up — move through categories or filters
  - `Enter` / `l` — open a category or add the selected filter
  - `h` / `Esc` — go back one level / cancel the picker
  - Categories: **Color**, **Tone**, **Detail**, **Effects**
  - Adding **text** opens a text-entry prompt immediately (`Enter` confirm,
    `Esc` cancels the add); select the text row later and press `Enter` to
    edit it. ASCII printable text only for now.
- `x` — toggle selected filter enabled/disabled
- `X` — bypass all filters + geometry in the preview to compare with the
  original (preview-only; saves still use the real stack/transform)
- `c` — crop / transform mode:
  - `h/j/k/l` move crop box, `H/L` width, `K/J` height
  - `p` cycles aspect presets (`Free`, `1:1`, `4:3`, `3:2`, `16:9`)
  - `[` / `]` straighten by 1° (range ±45°)
  - `r` rotate 90° clockwise, `f`/`F` flip horizontal/vertical
  - `Enter` apply, `Esc` cancel; geometry is shown in the Details box and is
    non-destructive (undo/redo covers it)
- `r` — reset the filter stack and geometry (undoable)
- `d` — delete selected filter and yank it into the register
- `y` — yank selected filter
- `p` / `P` — paste after / before selection
- `J` / `K` — move selected filter down / up in the stack
- `u` — undo; `Ctrl-r` — redo (filter-stack snapshots; consecutive
  adjustments on the same filter group into one undo step)
- `?` — open the scrollable help overlay (`j`/`k` scroll, `Esc` closes,
  `:` runs commands without closing help; its result shows above the help
  hint)
- `:` — command mode (see below)
- `s` — open the save-format menu, then `j`/`k` + `Enter` to save as
  `<name>_deadpixel.<ext>` (JPEG/WebP then ask for a quality)
- `S` — open the save-format menu, choose a format (and quality for
  JPEG/WebP), then enter a path (Tab completes paths)
- `Esc` — cancel picker/format menu / clear status
- `q` — quit

### Command mode

Press `:` to open the command line:

- `:save [png|jpg|webp|bmp|tiff] [quality]` — save to the default output path
  (PNG if no format given; optional quality 1–100 for JPEG/WebP)
- `:saveas <path>` — save to a specific path; extension selects the format,
  or `.png` is added when omitted
- `:open <path>` — load a different source image while keeping the current
  filter stack
- `:reset` — clear the filter stack (undoable)
- `:recipe load <path>` — replace the stack with a recipe file (undoable;
  `.recipe` is appended if no extension is given and the path is not found)
- `:recipe save <path>` — write the current filter stack to a recipe file
  (`.recipe` is appended when no extension is given; existing files ask before
  overwriting)
- `:theme <name>` — switch theme and remember it for future runs (`:theme`
  with no name reports the current one)
- `:icons on|off` — toggle Nerd Font icons and remember it (`:icons` reports
  the current state)
- `:q` / `:quit` — quit

In command mode, `Tab` completes the path argument of `:open`, `:saveas`,
`:recipe load`, and `:recipe save`. For `:open`, pressing `Tab` switches to
the open-image picker with directory/image filtering and cycling suggestions
highlighted in a distinct accent color; `:saveas` and recipe paths keep
common-prefix completion.

Modal menus tint the foreground of the active box (border + text) only, leaving
backgrounds untouched so the UI stays light: filter picker = theme accent
(same color through both nested levels), save format/quality and save-path
prompt = theme accent, help = theme accent, crop mode = red/alert, command
prompt = green/accent. Only one box is highlighted at a time: side-pane menus
tint the filter list, while path/command prompts tint the Details box. The
highlighted row uses the theme's selected background. The preview box
border/title turns red in crop mode and while `X` shows the bypassed original.

### Themes

Themes use xterm-256 palette colors. The default is **Gruvbox Dark**; also
included: `terminal` (your own terminal palette), `gruvbox_dark`,
`gruvbox_light`, `dracula`, `tokyo_night`, `tokyo_night_day`. Switch in-session
with `:theme <name>` or at startup with `--theme <name>`; successful selections
are saved automatically to `$XDG_CONFIG_HOME/deadpixel/settings` (falling back
to `~/.config/deadpixel/settings`). On terminals without 256-color support,
named themes fall back to the terminal palette.

Filter rows show a slider track with a knob and value, e.g.
`+ 1 red gain    ━━━━━━●───── 105%`; the filled track uses the theme accent and
the empty track is muted. Selected rows are indicated by their background
highlight (no caret marker). Disabled filters are dimmed (and use the cross
marker when icons are on).

### Nerd Font icons

Optional Nerd Font glyphs are off by default. Turn them on with
`:icons on` or `--icons on`; the choice is saved in the same settings file.
When enabled, the add-filter category list gets category icons, filter rows
use a green check / red cross state marker instead of `+`/`x`, disabled
filters are dimmed with a red cross marker, and the open-image/file picker
shows folder and image icons next to candidates. When off, everything falls
back to the plain text markers. You need a Nerd Font patched font configured in
your terminal for the glyphs to render.

### Saving and the Save-as guide

Save formats offered in the format menu: **PNG**, **JPEG**, **WebP**, **BMP**,
and **TIFF**. For lossy formats (**JPEG**, **WebP**) a quality slider step
follows the format menu: `h`/`l` changes by 5, `H`/`L` by 1 (range 1–100%,
default 85 or `--quality`), `Enter` confirms, `Esc` cancels. Lossless formats
skip straight ahead. Both save commands render the full-resolution original
through the current filter stack and write it in the chosen format.

- `s` saves next to the source image as
  `<source_stem>_deadpixel.<ext>` and reports the exact path in the status bar.
- `S` first picks the format (and quality if lossy), then opens a
  `Save as <FORMAT>` prompt:
  - Press `Tab` to complete paths: matching entries extend to their longest
    common prefix (directories gain a trailing `/`); ambiguous matches are
    listed in the prompt.
  - Type a **relative path** (for example `edited.jpg` or `out/shot.webp`) to
    save from the folder where `deadpixel` was launched.
  - Type an **absolute path** (starts with `/`, for example
    `/home/you/photos/edited.png`) to save elsewhere.
  - If you omit the extension (`edited`), the selected format's extension is
    added automatically.
  - The extension must match the selected format (`.jpg`/`.jpeg` for JPEG,
    `.tif`/`.tiff` for TIFF, otherwise exact). A mismatched extension is
    rejected with a clear error and nothing is written.
  - The destination folder must already exist.
  - Spaces in names are allowed; the path is passed directly to the writer.
  - If the target file already exists, a File exists prompt appears: `y`
    overwrites, `n` saves to the next free numbered path (`photo1.jpg`,
    `photo2.jpg`, …; the candidate path is shown), and `c` (or any other key)
    cancels. The same prompt guards `s`, `:save`, `:saveas`, and
    `:recipe save`.
  - `Enter` saves, `Esc` cancels. Both success and failure reasons appear in
    the status bar.

### Layout

Split into four boxes:

- **filter list** (top-left) — `LomoLabs DeadPixel` title + ordered filter
  stack with slider bars (modal menus replace it while active)
- **Keys** (bottom-left, compact) — core key bindings; `?` opens full help
- **preview** (top-right) — live image, aspect-ratio preserved and centered
- **Details** (bottom-right) — image info, geometry summary, selected (or
  add-picker highlighted) filter name/value/range/default/description, status
  messages, mode hints, and prompts (open/save/command/overwrite)

### Recipes

Recipes are plain line-based text files holding a filter stack (no geometry
or crop data) that round-trip through `:recipe save` / `:recipe load` and
`--recipe`. The conventional extension is `.recipe` (added automatically when
omitted):

```
deadpixel_recipe 1
red gain 130
- vignette 50
grayscale 80
```

- First meaningful line must be `deadpixel_recipe 1` (legacy
  `dead_pixel_recipe 1` headers are still accepted when loading).
- One filter per line: `<filter name> <value>` in stack order. Prefix with
  `- ` to keep the entry disabled. Multi-parameter filters list their values
  in order: `border <width> <shade> <side> <radius>` (e.g.
  `border 10 95 bottom 30`, side = `all`/`bottom`/`left`/`top`/`right`,
  radius = 0–100% of half the shorter side for inner corners); legacy
  `border <width>`, `border <width> <shade>`, and
  `border <width> <shade> <side>` lines still load with defaults. Text uses a
  quoted string plus vertical, horizontal, shade, and size, e.g.
  `text "Hello world" 90 50 95 10` (escape `"`/`\` with a backslash).
- Filter names are the lowercase names shown in the add-filter menu
  (`--list-filters` prints them all).
- Values must be within each filter's range; blank lines and `#` comments are
  ignored. Any error rejects the whole file without changing the stack.

### CLI flags

```sh
./build/deadpixel [<image>] [--recipe <path>] [--out <path>]
                            [--quality <1-100>] [--force]
                            [--theme <name>] [--icons on|off]
./build/deadpixel --list-filters
./build/deadpixel --list-themes
./build/deadpixel --version
./build/deadpixel --help
```

- `--recipe <path>` — load a filter recipe on startup (interactive or headless).
- `--out <path>` — headless mode: render image + recipe to `<path>` and exit
  without starting the TUI.
- `--quality <1-100>` — default/headless JPEG/WebP quality (default 85).
- `--theme <name>` — select and remember a theme.
- `--icons on|off` — toggle and remember Nerd Font icons (default off).
- `--list-themes` — print available theme ids, labels, and dark/light tags.
- `--force` — allow `--out` to overwrite an existing file (without it,
  headless mode refuses to clobber an existing destination).
- `--list-filters` — print filter categories and names.
- `--version` — print the binary version and exit.

## Layout

```
deadpixel/
  assets/
    deadpixel_logo.png  embedded no-image preview logo (400x400, resized/optimized)
  src/
    filter_stack.*   variant-based filter parameter structs, categories, descriptions, stack
    theme.*          built-in dark/light palettes + saved theme setting
    recipe.*         line-based filter-stack recipe serialize/parse/files
    transform.hpp    non-destructive crop/rotate/flip/straighten geometry
    editor.*         selection, yank register, transform, undo/redo snapshots
    renderer.*       immutable source image + transform + stack render
    ui.*             ncurses panes, modals, logo preview, key handling, Kitty output
    main.*           wiring + event loop + command/save handling
  .github/
    workflows/       CI build check + tagged release workflow (tarball + .deb)
    ISSUE_TEMPLATE/  bug and feature request templates
    pull_request_template.md
  CONTRIBUTING.md    contributor workflow, build/test, and code notes
  CMakeLists.txt
  README.md
  LICENSE            GPL-3.0-or-later
  AI_DISCLAIMER.md   owner-maintained disclosure
```

## Architecture rule

- **UI never touches image pixels.** It displays the filter stack and picture
  data, reads keys, and edits editor state.
- **Renderer** owns pixels: reads geometry transform + filter stack, applies
  `original -> transform -> enabled filters in order`, returns a fresh
  `cv::Mat`, encodes preview PNG. Kitty escape output is emitted by the
  terminal UI layer.
- The original image is kept immutable; every render starts from it.
- Undo/redo snapshots filter-stack + transform metadata, never pixel buffers.
- Stack items are `std::variant` filter structs in a `std::vector` with an
  enabled flag; order is the vector index. Geometry is kept separate because
  it changes dimensions/aspect and is edited through crop mode.

## Build

Needs a C++17 compiler, CMake 3.16+, OpenCV (`core`, `imgcodecs`, `imgproc`),
and ncursesw:

- **Debian/Ubuntu:** `sudo apt install build-essential cmake libopencv-dev libncurses-dev`
- **Fedora:** `sudo dnf install gcc-c++ cmake opencv-devel ncurses-devel`
- **Arch:** `sudo pacman -S base-devel cmake opencv ncurses`

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Optional install (copies the binary to `bin/` and docs to
`share/doc/deadpixel/`):

```sh
cmake --install build --prefix ~/.local
```

To build a `.deb` locally for your current Ubuntu/Debian release:

```sh
cpack --config build/CPackConfig.cmake -G DEB -B build/pkg
sudo apt install ./build/pkg/deadpixel_*.deb
```

## Run

Run inside a Kitty-compatible terminal (at least 68 columns × 16 rows):

```sh
./build/deadpixel path/to/photo.jpg
```

Running `./build/deadpixel` with no image opens the editor layout
immediately, showing the Dead Pixel logo in the preview box with an
image-path prompt in the Details box. Type a relative or absolute path
(`Enter` opens, `Esc` quits; invalid paths keep the prompt with an error).
`Tab` completes paths and only offers directories plus supported image files
(`.png .jpg .jpeg .webp .bmp .tif .tiff`); the first `Tab` lists all matches
and highlights the first, further `Tab` presses cycle the highlight
(`Ctrl-n`/`Ctrl-p` also move next/previous), and `Enter` or `Ctrl-y` opens the
highlighted match.

## Troubleshooting

- **Logo or preview is blank:** your terminal does not support the Kitty
  graphics protocol. Use Kitty, Ghostty, WezTerm, or another compatible
  terminal; plain ncurses terminals only show the text UI.
- **"Terminal too small":** the editor needs at least 68 columns × 16 rows.
- **Prebuilt binary fails to load shared libraries:** OpenCV/ncurses library
  versions differ across distros. Install your distro's OpenCV and ncursesw
  runtime packages, or rebuild from source.
- **Theme looks plain:** themes need 256-color support; without it the UI falls
  back to the terminal palette.
- **Theme choice isn't remembered:** check that `$XDG_CONFIG_HOME` (or
  `~/.config`) is writable; settings live in `deadpixel/settings`.

## Contributing

Contributions are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md) for the
fork/branch/PR workflow, build and test steps, and code notes. Issue and pull
request templates live in `.github/`.

## License

LomoLabs DeadPixel is licensed under **GPL-3.0-or-later**. See
[LICENSE](LICENSE). It links against OpenCV (Apache-2.0) and ncurses
(MIT-style).

## Roadmap

- [x] Refactor flat adjustments into an ordered filter stack with an empty
      starting stack
- [x] Vim-style keys: add (`a`), select (`j`/`k`), adjust (`h`/`l`),
      delete/yank (`d`/`y`), paste (`p`/`P`), reorder (`J`/`K`), undo/redo
- [x] Side filter list + bottom keybind/picture-data bar
- [x] Display `LomoLabs DeadPixel` and startup logo image
- [x] Undo/redo via filter-stack snapshots
- [x] Save-as path prompt / configurable output
- [x] More filters (brightness, contrast, saturation, temperature, sepia,
      blur, sharpen, vignette)
- [x] Filter toggle, fine adjust, undo grouping, preview cache
- [x] Terminal resize handling
- [x] Help overlay and command mode (`:save`, `:saveas`, `:open`, `:reset`)
- [x] Crop / geometry stage (rotate, flip, straighten, crop modes)
- [x] Tonal/color filters (exposure, gamma, hue, tint, highlights/shadows, curve presets)
- [x] Blur variants and fun effects (light leak, bloom, duotone, split tone, cross-process, chroma ab., CRT, glitch, border)
- [x] Nested filter menu categories + per-menu color themes
- [x] Save quality picker for JPEG/WebP and path prompt with tab completion
- [x] Recipes (line-based filter-stack files) and CLI flags
- [x] Themes (Gruvbox dark/light default, Dracula, Tokyo Night dark/light,
      terminal) with persisted selection
- [x] Four-box layout (filter list + Keys, preview + Details with filter
      descriptions)
- [x] Slider-bar filter rows with track, knob, and value
- [x] Public v1 release prep (GPL-3.0-or-later, versioning, install target,
      CI build check, tagged release workflow)
- [ ] Headless batch mode with recipes across multiple images
- [x] Optional Nerd Font icon toggle with plain-text fallback
