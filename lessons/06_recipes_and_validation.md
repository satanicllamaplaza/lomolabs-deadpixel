---
project: deadpixel
lesson: 06
title: Recipes and Validation
topics: [recipes, parsing, validation, serialization, file_format]
status: unread
updated: 2027-01-01
---

# Lesson 06: Recipes and Validation

## Goal

Understand DeadPixel's text recipe format, how stacks are serialized and parsed,
how malformed files are rejected safely, and how recipes connect to the editor
and CLI.

## Big picture

A recipe is a plain text file that stores a filter stack without geometry or
crop data. It lets a look be saved, shared, reopened, or applied from the
command line. The format is intentionally simple: one header line followed by
one filter per line, with an optional leading `- ` for disabled entries.

Parsing is all-or-nothing. The parser builds a temporary `FilterStack`; if any
line has an unknown filter, bad integer, wrong header, or out-of-range value, it
returns an error with the line number and leaves the editor's current stack
untouched.

## Key terms

- **Header** — `deadpixel_recipe 1`; the legacy `dead_pixel_recipe 1` is also
  accepted when loading.
- **Entry line** — `<filter name> <value>` in stack order; prefix `- ` marks a
  disabled filter.
- **Round-trip** — serializing a stack and parsing it back yields the same
  enabled/disabled filters and values.
- **All-or-nothing validation** — no partial stack is installed on failure.
- **Kind lookup** — mapping a lowercase filter name back to a `FilterKind` from
  the metadata tables.

## Diagram

```text
FilterStack
   │  serialize()
   ▼
deadpixel_recipe 1
red_gain 130
- vignette 50
grayscale 80
   │  parse()
   ▼
temporary FilterStack ──error?──► report line number, leave original stack
   │ ok
   ▼
assign to target stack
```

## How it works in this project

The implementation is [`src/recipe.cpp`](../src/recipe.cpp) with the small
public interface in [`src/recipe.hpp`](../src/recipe.hpp).

### Serialization

`serialize(stack)` writes:

```text
deadpixel_recipe 1
<filter_name> <value>
- <filter_name> <value>
```

- Header is always the current `deadpixel_recipe 1`.
- Entries are written in vector order, preserving application order.
- Disabled entries get a leading `- `.
- Names and values come from `filters::filter_name()` and
  `filters::filter_value()`, so the same metadata drives recipes and UI.

### Parsing and validation

`parse(text, stack, error)` walks lines with a `std::istringstream`:

1. Strip a trailing `\r` if present.
2. Trim whitespace. Blank lines and lines whose first non-space character is `#`
   are ignored.
3. The first meaningful line must match the current or legacy header. Otherwise
   return `Line N: expected 'deadpixel_recipe 1'`.
4. For each subsequent line:
   - If it starts with `-`, mark disabled and trim the rest.
   - Split at the **last** whitespace so multi-word filter names stay intact
     while the final token is the integer value.
   - Look up the name case-insensitively across all categories using
     `kind_name()` and `lowercase()`/`trim()`.
   - Parse the integer with `std::from_chars`, requiring the entire token to be
     consumed (no trailing junk, no sign-only values).
   - Create a default filter with `make_filter(kind)`, ask `filter_min()` and
     `filter_max()`, and reject values outside the range with a message
     including the allowed interval.
   - Set the value with `set_filter_value()` and append the entry to a local
     `parsed` stack.
5. If the file has no header, return `Missing 'deadpixel_recipe 1' header`.
6. Only after the whole file parses successfully does `stack = std::move(parsed)`
   run.

`load_file()` reads the whole file in binary mode and calls `parse()`.
`save_file()` writes the serialized text with truncation and checks for stream
errors.

### How recipes enter and leave the editor

- `--recipe <path>` on the command line loads a recipe at startup into a local
  stack and installs it with `editor.replace_stack(std::move(cli_recipe))`.
  In headless `--out` mode, the loaded recipe is passed directly to
  `renderer.save_image()` with identity geometry.
- `:recipe load <path>` loads a file; if the path has no extension and opening
  it directly fails, it retries with `.recipe` appended. On success it calls
  `editor.replace_stack()`, which creates one undo checkpoint.
- `:recipe save <path>` appends `.recipe` when missing, checks for overwrite
  with the normal overwrite prompt (`resolve_target()`), and writes the current
  stack. Recipes do not include geometry/crop state.
- Recipe load errors appear in the status bar and leave the current stack
  unchanged.

## Why we chose it / tradeoffs

- **Line-based text format:** easy to read, edit by hand, diff, and generate;
  no dependency on a serialization library.
- **Explicit header + version number:** allows future format changes and accepts
  the pre-1.0 header during the transition.
- **All-or-nothing parse:** a typo in one line should not silently apply half a
  look. Building into a local stack and moving only on success gives this for
  free.
- **Reuse filter metadata:** names, bounds, defaults, and value access are
  shared with the UI and renderer dispatch, reducing format drift.
- **Disabled prefix:** keeps toggled-off filters in the saved stack rather than
  dropping them; this matches the editor's `enabled` flag.
- **No geometry in recipes:** current recipes describe filters only; crop
  transforms are separate editor state and not yet serialized.

## Common gotchas

- The split uses the **last** whitespace; filter names may contain spaces
  internally (for example multi-word names), but the value must be the final
  token.
- Values must be valid integers in range; `std::from_chars` rejects extra
  characters. There is no implicit clamping on load — out-of-range values are
  errors.
- Comments are recognized only when `#` is the first non-space character; no
  inline comment stripping is implemented.
- The first meaningful line must be the header; blank/comment lines before it
  are allowed, filter lines are not.
- `:recipe load` retries with `.recipe` only when the direct path fails and has
  no extension; a wrong path with an extension fails directly.
- Load success replaces the stack (undoable) and resets selection to 0; it does
  not merge with existing filters.
- The legacy header is accepted on load but serialization writes the current
  header.

## Check yourself

- What happens if a recipe has one valid line and one invalid line?
- Why does the parser build into a temporary stack before assigning?
- How does the parser handle a filter name containing spaces?
- What is the effect of `:recipe load` on undo history?
- Which parts of editor state are not stored in recipes?

## Optional hands-on

Create a small recipe file with a header, one enabled filter, one disabled
filter, and a comment. Load it with `./build/deadpixel test_image.jpg --recipe
your.recipe` and with `:recipe load`. Then change one value to something out of
range and confirm the error includes the line number, the allowed range, and
leaves the current stack unchanged.
