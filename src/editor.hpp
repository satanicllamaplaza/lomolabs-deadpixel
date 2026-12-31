#pragma once

#include <optional>
#include <vector>

#include "filter_stack.hpp"

// Editable document state. The original image never lives here; undo/redo
// snapshots only the ordered filter stack.
class Editor
{
public:
    const filters::FilterStack& stack() const { return stack_; }
    int size() const { return static_cast<int>(stack_.size()); }
    bool empty() const { return stack_.empty(); }
    int selected() const { return selected_; }
    const filters::Filter* selected_filter() const;

    const std::optional<filters::Filter>& clipboard() const { return clipboard_; }

    void select_next();
    void select_prev();
    bool adjust_selected(int direction);

    void add_filter(filters::FilterKind kind);
    bool delete_selected();
    bool yank_selected();
    bool paste_after();
    bool paste_before();
    bool move_selected(int direction);

    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    bool undo();
    bool redo();

private:
    void checkpoint();
    void clamp_selection();

    filters::FilterStack stack_;
    int selected_ = 0;
    std::optional<filters::Filter> clipboard_;
    std::vector<filters::FilterStack> undo_;
    std::vector<filters::FilterStack> redo_;
};
