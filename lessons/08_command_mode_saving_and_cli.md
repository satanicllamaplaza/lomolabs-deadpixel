---
project: deadpixel
lesson: 08
title: Command Mode, Saving, and CLI
topics: [cli, command_parsing, saving, overwrite_protection, file_paths]
status: unread
updated: 2027-01-01
---

# Lesson 08: Command Mode, Saving, and CLI

## Goal

Understand how DeadPixel parses command-line options and `:` commands, how
saving chooses formats and paths, how overwrite protection works, and how
headless rendering differs from interactive saving.

## Big picture

DeadPixel has two front ends sharing the same editor and renderer:

1. **Interactive TUI** — ncurses/ncurses prompts and vim-style keys; `:` opens a
   command line for save, save-as, open, reset, recipes, themes, and quit.
2. **CLI/headless** — flags such as `--version`, `--help`, `--list-filters`,
   `--list-themes`, `--theme`, `--recipe`, `--out`, `--quality`, and `--force`.

In both cases, `main.cpp` owns I/O and orchestration: it validates inputs,
calls `ImageRenderer::save_image()`, handles overwrite choices, and updates
status messages. The `Editor` and renderer do not parse command lines or open
prompts.

## Key terms

- **`CliOptions`** — parsed command-line state (image path, recipe, output,
  theme, quality, flags).
- **Headless mode** — `--out <path>` renders image + recipe (if any) and exits
  without starting the TUI.
- **Overwrite choice** — prompt choice to overwrite, save to a numbered free
  path, or cancel.
- **Format extension** — `.png`, `.jpg`/`.jpeg`, `.webp`, `.bmp`,
  `.tif`/`.tiff`; extension is matched case-insensitively.
- **Output path normalization** — validating that a requested path has a
  matching extension, adding the extension when omitted, and checking that the
  parent directory exists.

## Diagram

```text
argv ──► parse_cli() ──► CliOptions
                             │
       ┌─────────────────────┼─────────────────────┐
       ▼                     ▼                     ▼
 info flags            --out path             interactive TUI
 (help/version/        load recipe,           ui_init, splash,
  list-themes/          load image,            event loop
  list-filters)         save_image, exit             │
                                                     ▼
                                            key -> UiEvent
                                                     │
                         Save / SaveAs / Command ─────┤
                                                     ▼
                                        validate path, resolve_target()
                                        overwrite / numbered / cancel
                                                     │
                                                     ▼
                                          renderer.save_image()
```

## How it works in this project

The main orchestration is in [`src/main.cpp`](../src/main.cpp); UI prompts and
modal save flows are in [`src/ui.cpp`](../src/ui.cpp).

### CLI parsing

`parse_cli()` walks `argv` and builds `CliOptions`:

- Positional argument: source image path (only one allowed).
- `--help` / `-h`, `--version`, `--list-filters`, `--list-themes`: print info
  and exit before loading images.
- `--theme <name>`: validate with `theme::find()`; successful explicit
  selection is saved to settings.
- `--recipe <path>`: load at startup; recipe errors are printed to stderr and
  exit non-zero.
- `--out <path>`: headless render; requires an image.
- `--quality <1-100>`: default JPEG/WebP quality (parsed with `from_chars`,
  range-checked).
- `--force`: allow `--out` to overwrite an existing file; without it, headless
  mode refuses to clobber the destination.
- Unknown options or extra positional arguments produce an error and usage text.

If no image is supplied and stdout/stdin aren't a TTY or `--out` is set, the
program reports `No image given`. Otherwise the TUI starts and prompts for an
image path, with Tab completion.

### Startup flow

After parsing, `main()` prints info flags or validates the theme/recipe, loads
the image into `ImageRenderer`, and branches:

- If `--out` is set: refuse existing target unless `--force`; call
  `renderer.save_image(out, identity transform, cli_recipe, quality)`. Note that
  headless rendering applies the recipe filters but no geometry transform.
- Otherwise: initialize the UI, load/save theme choice, show splash, construct
  `Editor` (with `replace_stack(cli_recipe)` if a recipe was given), optionally
  prompt for an image if none was passed, then enter the event loop.

### Interactive command mode

Pressing `:` returns `UiEvent::Command` from `ui_handle_key()`. `main.cpp`
prompts for a line with `ui_prompt_command()`, strips an optional leading `:`,
splits commands from arguments, and dispatches:

| Command | Behavior |
| --- | --- |
| `:q` / `:quit` | Quit event loop |
| `:reset` | `editor.clear_stack()` (undoable) |
| `:open <path>` | Load new source image; reset geometry; keep current stack |
| `:save [format] [quality]` | Save next to source with chosen format/quality |
| `:saveas <path>` | Validate path/format, save to explicit path |
| `:theme [name]` | Query or change theme; persists selection |
| `:recipe load <path>` | Load recipe; retry `.recipe` if no extension; replace stack |
| `:recipe save <path>` | Add `.recipe` if missing; overwrite-check; save stack |

Errors and results are shown in the Details/status area; unknown commands report
`Unknown command: <name>`.

### Format selection and path validation

`SAVE_FORMATS` in the UI lists PNG, JPEG, WebP, BMP, and TIFF; JPEG/WebP are
marked lossy and go through a `SaveQuality` modal first. The save keys `s` and
`S` open the format menu and return `Save` or `SaveAs` actions.

`main.cpp` helpers handle path rules:

- `expected_extension_for_path()` maps a path extension to the selected expected
  extension.
- `normalize_save_path()` rejects empty names, directories, and mismatched
  extensions; it appends the selected extension when none was given and verifies
  the parent folder exists.
- Extension matching allows `.jpg`/`.jpeg` and `.tif`/`.tiff` aliases.
- `make_output_path()` for `s` saves next to the source using
  `<source_stem>_deadpixel<extension>`.
- `numbered_path()` and `next_available_path()` generate `name1.ext`,
  `name2.ext`, etc. for the "save new file" overwrite option.

### Overwrite protection

`resolve_target()` runs before every save (`s`, `S`, `:save`, `:saveas`, and
`:recipe save`):

1. If the target does not exist, proceed.
2. If it exists, ask `ui_confirm_overwrite(target, next_available_path(target))`.
3. Choices: overwrite, save to the numbered path shown, or cancel.
4. Cancel leaves status as cancelled and writes nothing.

`ImageRenderer::save_image()` then writes the image at full resolution with
quality clamped 1–100 for JPEG/WebP.

### Headless mode differences

`--out` mode runs before ncurses initialization and exits, which makes it usable
in scripts/CI. It does not have access to interactive geometry because there is
no TUI crop session; it renders the loaded image + recipe to the destination
using identity transform. `--force` is checked explicitly for existing outputs,
matching the TUI's overwrite safety rather than silently clobbering.

## Why we chose it / tradeoffs

- **Validation in `main.cpp`:** keeps UI prompts and CLI paths sharing the same
  save-path rules and avoids duplicating format logic in every command.
- **Explicit overwrite prompt:** saving photos is destructive if it overwrites
  the wrong file; offering overwrite / numbered copy / cancel is safer than
  blindly truncating.
- **Headless `--out`:** enables CI smoke tests and batch-like single-image
  rendering without requiring a terminal.
- **Simple command parser:** space-separated command + argument string is easy
  to extend and test; Tab completion is handled by UI prompts, not the command
  dispatcher.
- **Format list in UI:** central table keeps labels, extensions, and lossy flag
  together.
- **Version and theme flags print/exit before TUI:** scripts and smoke tests can
  inspect capabilities without needing a terminal.

## Common gotchas

- `--out` requires an image and refuses to overwrite without `--force`; it also
  renders without geometry because no crop mode runs.
- `:save` / `s` derive the output name from the source path (`_deadpixel`
  suffix), while `:saveas` / `S` validate the explicit path and extension.
- A mismatched extension (for example saving JPEG target as `.png`) is rejected,
  not converted.
- Missing parent directories are rejected in save-as; the folder must already
  exist.
- `:open` keeps the current filter stack; it resets geometry to identity.
- The default quality (`85`) can be set with `--quality`; `:save` can override
  quality for lossy formats.
- Tab completion in prompts is a UI feature; it is not available for all command
  arguments outside the prompt functions.

## Check yourself

- What does `--out` do, and why does it refuse to overwrite without `--force`?
- Why does `main.cpp` handle path validation and overwrite prompts instead of
  the renderer?
- How does `:saveas` decide which extension is allowed?
- What happens to the stack when `:open` loads a new image?
- What is the difference between `s` and `S`?

## Optional hands-on

Run `./build/deadpixel --help`, `--version`, and `--list-filters`. Then try
headless rendering:

```sh
./build/deadpixel test_image.jpg --recipe some.recipe --out out.png
```

Run the same command again without `--force` and observe the refusal, then with
`--force`. In the TUI, press `s`, choose JPEG, adjust quality, save, then press
`S` and try a mismatched extension to see validation.
