---
project: deadpixel
lesson: 03
title: Non-Destructive Rendering Pipeline
topics: [non_destructive_editing, rendering_pipeline, opencv, preview_cache, image_formats]
status: unread
updated: 2027-01-01
---

# Lesson 03: Non-Destructive Rendering Pipeline

## Goal

Understand how DeadPixel keeps the source image immutable, applies geometry and
enabled filters in order, caches preview work, and writes full-resolution files.

## Big picture

`ImageRenderer` owns the loaded image. Rendering never changes that original;
it produces a new `cv::Mat` by:

1. Starting from the original (or a downscaled preview base).
2. Applying the geometry transform.
3. Visiting each stack entry in order, skipping disabled filters.
4. Returning the resulting image.

The same `render()` function supports both live preview and saving. Preview
passes `max_width`/`max_height` to trigger downscaling and caches; save passes
no limits so it renders at full source resolution.

## Key terms

- **Immutable source** — `original_`, loaded once as 8-bit BGR and never
  modified after loading.
- **Preview base cache** — a downscaled copy of the source sized to the current
  preview pane, reused across edits.
- **Transform cache** — the preview base after geometry; reused until the
  geometry changes.
- **Filter dispatch** — `std::visit` over the `Filter` variant calling the
  matching `apply_*` function.
- **Bypass preview** — `X` toggles a preview-only render of the original,
  handled in `main.cpp` by rendering identity geometry and an empty stack.

## Diagram

```text
original_ (immutable, full resolution)
   │
   ├── preview request (max_width, max_height)
   │      ▼
   │   preview_base_ (scaled once per preview size)
   │      ▼
   │   preview_transformed_ (cached per geometry)
   │      ▼ clone
   │   working image
   │      ▼ apply enabled filters in stack order
   │   preview image ──► encode_png() ──► Kitty preview
   │
   └── save request (no max size)
          ▼
       apply_transform(original_, transform)
          ▼
       apply enabled filters in stack order
          ▼
       full-resolution output ──► cv::imwrite (format quality)
```

## How it works in this project

The implementation is in [`src/renderer.cpp`](../src/renderer.cpp) and
[`src/renderer.hpp`](../src/renderer.hpp).

### Loading and resetting caches

`ImageRenderer::load()` reads the file with `cv::imread(path, cv::IMREAD_COLOR)`
and returns an error string if the image is empty. On success it replaces
`original_`, records `source_path_`, and releases the preview caches so the next
render regenerates them for the new image.

### Geometry first, then filters

`render()` calls `apply_transform()` before iterating the stack. Filters whose
amounts create blurs, vignettes, borders, or pixel noise operate on the
transformed image dimensions and content. The crop coordinates are normalized,
so they remain valid through resizing for preview. Lesson 04 covers geometry.

### Preview downscale and caching

When both `max_width` and `max_height` are positive (preview mode):

- The source is downscaled with `cv::resize(..., INTER_AREA)` to fit within the
  requested preview pixels, or cloned if it already fits smaller.
- `preview_base_` is cached alongside its width/height.
- `preview_transformed_ = apply_transform(preview_base_, transform)` is cached
  and only recomputed when the transform changes.
- `working = preview_transformed_.clone()` gives the filter stage a private
  image to mutate.

When either limit is zero (full render/save), geometry is applied directly to
`original_` and no preview cache is involved.

### Applying filters

The stack loop skips entries with `enabled == false`. For each enabled filter,
`std::visit` dispatches on the variant alternative and calls an `apply_*`
function. Examples:

- RGB gains split BGR channels, scale one channel, and merge.
- Brightness/contrast/exposure use `cv::Mat::convertTo`.
- Gamma builds a 256-entry lookup table and applies `cv::LUT`.
- Noise uses a deterministic per-pixel hash (`pixel_noise(x, y)`) so the same
  seed/settings produce the same grain on preview and save.
- Blur variants use Gaussian, box, motion kernel, or radial transforms.
- Vignette, light leak, bloom, chroma aberration, CRT, glitch, and border are
  custom pixel loops or matrix operations.

Each helper mutates `working` in place, so stack order is the execution order.

### Saving and formats

`ImageRenderer::save_image()` calls `render()` with no preview limits, then
picks `cv::imwrite` parameters:

- `.jpg` / `.jpeg`: `IMWRITE_JPEG_QUALITY`, clamped 1–100
- `.webp`: `IMWRITE_WEBP_QUALITY`, clamped 1–100
- PNG, BMP, TIFF: no lossy quality parameter

If the render is empty, save returns false. The UI/main layer chooses and
validates the destination path and handles overwrite decisions.

### Encoded PNG previews

`encode_png()` uses `cv::imencode(".png", image, out)` to produce bytes for the
Kitty graphics protocol. The renderer only encodes PNG bytes; turning them into
terminal escape output is the UI layer's job.

### Bypass preview

`Editor::bypass_preview()` is a preview-only flag. In `main.cpp`, when it is
true, `refresh_preview()` renders `identity transform + empty stack` from the
same renderer. Saving still uses the real editor transform and stack. This keeps
the bypass path honest without adding a second renderer mode.

## Why we chose it / tradeoffs

- **Immutable source + fresh render:** guarantees non-destructive editing and
  makes undo simple; re-rendering always starts from the exact original.
- **Preview downscale before filters:** fast interactive preview on large
  photos. The tradeoff is that preview and save can differ slightly in
  pixel-level noise/blur detail because dimensions differ; the algorithm/settings
  are the same.
- **Cache transform separately from filter pass:** moving sliders does not
  redo geometry, and changing crop does not redo base scaling.
- **Deterministic noise:** preview and save should look consistent, and the same
  edits should be repeatable.
- **Single renderer for preview and save:** reduces divergence between what the
  user sees and what gets written.
- **PNG for preview transport:** Kitty accepts PNG bytes directly, so no raw
  pixel protocol is needed.

## Common gotchas

- The preview is downscaled and filters that depend on image size (blur radius,
  border width, CRT scanlines) scale differently at preview vs full resolution;
  save output is the authoritative result.
- `working` must be a copy/clone before in-place filters; mutating `original_`
  directly would corrupt the source.
- `std::visit` dispatch must cover every variant alternative.
- OpenCV channel order is BGR, not RGB.
- `encode_png` is for preview bytes; `save_image` is for files and handles
  lossy quality.
- Bypass affects only the preview; saving uses the stack.

## Check yourself

- Why does `render()` clone the cached transformed preview before applying
  filters?
- When is `preview_base_` recomputed, and when is `preview_transformed_`
  recomputed?
- What is the difference between `render(..., max_width, max_height)` and
  `save_image()`?
- How does bypass preview avoid duplicating renderer logic?
- Why is deterministic noise useful for preview/save consistency?

## Optional hands-on

Run DeadPixel on `test_image.jpg`, press `X` to compare the original preview
with the edited preview, then save. Confirm the saved file includes filters
even though bypass was toggled. Read `refresh_preview()` in
[`src/main.cpp`](../src/main.cpp) to see how the bypass render is constructed.
