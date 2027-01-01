---
project: deadpixel
lesson: 02
title: Filter Stack Data Model
topics: [filter_stack, cpp17, std_variant, data_model, metadata]
status: unread
updated: 2027-01-01
---

# Lesson 02: Filter Stack Data Model

## Goal

Understand how DeadPixel models filters as plain data, stores an ordered stack
with `std::variant`, and exposes consistent metadata for the UI, recipes, and
renderer.

## Big picture

Instead of writing a class with virtual methods and mutable pixel state for
every effect, DeadPixel gives each filter its own small struct containing only
its parameter. A `std::variant` wraps all filter structs into one `Filter` type.
A `FilterEntry` adds an enabled flag, and `FilterStack` is simply
`std::vector<FilterEntry>`.

Everything else — rendering, parsing recipes, drawing sliders, validating
values — reads or writes these parameter structs. The stack's order is its
vector index. There is no hidden image state inside a filter, so copying a stack
is enough to snapshot an edit.

## Key terms

- **Parameter struct** — a plain struct such as `RedGain { int percent; }` or
  `Border { int width; }`.
- **`std::variant`** — a type-safe union holding exactly one of the filter
  structs at a time.
- **`FilterEntry`** — one stack item: a `Filter` plus `bool enabled`.
- **`FilterStack`** — `std::vector<FilterEntry>`; index is application order.
- **`FilterKind`** — an enum naming each available filter so the UI can create
  a filter before it exists in the stack.
- **Metadata functions** — helpers that return a filter's name, description,
  range, default, step, or current value.

## Diagram

```text
FilterEntry
├── filter: std::variant<RedGain, GreenGain, ..., Border>
└── enabled: bool

FilterStack = std::vector<FilterEntry>

index:      0              1               2
stack:  [ Vignette 50 ] [ Grain 30 ]  [ RedGain 120 ]
              │               │              │
              ▼               ▼              ▼
        apply_vignette  apply_noise   apply_channel_gain
        (in this order, skipping disabled entries)
```

## How it works in this project

### The filter structs

[`src/filter_stack.hpp`](../src/filter_stack.hpp) defines one small struct per
filter. Examples:

```cpp
struct RedGain { int percent = 100; };   // 0..200
struct Brightness { int amount = 0; };   // -100..100
struct Gamma { int percent = 100; };     // 20..300
struct Border { int width = 5; };        // 0..20
```

All are plain value types with default member values. They carry no pointers,
no OpenCV images, and no heap-allocated state.

The `Filter` alias lists every alternative in a `std::variant`. `FilterEntry`
pairs a `Filter` with an enabled flag, and `FilterStack` is a vector of entries.

### `FilterKind` and categories

`FilterKind` mirrors the variant list as an enum. It is used when the UI needs
to instantiate a filter from the add-filter picker: `make_filter(kind)` returns
the correctly default-initialized `Filter`.

`FilterCategory` groups `FilterKind` values into the UI's **Color**, **Tone**,
**Detail**, and **Effects** categories. `filter_category_count()` and
`filter_category(index)` expose those groups to the picker and CLI listing.

### Metadata helpers

Because the filter types differ, generic code asks `filter_stack.cpp` for
properties instead of switching on types everywhere:

- `filter_name(filter)` — display and recipe name
- `filter_description(filter)` — help/details text
- `filter_min(filter)`, `filter_max(filter)`, `filter_default(filter)` — range
  and reset values
- `filter_value(filter)`, `set_filter_value(filter, value)` — read/write the
  single integer parameter
- `adjust_filter(filter, direction, step)` — clamped adjustment
- `filter_step(filter)` — adjustment step metadata

Recipes use the same names and ranges; the UI uses the same metadata to draw
slider bars and validation hints; the renderer dispatches on the variant
alternative.

### Snapshot-friendly design

Because `FilterStack` owns all entries by value, copying it copies the complete
edit description. `Editor` stores `FilterStack` snapshots for undo/redo without
touching pixels. See lesson 05 for how those snapshots are managed.

### Adding a new filter

Adding a filter touches several consistent places:

1. Add a parameter struct in `filter_stack.hpp`.
2. Add it to the `Filter` variant and `FilterKind` enum.
3. Add its metadata: name, description, min/max/default, get/set/adjust.
4. Add it to a category in the category table.
5. Add rendering code in `renderer.cpp`'s `std::visit` dispatch.
6. The UI picker, slider display, recipes, and CLI filter listing inherit it
   through the metadata helpers.

## Why we chose it / tradeoffs

- **`std::variant` over inheritance:** filters are passive data, not objects
  with behavior and lifetime. Plain structs are easy to copy, compare, serialize,
  and snapshot; the renderer remains the single place that knows how to apply
  effects.
- **One integer parameter per filter in this version:** keeps sliders, recipes,
  and undo simple. Filters that need multiple parameters would need a larger
  parameter representation.
- **Vector order as execution order:** makes reordering, yanking, pasting, and
  rendering straightforward; no separate order field can get out of sync.
- **Metadata helpers instead of duplicate switches:** the UI and recipe parser
  do not need to know every variant type to display or validate a value.
- **Disabled entries stay in the stack:** toggling `x` preserves position and
  parameters while skipping rendering, so re-enabling is exact.

## Common gotchas

- The variant alternative order and renderer's `if constexpr` dispatch must stay
  in sync. Adding a struct without a dispatch branch falls through to the final
  `else` in the visitor (currently border), which is a subtle bug risk.
- OpenCV uses BGR channel order; the renderer maps red gain to channel 2, green
  to 1, and blue to 0.
- Order matters: applying grayscale before or after red gain is visible.
- `FilterStack` copies are deep copies of the variant entries; there is no
  shared pixel data to worry about.
- Filter names used in recipes must be lowercase names from `kind_name`.

## Check yourself

- Why is order stored as the vector index instead of a field in each filter
  struct?
- What information does `FilterKind` provide that `Filter` alone does not?
- Why can `Editor` snapshot a whole filter stack cheaply?
- What must be updated when adding a new filter type?

## Optional hands-on

Run `./build/deadpixel --list-filters` and compare the printed categories and
names with the `FilterKind` list and category tables in
[`src/filter_stack.hpp`](../src/filter_stack.hpp). Then add the same filter
twice at different positions in a stack and toggle one off with `x`.
