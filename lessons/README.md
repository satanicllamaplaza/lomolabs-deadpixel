# DeadPixel Lessons

LomoLabs DeadPixel is an interactive terminal photo editor. It loads a source
image, keeps it immutable, and renders previews and saves by applying an ordered
filter stack and a non-destructive geometry transform. The interface uses
ncurses for panes and controls and the Kitty graphics protocol for the splash
image and live preview.

These lessons cover the v1.0.1 release state. They focus on the architecture and
decisions in this repository; the unchecked roadmap items and `references/`
scratch code are intentionally out of scope.

## Reading order

1. [Lesson 01 — What DeadPixel Does and Architecture Overview](01_what_deadpixel_does.md)
2. [Lesson 02 — Filter Stack Data Model](02_filter_stack_data_model.md)
3. [Lesson 03 — Non-Destructive Rendering Pipeline](03_non_destructive_rendering_pipeline.md)
4. [Lesson 04 — Geometry and Crop Mode](04_geometry_and_crop_mode.md)
5. [Lesson 05 — Editor State, Undo/Redo, and Controls](05_editor_state_undo_and_controls.md) — **deep dive**
6. [Lesson 06 — Recipes and Validation](06_recipes_and_validation.md)
7. [Lesson 07 — Ncurses UI and Kitty Graphics](07_ncurses_ui_and_kitty_graphics.md)
8. [Lesson 08 — Command Mode, Saving, and CLI](08_command_mode_saving_and_cli.md)
9. [Lesson 09 — Themes and Persistent Settings](09_themes_and_persistent_settings.md)
10. [Lesson 10 — Build, Packaging, and Release](10_build_packaging_and_release.md)

## Progress checklist

- [ ] [01 — What DeadPixel Does and Architecture Overview](01_what_deadpixel_does.md)
- [ ] [02 — Filter Stack Data Model](02_filter_stack_data_model.md)
- [ ] [03 — Non-Destructive Rendering Pipeline](03_non_destructive_rendering_pipeline.md)
- [ ] [04 — Geometry and Crop Mode](04_geometry_and_crop_mode.md)
- [ ] [05 — Editor State, Undo/Redo, and Controls](05_editor_state_undo_and_controls.md)
- [ ] [06 — Recipes and Validation](06_recipes_and_validation.md)
- [ ] [07 — Ncurses UI and Kitty Graphics](07_ncurses_ui_and_kitty_graphics.md)
- [ ] [08 — Command Mode, Saving, and CLI](08_command_mode_saving_and_cli.md)
- [ ] [09 — Themes and Persistent Settings](09_themes_and_persistent_settings.md)
- [ ] [10 — Build, Packaging, and Release](10_build_packaging_and_release.md)

## Current state

Version 1.0.1 is released under GPL-3.0-or-later. The repository includes
CMake build/install rules, CPack `.deb` packaging, a CI build workflow, and a
tag-triggered release workflow for Linux x86_64 tarballs and Ubuntu 22.04/24.04
`.deb` packages. Lessons are updated if the project changes.
