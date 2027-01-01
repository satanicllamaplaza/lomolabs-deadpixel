---
project: deadpixel
lesson: 04
title: Geometry and Crop Mode
topics: [non_destructive_editing, geometry, cropping, image_transforms, editor_state]
status: unread
updated: 2027-01-01
---

# Lesson 04: Geometry and Crop Mode

## Goal

Understand how DeadPixel stores crop, rotation, flip, and straighten as data,
applies them in a fixed order before filters, and edits them interactively in a
cancelable crop session.

## Big picture

Geometry changes the image's dimensions and aspect ratio, so it is kept in its
own `transforms::Transform` struct rather than mixed into the filter stack.
Nothing is cropped or rotated permanently. During rendering, the transform is
applied to the source image first; filters then run on the resulting image.

The interactive crop mode edits a **copy** of the current transform through the
same `Editor` state used for filters. Enter commits the session as one undo
step; Esc restores the previous transform. Crop boxes are stored in normalized
0..1 coordinates so they remain meaningful at preview and full resolution.

## Key terms

- **`Transform`** — plain struct with rotation (0/90/180/270), horizontal and
  vertical flip flags, straighten (-45..45 degrees), and normalized crop
  rectangle (`crop_x`, `crop_y`, `crop_w`, `crop_h`).
- **Identity transform** — no rotation, no flips, no straighten, full-frame
  crop; `is_identity()` detects it.
- **Normalized crop** — crop coordinates are fractions of the transformed image,
  not pixels.
- **Aspect preset** — crop ratio options `Free`, `1:1`, `4:3`, `3:2`, `16:9`.
- **Transform session** — `Editor` transaction used by crop mode so preview
  changes do not create many undo entries and cancel can restore the original.

## Diagram

```text
original image
     │
     ▼
 straighten (warpAffine, expands canvas to bounding box)
     │
     ▼
 rotate 90/180/270 (cv::rotate)
     │
     ▼
 flip horizontal / vertical (cv::flip)
     │
     ▼
 crop normalized rectangle (clamped to image bounds)
     │
     ▼
 transformed image ──► apply enabled filters
```

## How it works in this project

### The Transform data type

[`src/transform.hpp`](../src/transform.hpp) defines the struct and equality
helpers:

```cpp
struct Transform
{
    int rotation = 0;      // 0, 90, 180, 270 clockwise
    bool flip_h = false;
    bool flip_v = false;
    int straighten = 0;    // -45..45
    double crop_x = 0.0;
    double crop_y = 0.0;
    double crop_w = 1.0;
    double crop_h = 1.0;
};
```

Equality (`operator==`) matters because the editor compares transforms to avoid
empty undo checkpoints and the renderer keys its preview cache on transform
changes.

### Applying geometry

`apply_transform()` in [`src/renderer.cpp`](../src/renderer.cpp) runs the steps
in a fixed order:

1. **Straighten:** if non-zero, build a rotation matrix around the image center,
   compute the expanded bounding-box size so no corners are lost, adjust the
   translation to recenter, and `cv::warpAffine` with `BORDER_REPLICATE`.
2. **Right-angle rotation:** normalize degrees and call `cv::rotate` for 90,
   180, or 270 clockwise.
3. **Flips:** `cv::flip` horizontally and/or vertically.
4. **Crop:** clamp normalized values, convert to pixel rectangle, clamp to image
   bounds with at least 1×1 size, and clone the submatrix.

Identity transforms return a clone of the source. Applying geometry creates a
new working image; the original remains untouched.

### Crop mode in the UI

`ui_handle_key()` in [`src/ui.cpp`](../src/ui.cpp) tracks a `ModalMode::Crop`
state and a crop aspect index. Pressing `c` calls
`editor.begin_transform_session()` and enters crop mode. Keys edit a local copy
of the transform:

- `h/j/k/l` move the crop box by 0.02 normalized units.
- `H/L/K/J` resize the box.
- `p` cycles aspect presets and adjusts the box to match the requested ratio.
- `[` / `]` adjust straighten by ±1°, clamped to -45..45.
- `r` rotates 90° clockwise; `f`/`F` flip horizontal/vertical.
- Enter commits via `editor.end_transform_session(true)`.
- Esc cancels via `editor.end_transform_session(false)`.

Each change calls `editor.update_transform(transform)`. Because the editor is in
a transform session, it updates the live preview without pushing an undo entry
on every key. The helper functions `clamp_crop()`, `set_crop_aspect()`, and
`resize_crop()` keep the normalized rectangle valid for the current image
orientation/aspect.

### Aspect ratio and normalized coordinates

The crop rectangle is relative to the image *after* straighten/rotate/flip. The
UI computes the current image aspect from the original picture dimensions and
orientation, then converts normalized movement/resizing into crop values. Using
normalized values means one transform can be applied at preview resolution and
full resolution with the same crop.

### Undo integration

`Editor::begin_transform_session()` checkpoints the current stack+transform and
saves `transform_backup_`. `update_transform()` modifies the live transform
without re-checkpointing while the session is active.
`end_transform_session(true)` keeps the checkpoint if the transform changed;
canceling restores the backup and removes the empty checkpoint. Lesson 05
explains this transaction in detail.

## Why we chose it / tradeoffs

- **Geometry separate from filters:** crop/rotate change dimensions; filters
  mostly operate per-pixel on fixed dimensions. Keeping them separate keeps
  filter code simple and makes crop coordinates meaningful.
- **Fixed transform order:** a deterministic order (straighten, rotate, flip,
  crop) avoids state-dependent surprises and matches how the crop preview
  behaves.
- **Normalized crop:** works across preview scaling and full-resolution saves,
  and survives window resizing.
- **Straighten canvas expansion:** expanding the canvas avoids clipping corners
  while warping; users crop afterward if they want the original frame shape.
- **Session-based editing:** interactive crop changes should be one undo step,
  and cancel should leave no trace. A transaction session is simpler than
  recording every keypress.
- **No crop data in recipes:** recipes serialize filters only; geometry is not
  currently saved with them. That is a deliberate current limitation.

## Common gotchas

- The transform is applied before filters; a border or vignette is relative to
  the cropped image, not the original.
- Crop values are normalized fractions of the transformed image; changing
  rotation or straighten changes the effective pixel mapping.
- `straighten` rotates around the center and expands the canvas; it is not the
  same as the discrete 90° rotation control.
- `update_transform()` called outside a transform session creates a undo
  checkpoint for each changed value; use a session for interactive edits.
- Saving does not bake the transform destructively into an existing file; the
  source file remains unchanged and the output is a new file.
- Recipes do not include geometry/crop settings.

## Check yourself

- Why is crop stored in normalized coordinates rather than pixels?
- In what order are straighten, rotate, flip, and crop applied?
- What happens to the undo history when crop mode is canceled?
- Why can geometry not be represented as just another filter in the stack?
- Where in the code is aspect-ratio cropping enforced?

## Optional hands-on

Open `test_image.jpg`, press `c`, rotate and crop with `r`, `[`/`]`, and the
crop movement/resize keys, then press `Enter`. Undo once with `u` and verify the
geometry returns in a single step. Repeat and press `Esc` instead to confirm
nothing changes.
