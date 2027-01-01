---
project: deadpixel
lesson: 09
title: Themes and Persistent Settings
topics: [themes, terminal_colors, persistence, xdg, configuration]
status: unread
updated: 2027-01-01
---

# Lesson 09: Themes and Persistent Settings

## Goal

Understand how DeadPixel defines color themes, applies them to ncurses color
pairs, resolves loose theme names, and persists the selected theme in an XDG
config file.

## Big picture

DeadPixel uses xterm-256 palette indexes to color its terminal UI. A theme is a
plain table row containing an id, display label, light/dark flag, and a set of
color roles (base background/foreground, muted text, modal accents, alert,
selection, slider bars). The default is Gruvbox Dark; built-ins also include
terminal-native colors, Gruvbox Light, Dracula, and Tokyo Night dark/day.

The chosen theme is stored as a simple `theme=<id>` line in
`$XDG_CONFIG_HOME/deadpixel/settings` (falling back to
`~/.config/deadpixel/settings`). If that file is missing, a pre-1.0 directory
`dead_pixel` is checked for compatibility.

## Key terms

- **xterm-256 colors** — terminal palette entries 0–255; `-1` means "use the
  terminal's default color".
- **Color role** — semantic slot in `theme::Theme` such as `accent_filter`,
  `accent_save`, `alert`, `selected_bg`, `bar_filled`.
- **Color pair** — ncurses foreground/background pair ID initialized from the
  active theme.
- **Theme alias** — loose input accepted by `find()` (spaces/hyphens instead of
  underscores, `gruvbox` for `gruvbox_dark`, `tokyo night` for dark).
- **Settings path** — XDG config file location for the saved theme id.

## Diagram

```text
theme::THEMES[] (compile-time table)
  terminal, gruvbox_dark [default], gruvbox_light,
  dracula, tokyo_night, tokyo_night_day
          │
          ▼
theme::find(name) ── normalize/aliases ──► const Theme*
          │
          ▼
ui_set_theme() ──► init_theme_pairs() + apply_window_backgrounds()
          │
          ▼
theme::save_theme(id) ──► $XDG_CONFIG_HOME/deadpixel/settings
                                (fallback ~/.config/deadpixel/settings)
          │
          ▼
startup: load_saved_theme() / --theme / :theme
```

## How it works in this project

The implementation is [`src/theme.cpp`](../src/theme.cpp) and
[`src/theme.hpp`](../src/theme.hpp); UI application is in
[`src/ui.cpp`](../src/ui.cpp).

### Theme table

The `THEMES[]` array in `theme.cpp` stores each palette as a flat `Theme`
struct. Comments label the roles in order: background, foreground, muted,
filter accent, save accent, help accent, crop accent, command accent, alert,
selected foreground/background, slider bar fill/empty. `theme::count()`,
`theme::at(index)`, and `theme::default_index()` provide safe indexed access
(`at` clamps the index).

`theme::find(name)` normalizes input (trim, lowercase, strip separators) and
matches against both ids and labels. It also maps common aliases such as
`gruvbox` → `gruvbox_dark` and `tokyo night`/`tokyonight` → `tokyo_night`.
Unknown names return `nullptr`, letting callers show a helpful error pointing to
`--list-themes`.

### Applying a theme in ncurses

`ui_init()` and `ui_set_theme()` call `init_theme_pairs()` to initialize ncurses
color pairs from the active theme's roles and `apply_window_backgrounds()` to
set window backgrounds. If the terminal lacks color support, `colors_enabled`
is false and drawing falls back to attributes like `A_BOLD` instead of named
colors. `ui_current_theme()` reports the active theme id for status messages
and persistence.

Modal boxes use role-specific accent pairs: filter picker uses the filter
accent, save format/quality/path prompts use save accent, help uses help accent,
crop uses red/alert, and command mode uses command accent. The active selected
row uses `selected_fg`/`selected_bg`.

### Persistence and XDG paths

`settings_path_for(directory)` chooses:

1. `$XDG_CONFIG_HOME/<directory>/settings` when `XDG_CONFIG_HOME` is set and
   non-empty;
2. otherwise `$HOME/.config/<directory>/settings`;
3. empty string if neither is usable.

`settings_path()` uses directory `deadpixel`. `load_saved_theme()` reads the
file line by line, trims whitespace, and returns the value after `theme=`. If
the current path cannot be opened, it tries the legacy directory name
`dead_pixel` so settings from before the rename still work.

`save_theme(id)` creates the parent directory as needed, preserves any other
lines in the settings file, replaces or appends `theme=<id>`, and writes the
file back. Failure to determine a path or write returns false and the theme
simply remains session-only.

### Selecting a theme

Themes can be chosen from three places:

- Startup with `--theme <name>`: validated before the UI starts; if valid, the
  choice is saved.
- Interactive `:theme <name>`: `ui_set_theme()` applies it immediately, saves
  it, and refreshes the preview/panes.
- Startup with no explicit flag: `theme::load_saved_theme()` is read; an unknown
  or missing saved id falls back to `theme::default_index()` (Gruvbox Dark).

`--list-themes` prints every theme id, label, light/dark or "follows terminal"
marker, and marks the default.

## Why we chose it / tradeoffs

- **Plain table of role indexes:** adding or tweaking a theme does not require
  touching drawing code; all UI components look up semantic roles.
- **xterm-256 rather than truecolor:** broad terminal compatibility with
  predictable palette behavior; falls back cleanly when colors are missing.
- **Semantic accents for modal modes:** users can tell at a glance whether they
  are in a filter picker, save prompt, help, crop mode, or command prompt, while
  the rest of the UI stays the base palette.
- **XDG config file:** small, human-readable, and easy to edit; graceful
  fallback if config directory is unavailable.
- **Legacy directory fallback:** preserves user preference across the binary
  rename from `dead_pixel` to `deadpixel`.
- **Simple key handling:** preserves unknown lines so future settings can share
  the same file without a migration framework.

## Common gotchas

- Themes need 256-color support; on simple terminals colors fall back or look
  plain.
- The default is `gruvbox_dark`, not the `terminal` palette; `terminal` uses
  `-1` entries to follow the user's own colors.
- `--theme` and `:theme` save the selection; `--theme` with an invalid name
  exits with an error, while `:theme` reports an error in the status bar.
- Deleting the settings file reverts to the default; an unreadable config
  directory only means the choice is not persisted.
- Theme color indexes are xterm palette numbers, not RGB values; exact colors
  depend on the terminal's palette.

## Check yourself

- Where is the selected theme stored, and what path is used when
  `XDG_CONFIG_HOME` is unset?
- Why does `theme::find()` accept aliases with spaces or hyphens?
- What happens when the terminal lacks 256-color support?
- Which theme roles are used for crop mode and command mode?
- How does the code preserve settings from older `dead_pixel` installations?

## Optional hands-on

Run `./build/deadpixel --list-themes`, then start DeadPixel with
`--theme dracula`. Quit and restart without the flag to confirm the theme
persists. Check the settings file under your config directory, then use
`:theme terminal` and observe the UI switch to the terminal's own palette.
