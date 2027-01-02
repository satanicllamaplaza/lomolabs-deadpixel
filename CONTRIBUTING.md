# Contributing to LomoLabs DeadPixel

Thanks for helping improve DeadPixel! Issues and pull requests are welcome.

## Before you start

- DeadPixel targets **Linux** (x86_64) and runs in a **Kitty graphics protocol**
  terminal (Kitty, Ghostty, WezTerm, etc.) for the splash/logo and preview
  images.
- The app is C++17, built with CMake and OpenCV + ncursesw.
- Do **not** edit `AI_DISCLAIMER.md`; it is owner-maintained.
- Keep new files lowercase `snake_case`; no spaces or hyphen separators (established
  uppercase docs like `README.md`, `CONTRIBUTING.md`, and `*_TEMPLATE.md` are
  fine).
- Read `README.md` for controls, CLI flags, themes, recipes, and the layout.

## Reporting an issue

Use the GitHub issue templates (`.github/ISSUE_TEMPLATE/`) and include:

- What happened and what you expected
- Steps to reproduce
- `deadpixel --version`, OS, terminal (e.g. WezTerm), font/theme/icon settings
- Screenshots/recordings for UI glitches if possible

## Making a change

1. Fork the repo and clone your fork:
   ```sh
   git clone https://github.com/<you>/lomolabs-deadpixel.git
   cd lomolabs-deadpixel
   git remote add upstream https://github.com/satanicllamaplaza/lomolabs-deadpixel.git
   git fetch upstream
   ```
2. Branch from upstream `main` with a focused name, e.g.
   `fix/open-prompt-resize` or `feature/nerd-font-icons`:
   ```sh
   git switch -c fix/open-prompt-resize upstream/main
   ```
3. Keep changes small and scoped to one issue.
4. Build and test (see below).
5. Commit with a clear message and push to your fork:
   ```sh
   git add <changed files>
   git commit -m "Describe the change"
   git push -u origin fix/open-prompt-resize
   ```
6. Open a pull request against `satanicllamaplaza:main`, mention the issue
   (`Fixes #<number>`), and describe how you tested it.

## Build

Dependencies:

- **Debian/Ubuntu:** `sudo apt install build-essential cmake libopencv-dev libncurses-dev`
- **Fedora:** `sudo dnf install gcc-c++ cmake opencv-devel ncurses-devel`
- **Arch:** `sudo pacman -S base-devel cmake opencv ncurses`

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Quick checks:

```sh
./build/deadpixel --version
./build/deadpixel --help
./build/deadpixel --list-filters
./build/deadpixel --list-themes
```

Manual UI smoke tests (inside a Kitty-compatible terminal, at least 68×16):

- Launch with an image: `./build/deadpixel test_image.jpg`
- Launch with no image: `./build/deadpixel`
- Filter stack: add (`a`), select (`j`/`k`), adjust (`h`/`l`, `H`/`L`),
  delete/yank/paste (`d`, `y`, `p`/`P`), reorder (`J`/`K`), toggle (`x`),
  undo/redo (`u`/`Ctrl-r`)
- Save / Save as / overwrite prompt (`y`/`n`/`c`)
- Help (`?`), command mode (`:`), theme switching (`:theme <name>`)
- Crop mode (`c`), bypass (`X`)
- Resize the terminal and zoom the font while prompts are open

## Code notes

- **UI never touches image pixels.** Pixels live in `src/renderer.*`; UI edits
  state in `src/editor.*` and draws from metadata.
- Filters are `std::variant` items in a `std::vector` (`src/filter_stack.*`);
  order is index order. New filters need name, range/default, description, and
  rendering support.
- Preserve undo/redo snapshots as filter stack + transform metadata, never
  pixel buffers.
- Serialization/recipes stay in `src/recipe.*` and filter metadata helpers.
- Settings (theme, icons) live in `$XDG_CONFIG_HOME/deadpixel/settings`
  (fallback `~/.config/deadpixel/settings`).

## Pull request checklist

- [ ] Focused on one issue; unrelated changes left out
- [ ] Builds cleanly with the commands above
- [ ] Manually tested the affected paths in a Kitty-compatible terminal
- [ ] README/help updated if behavior or controls changed
- [ ] `AI_DISCLAIMER.md` untouched
- [ ] PR description includes `Fixes #<issue>` and test notes
