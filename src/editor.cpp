#include "editor.hpp"

#include <algorithm>

const filters::FilterEntry* Editor::selected_entry() const
{
    if (selected_ < 0 || selected_ >= size()) {
        return nullptr;
    }
    return &stack_[static_cast<size_t>(selected_)];
}

const filters::Filter* Editor::selected_filter() const
{
    const filters::FilterEntry* entry = selected_entry();
    return entry == nullptr ? nullptr : &entry->filter;
}

bool Editor::selected_enabled() const
{
    const filters::FilterEntry* entry = selected_entry();
    return entry != nullptr && entry->enabled;
}

void Editor::clamp_selection()
{
    if (stack_.empty()) {
        selected_ = 0;
        selected_param_ = 0;
    } else {
        selected_ = std::clamp(selected_, 0, size() - 1);
        const int params =
            filters::filter_param_count(stack_[static_cast<size_t>(selected_)].filter);
        selected_param_ = std::clamp(selected_param_, 0, params - 1);
    }
}

void Editor::break_adjust_run()
{
    adjust_run_ = false;
    adjust_index_ = -1;
}

void Editor::checkpoint()
{
    break_adjust_run();
    undo_.push_back(Snapshot{stack_, transform_});
    redo_.clear();
}

void Editor::select_next()
{
    break_adjust_run();
    if (stack_.empty()) {
        return;
    }
    const filters::FilterEntry& entry =
        stack_[static_cast<size_t>(selected_)];
    const int params = filters::filter_param_count(entry.filter);
    if (selected_param_ + 1 < params) {
        selected_param_++;
        return;
    }
    if (selected_ + 1 < size()) {
        selected_++;
        selected_param_ = 0;
    }
}

void Editor::select_prev()
{
    break_adjust_run();
    if (stack_.empty()) {
        return;
    }
    if (selected_param_ > 0) {
        selected_param_--;
        return;
    }
    if (selected_ > 0) {
        selected_--;
        const filters::FilterEntry& entry =
            stack_[static_cast<size_t>(selected_)];
        selected_param_ =
            filters::filter_param_count(entry.filter) - 1;
    }
}

bool Editor::adjust_selected(int direction, int step)
{
    if (selected_ < 0 || selected_ >= size()) {
        return false;
    }
    if (!adjust_run_ || adjust_index_ != selected_) {
        checkpoint();
        adjust_run_ = true;
        adjust_index_ = selected_;
    }
    filters::adjust_filter_param(
        stack_[static_cast<size_t>(selected_)].filter, selected_param_,
        direction, step);
    return true;
}

void Editor::add_filter(filters::FilterKind kind)
{
    add_filter(filters::make_filter(kind));
}

void Editor::add_filter(filters::Filter filter)
{
    checkpoint();
    stack_.push_back(filters::FilterEntry{std::move(filter), true});
    selected_ = size() - 1;
    selected_param_ = 0;
}

bool Editor::set_selected_text(const std::string& text)
{
    const filters::FilterEntry* entry = selected_entry();
    if (entry == nullptr || !filters::filter_param_is_text(entry->filter, 0)) {
        return false;
    }
    if (filters::filter_param_text(entry->filter, 0) == text) {
        return false;
    }
    checkpoint();
    filters::set_filter_param_text(
        stack_[static_cast<size_t>(selected_)].filter, 0, text);
    return true;
}

bool Editor::delete_selected()
{
    if (stack_.empty()) {
        return false;
    }
    checkpoint();
    clipboard_ = stack_[static_cast<size_t>(selected_)];
    stack_.erase(stack_.begin() + selected_);
    selected_param_ = 0;
    clamp_selection();
    return true;
}

bool Editor::yank_selected()
{
    const filters::FilterEntry* entry = selected_entry();
    if (entry == nullptr) {
        return false;
    }
    break_adjust_run();
    clipboard_ = *entry;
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
    selected_param_ = 0;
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
    selected_param_ = 0;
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

bool Editor::toggle_selected()
{
    if (stack_.empty()) {
        return false;
    }
    checkpoint();
    filters::FilterEntry& entry = stack_[static_cast<size_t>(selected_)];
    entry.enabled = !entry.enabled;
    return true;
}

bool Editor::clear_stack()
{
    if (stack_.empty() && transform_.is_identity()) {
        return false;
    }
    checkpoint();
    stack_.clear();
    selected_ = 0;
    selected_param_ = 0;
    transform_ = transforms::Transform{};
    return true;
}

void Editor::replace_stack(filters::FilterStack stack)
{
    checkpoint();
    stack_ = std::move(stack);
    selected_ = 0;
    selected_param_ = 0;
    clamp_selection();
}

bool Editor::begin_transform_session()
{
    if (transform_session_) {
        return false;
    }
    checkpoint();
    transform_backup_ = transform_;
    transform_session_ = true;
    return true;
}

void Editor::update_transform(const transforms::Transform& transform)
{
    if (transform_ == transform) {
        return;
    }
    if (!transform_session_) {
        checkpoint();
    }
    transform_ = transform;
}

bool Editor::end_transform_session(bool commit)
{
    if (!transform_session_) {
        return false;
    }
    transform_session_ = false;
    if (!commit) {
        transform_ = transform_backup_;
    }
    if (!commit || transform_ == transform_backup_) {
        if (!undo_.empty()) {
            undo_.pop_back();
        }
    }
    return true;
}

bool Editor::undo()
{
    if (undo_.empty()) {
        return false;
    }
    break_adjust_run();
    redo_.push_back(Snapshot{stack_, transform_});
    Snapshot snapshot = std::move(undo_.back());
    undo_.pop_back();
    stack_ = std::move(snapshot.stack);
    transform_ = snapshot.transform;
    clamp_selection();
    return true;
}

bool Editor::redo()
{
    if (redo_.empty()) {
        return false;
    }
    break_adjust_run();
    undo_.push_back(Snapshot{stack_, transform_});
    Snapshot snapshot = std::move(redo_.back());
    redo_.pop_back();
    stack_ = std::move(snapshot.stack);
    transform_ = snapshot.transform;
    clamp_selection();
    return true;
}
