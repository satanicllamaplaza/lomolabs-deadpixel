#include "editor.hpp"

#include <algorithm>

const filters::Filter* Editor::selected_filter() const
{
    if (selected_ < 0 || selected_ >= size()) {
        return nullptr;
    }
    return &stack_[static_cast<size_t>(selected_)];
}

void Editor::clamp_selection()
{
    if (stack_.empty()) {
        selected_ = 0;
    } else {
        selected_ = std::clamp(selected_, 0, size() - 1);
    }
}

void Editor::checkpoint()
{
    undo_.push_back(stack_);
    redo_.clear();
}

void Editor::select_next()
{
    if (!stack_.empty() && selected_ + 1 < size()) {
        selected_++;
    }
}

void Editor::select_prev()
{
    if (!stack_.empty() && selected_ > 0) {
        selected_--;
    }
}

bool Editor::adjust_selected(int direction)
{
    if (selected_ < 0 || selected_ >= size()) {
        return false;
    }
    checkpoint();
    filters::adjust_filter(stack_[static_cast<size_t>(selected_)], direction);
    return true;
}

void Editor::add_filter(filters::FilterKind kind)
{
    checkpoint();
    stack_.push_back(filters::make_filter(kind));
    selected_ = size() - 1;
}

bool Editor::delete_selected()
{
    if (stack_.empty()) {
        return false;
    }
    checkpoint();
    clipboard_ = stack_[static_cast<size_t>(selected_)];
    stack_.erase(stack_.begin() + selected_);
    clamp_selection();
    return true;
}

bool Editor::yank_selected()
{
    const filters::Filter* filter = selected_filter();
    if (filter == nullptr) {
        return false;
    }
    clipboard_ = *filter;
    return true;
}

bool Editor::paste_after()
{
    if (!clipboard_.has_value()) {
        return false;
    }
    checkpoint();
    const int position = stack_.empty() ? 0 : selected_ + 1;
    stack_.insert(stack_.begin() + position, *clipboard_);
    selected_ = position;
    return true;
}

bool Editor::paste_before()
{
    if (!clipboard_.has_value()) {
        return false;
    }
    checkpoint();
    const int position = stack_.empty() ? 0 : selected_;
    stack_.insert(stack_.begin() + position, *clipboard_);
    selected_ = position;
    return true;
}

bool Editor::move_selected(int direction)
{
    if (stack_.empty()) {
        return false;
    }
    const int target = selected_ + direction;
    if (target < 0 || target >= size()) {
        return false;
    }
    checkpoint();
    std::swap(stack_[static_cast<size_t>(selected_)],
              stack_[static_cast<size_t>(target)]);
    selected_ = target;
    return true;
}

bool Editor::undo()
{
    if (undo_.empty()) {
        return false;
    }
    redo_.push_back(stack_);
    stack_ = std::move(undo_.back());
    undo_.pop_back();
    clamp_selection();
    return true;
}

bool Editor::redo()
{
    if (redo_.empty()) {
        return false;
    }
    undo_.push_back(stack_);
    stack_ = std::move(redo_.back());
    redo_.pop_back();
    clamp_selection();
    return true;
}
