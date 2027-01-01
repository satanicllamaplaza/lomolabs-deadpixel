---
project: deadpixel
lesson: 05
title: Editor State, Undo/Redo, and Controls
topics: [editor_state, undo_redo, snapshots, command_pattern, state_transactions, vim_controls]
status: unread
updated: 2027-01-01
---

# Lesson 05: Editor State, Undo/Redo, and Controls

> **Deep dive.** This lesson follows the editable document model in
> [`src/editor.hpp`](../src/editor.hpp) and
> [`src/editor.cpp`](../src/editor.cpp) in detail: what is stored, which
> operations create history entries, how continuous adjustments collapse into
> one undo step, and how crop mode uses a transaction.

## Goal

Understand why `Editor` owns only metadata rather than pixels, how every
mutating operation checks in with undo/redo, how the adjust-run and transform
session heuristics make history feel natural, and how vim-style keys map onto
editor methods.

## Big picture

DeadPixel's `Editor` is the document model and state machine for everything the
user can change. It knows about:

- the ordered filter stack and the selected stack index;
- a yank/clipboard register holding a copied filter entry;
- the non-destructive geometry `Transform`;
- undo and redo stacks of snapshots;
- a few pieces of transient UI/editing state (crop session, bypass preview,
  adjustment-run grouping).

The source image lives in `ImageRenderer`, never in `Editor`. A snapshot is
therefore just a copy of the filter stack plus the transform — small plain-data
values. Undo/redo swaps snapshots, and the renderer re-renders from the
immutable source afterward.

The UI layer translates key presses into `Editor` method calls and returns a
`UiEvent` (`Changed`, `Redraw`, `Quit`, `Save`, etc.). `main.cpp` decides what
to do with events: redraw panes, re-render preview, save files. `Editor` itself
does no ncurses, OpenCV, or file I/O.

## Key terms

- **Snapshot** — `{ FilterStack stack; Transform transform; }`, the complete
  editable document state at a point in time (excluding selection, clipboard,
  bypass preview, and session flags).
- **Checkpoint** — saves the current snapshot onto the undo stack and clears the
  redo stack.
- **Undo stack** — past snapshots, most recent at the back.
- **Redo stack** — snapshots moved aside by undo, most recent at the back.
- **Adjust run** — a sequence of value changes to the same selected filter that
  should collapse into one undo step.
- **Transform session** — an explicit begin/update/commit-or-cancel transaction
  used by crop mode.
- **Clipboard register** — optional copied `FilterEntry` used by `y`, `d`, `p`,
  and `P`.
- **Bypass preview** — transient flag for showing the original in the preview
  without changing the stack.

## Diagram

```text
                     Editor
   ┌─────────────────────────────────────────────┐
   │ stack_        : FilterStack                 │
   │ selected_     : int                         │
   │ clipboard_    : optional<FilterEntry>       │
   │ transform_    : Transform                   │
   │ bypass_preview_: bool                       │
   │                                              │
   │ undo_ : vector<Snapshot>  ←───────────┐     │
   │ redo_ : vector<Snapshot>  ────────────┘     │
   │ adjust_run_, adjust_index_                  │
   │ transform_session_, transform_backup_       │
   └─────────────────────────────────────────────┘
              ▲                         │
              │ keys                    │ UiAction event
        ui_handle_key()                 ▼
                                    main.cpp
                              (render / save / prompt)
```

```text
Snapshot contents:
  stack:  [Vignette 50][Grain 30][RedGain 120]
  transform: rotation=0 flips=false straighten=0 crop 0,0,1,1

Not in a snapshot:
  selected index, clipboard, bypass preview, transform_session flag
```

## How it works in this project

### 1. What `Editor` stores

From [`editor.hpp`](../src/editor.hpp):

| Field | Purpose | In snapshot? |
| --- | --- | --- |
| `stack_` | Ordered `FilterStack` | Yes |
| `selected_` | Current stack index | No (clamped after history changes) |
| `clipboard_` | Copied `FilterEntry` for paste | No |
| `transform_` | Current geometry | Yes |
| `bypass_preview_` | Preview-original toggle | No |
| `undo_` / `redo_` | History stacks | No |
| `adjust_run_`, `adjust_index_` | Coalesce continuous adjustments | No |
| `transform_session_`, `transform_backup_` | Crop transaction | No |

Selection accessors are defensive: if the stack is empty or `selected_` is out
of range, `selected_entry()` and `selected_filter()` return `nullptr`.
`clamp_selection()` resets to 0 for an empty stack and clamps to `[0, size-1]`
otherwise.

### 2. The checkpoint mechanism

Everything in history flows through `checkpoint()`:

```cpp
void Editor::checkpoint()
{
    break_adjust_run();
    undo_.push_back(Snapshot{stack_, transform_});
    redo_.clear();
}
```

Three things happen:

1. Any active adjustment run ends (the next adjustment will open a new undo
   step).
2. The current `stack_` and `transform_` are copied onto `undo_`.
3. The redo stack is cleared — a new action after undo discards the old future,
   just like a text editor.

Notice what is **not** copied: selection, clipboard, bypass flag, session flags.
Those are presentation/transient state; history only owns the editable document.

### 3. Every mutating operation

Most public methods follow one of two patterns:

| Operation | Checkpoint? | Other state changes |
| --- | --- | --- |
| `select_next` / `select_prev` | No | Ends adjust run; moves selection within bounds |
| `adjust_selected` | First step only | Writes new filter value; groups continuous changes |
| `add_filter` | Yes | Appends default filter; selects it |
| `delete_selected` | Yes (unless empty) | Copies entry to clipboard; erases; clamps selection |
| `yank_selected` | No | Copies entry to clipboard |
| `paste_after` / `paste_before` | Yes (if clipboard has value) | Inserts a copy; selects pasted entry |
| `move_selected` | Yes (if legal move) | Swaps with neighbor; selection follows |
| `toggle_selected` | Yes (unless empty) | Flips `enabled` |
| `clear_stack` | Yes (unless already empty & identity) | Clears stack, resets selection and transform |
| `replace_stack` | Yes | Moves new stack in; resets selection |
| `begin_transform_session` | Yes | Saves transform backup; starts session |
| `update_transform` in session | No | Updates live transform |
| `update_transform` outside session | Yes (unless unchanged) | Updates transform as a normal undoable edit |
| `end_transform_session` | May pop checkpoint | Commit keeps checkpoint if changed; cancel/no-op pops it |
| `undo` / `redo` | No | Swaps snapshots and clears adjust run |
| `toggle_bypass_preview` | No | Flips preview-only flag |

Read-only operations (`selected_entry`, `selected_filter`, `size`, `can_undo`,
`can_redo`) do not create history entries.

### 4. Undo and redo mechanics

`undo()`:

1. Return false if `undo_` is empty.
2. End any adjust run.
3. Push the *current* `Snapshot{stack_, transform_}` onto `redo_`.
4. Move the top undo snapshot out (`std::move`), pop it.
5. Assign `stack_` and `transform_` from that snapshot.
6. Clamp selection to the restored stack size.

`redo()` is the mirror image: push current to `undo_`, move/pop top `redo_`,
restore, clamp selection.

Because snapshots hold full copies of the stack and transform, undo does not
need to know what operation produced a snapshot. Adding a filter, reordering,
toggling, adding geometry, or loading a recipe all undo the same way.

`std::move` avoids duplicating the vector payload when restoring; the current
state is copied into the opposite stack first so history stays complete.

### 5. Selection and clipboard details

Selection is a plain integer index into `stack_`. It is intentionally *not*
part of snapshots. After undo/redo or deletion, `clamp_selection()` makes sure
the index points at a valid entry (or 0 when empty), but the original selected
item is not restored by undo. This keeps snapshots minimal and avoids surprising
"undo also moves my cursor" behavior.

The clipboard is `std::optional<filters::FilterEntry>`. Key behaviors:

- `y` copies the selected entry without modifying the document (no checkpoint).
- `d` copies the selected entry *and* erases it (one checkpoint).
- `p` inserts a copy after the selected index (or index 0 in an empty stack).
- `P` inserts before the selected index (or 0 in an empty stack).
- Pasted entries become selected; they are value copies, so later edits to one
  do not change the other.
- The clipboard is not part of snapshots: undo/redo does not alter it, and
  undoing a delete does not clear what was yanked.

### 6. Adjust-run grouping

Continuous `h`/`l`/`H`/`L` adjustments would otherwise create one undo entry per
keypress. `adjust_selected()` implements a simple heuristic:

```cpp
if (!adjust_run_ || adjust_index_ != selected_) {
    checkpoint();          // also clears adjust_run_
    adjust_run_ = true;
    adjust_index_ = selected_;
}
filters::adjust_filter(...);
```

- The first adjustment to a filter creates a checkpoint.
- Subsequent adjustments to the *same* selected filter skip checkpointing.
- Changing selection (`select_next` / `select_prev`), moving the selection,
  performing another checkpointed action, or calling undo/redo calls
  `break_adjust_run()`, ending the run.
- `checkpoint()` itself calls `break_adjust_run()`, so structural operations
  never accidentally merge with an adjustment run.

The result: holding `l` to nudge a value creates one undo step, while moving to
another filter and adjusting it starts a new step. The selection index is part
of the grouping key because the stack could theoretically be modified without
moving selection.

### 7. Transform session as a transaction

Crop mode is interactive and can produce dozens of transform updates. The
session API in `Editor` makes it a single undoable action:

```text
begin_transform_session()
  - fail if already in a session
  - checkpoint()                    // save pre-crop snapshot
  - transform_backup_ = transform_
  - transform_session_ = true

update_transform(new_transform)
  - ignore if equal
  - if not in session: checkpoint()  // normal standalone edit
  - transform_ = new_transform

end_transform_session(commit)
  - if not in session: return false
  - transform_session_ = false
  - if !commit: transform_ = transform_backup_
  - if !commit || transform_ == transform_backup_:
        undo_.pop_back()             // remove the speculative checkpoint
```

Key properties:

- **Commit with changes:** the checkpoint stays, so one `u` undoes the entire
  crop session.
- **Cancel:** transform restored to backup and the speculative checkpoint is
  popped — no empty undo step.
- **Commit with no change:** same cleanup; nothing was actually edited.
- **Standalone `update_transform`:** outside a session, every changed transform
  gets its own checkpoint. `main.cpp` uses this when `:open` resets geometry to
  identity.

The UI calls `begin_transform_session()` on `c`, routes crop keys through
`update_transform()`, commits on Enter, and cancels on Esc. The editor never
knows what a crop key is; it only knows "begin", "update", "commit/cancel".

### 8. Bypass preview is deliberately ephemeral

`toggle_bypass_preview()` flips `bypass_preview_`, and `main.cpp` checks it to
render either the real document or `identity transform + empty stack`. It is not
checkpointed, not snapshotted, and does not affect saving. This is a preview
mode, not an edit. If it were in snapshots, pressing `X` would create pointless
undo entries and saving would need special handling. Instead, the UI/event loop
owns the decision to show the original.

### 9. How vim-style controls map to `Editor`

In [`src/ui.cpp`](../src/ui.cpp), `ui_handle_key()` handles normal-mode keys:

| Key | Editor call / UI action | Event |
| --- | --- | --- |
| `j` / `k` | `select_next()` / `select_prev()` | Redraw |
| `h` / `l` | `adjust_selected(-1, 5)` / `(+1, 5)` | Changed if adjusted |
| `H` / `L` | `adjust_selected(-1, 1)` / `(+1, 1)` | Changed if adjusted |
| `a` | Open AddFilter modal; Enter calls `add_filter(kind)` | Changed |
| `x` | `toggle_selected()` | Changed |
| `d` | `delete_selected()` | Changed |
| `y` | `yank_selected()` | Redraw |
| `p` / `P` | `paste_after()` / `paste_before()` | Changed |
| `J` / `K` | `move_selected(+1)` / `(-1)` | Changed |
| `u` / `Ctrl-r` | `undo()` / `redo()` | Changed |
| `r` | `clear_stack()` | Changed |
| `c` | `begin_transform_session()` + Crop modal | Changed |
| `X` | `toggle_bypass_preview()` | Changed |
| `s` / `S` | SaveFormat modal; returns Save/SaveAs action | Redraw / event |

`UiEvent::Changed` tells `main.cpp` to redraw panes and re-render the preview.
`UiEvent::Redraw` only redraws panes (selection or modal changed). The editor
does not know about ncurses; the UI does not mutate the stack directly.

### 10. A walkthrough through one history sequence

Starting from an empty stack, identity transform:

1. **Add RedGain** (`a` → Color → Red gain):
   `add_filter()` checkpoints `{stack=[], transform=identity}` into `undo_`,
   appends `RedGain{100}`, selects index 0.
2. **Increase to 105, 110, 115** (`l` three times):
   First `l` checkpoints `{stack=[RedGain 100]}`; `adjust_run_=true`,
   `adjust_index_=0`. The next two `l` presses modify the same entry without new
   checkpoints. Undo now returns to RedGain 100 in one step.
3. **Add Vignette** (`a` → Effects → Vignette):
   `checkpoint()` ends the adjust run and pushes `{stack=[RedGain 115]}`.
   Stack becomes `[RedGain 115, Vignette 50]`, selected 1.
4. **Undo** (`u`):
   Current `[RedGain 115, Vignette 50]` moves to `redo_`; undo restores
   `{stack=[RedGain 115], transform=identity}`, selected clamped to 0. A second
   undo restores `{stack=[RedGain 100]}`. A third restores the empty stack.
5. **Redo** (`Ctrl-r`):
   Moves current state to `undo_`, restores the next redo snapshot. Selecting
   or editing after an undo would clear `redo_` via the next `checkpoint()`.
6. **Crop session:** pressing `c` checkpoints `{stack, transform}`, then crop
   keys call `update_transform()` without checkpoints. Enter commits; undo pops
   the crop in one step. Esc restores the backup and pops the speculative
   checkpoint, leaving history unchanged.

## Why we chose it / tradeoffs

- **Metadata snapshots instead of pixel snapshots:** copying a vector of small
  structs and a transform is tiny compared with image buffers, and re-rendering
  from the immutable source guarantees pixel correctness.
- **Value semantics over shared pointers:** every snapshot owns its own copies;
  there are no dangling aliases between undo states.
- **Separate transient state:** selection, clipboard, bypass, and sessions are
  not part of history; this keeps snapshots focused on the editable document and
  avoids surprising cursor/clipboard side effects during undo.
- **Adjust-run heuristic:** no timers or key-up events are available in the
  simple key loop, so grouping consecutive adjustments to the same selected
  filter is a pragmatic way to avoid history spam.
- **Explicit transform transaction:** crop mode is inherently modal; a
  begin/end API cleanly models one user action and supports cancel without
  touching history.
- **UI calls methods, not fields:** editor invariants (checkpointing, clamping,
  clipboard copying) stay in one place and are reused by keys and future
  commands.

## Common gotchas

- `checkpoint()` clears `redo_`. Any new edit after undo discards the redo
  future — expected, but worth remembering when testing.
- `selected_filter()` returns a pointer into the stack vector. Do not hold it
  across stack mutations/snapshots; call it again after editing.
- `delete_selected()` yanks into `clipboard_`; undoing the delete restores the
  filter but does not clear or alter the clipboard.
- `yank_selected()` does not create an undo entry because it does not change the
  document.
- Selection is not restored by undo/redo; only clamped. If you expect undo to
  put the cursor back exactly where it was, it will not.
- `begin_transform_session()` fails if a session is already active; nested
  sessions are not supported. `end_transform_session()` pops `undo_.back()`
  assuming the session's checkpoint is the top entry — do not create other
  checkpoints inside the session.
- Calling `update_transform()` outside a session can create a checkpoint per
  call; use a session for interactive multi-step changes.
- `bypass_preview_` is not saved and not undoable; it affects preview only.
- `clear_stack()` also resets geometry; it refuses only if the stack is empty
  *and* the transform is already identity.

## Check yourself

- What exactly is inside a `Snapshot`, and why are selection and clipboard absent?
- Why does `checkpoint()` clear the redo stack?
- If you adjust filter 0, select filter 1, and adjust filter 1, how many undo
  steps are created? Why?
- Why does canceling crop mode leave no undo entry?
- What happens to the selection after undoing a filter deletion?
- Why is bypass preview not part of undo/redo?
- Where does the UI enforce vim key behavior, and where does the editor enforce
  state invariants?

## Optional hands-on

Run DeadPixel on `test_image.jpg` and perform this sequence, checking the
status bar after each action:

1. Add a filter and press `l` five times. Press `u` once — the value should
   return to its pre-adjust value in one step.
2. Add a second filter, select the first, delete it with `d`, then press `p`
   after selecting another filter. Undo once with `u`; observe that the deletion
   is undone but the yanked entry remains available for pasting.
3. Enter crop mode with `c`, move/rotate a few times, press `Esc`. Confirm no
   undo entry was added. Repeat and press `Enter`; press `u` once and confirm
   the entire crop reverts.
4. Press `X` for bypass preview, then save with `s`. Confirm the saved file
   still has the real stack applied.
