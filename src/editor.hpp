#pragma once

#include <optional>
#include <vector>

#include "filter_stack.hpp"
#include "transform.hpp"

// Editable document state. The original image never lives here; undo/redo
// snapshots only the filter stack and non-destructive geometry transform.
class Editor
{
public:
    const filters::FilterStack& stack() const { return stack_; }
    int size() const { return static_cast<int>(stack_.size()); }
    bool empty() const { return stack_.empty(); }
    int selected() const { return selected_; }
    int selected_param() const { return selected_param_; }
    const filters::FilterEntry* selected_entry() const;
    const filters::Filter* selected_filter() const;
    bool selected_enabled() const;

    const std::optional<filters::FilterEntry>& clipboard() const
    {
        return clipboard_;
    }

    const transforms::Transform& transform() const { return transform_; }
    bool bypass_preview() const { return bypass_preview_; }
    void toggle_bypass_preview() { bypass_preview_ = !bypass_preview_; }

    void select_next();
    void select_prev();
    bool adjust_selected(int direction, int step);

    void add_filter(filters::FilterKind kind);
    void add_filter(filters::Filter filter);
    bool set_selected_text(const std::string& text);
    bool delete_selected();
    bool yank_selected();
    bool paste_after();
    bool paste_before();
    bool move_selected(int direction);
    bool toggle_selected();
    bool clear_stack();
    void replace_stack(filters::FilterStack stack);

    bool begin_transform_session();
    void update_transform(const transforms::Transform& transform);
    bool end_transform_session(bool commit);

    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    bool undo();
    bool redo();

private:
    struct Snapshot
    {
        filters::FilterStack stack;
        transforms::Transform transform;
    };

    void checkpoint();
    void break_adjust_run();
    void clamp_selection();

    filters::FilterStack stack_;
    int selected_ = 0;
    int selected_param_ = 0;
    std::optional<filters::FilterEntry> clipboard_;
    transforms::Transform transform_;
    transforms::Transform transform_backup_;
    bool transform_session_ = false;
    bool bypass_preview_ = false;
    std::vector<Snapshot> undo_;
    std::vector<Snapshot> redo_;
    bool adjust_run_ = false;
    int adjust_index_ = -1;
};
