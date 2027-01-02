#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "editor.hpp"

struct UiLayout
{
    int term_rows = 0;
    int term_cols = 0;
    int preview_rows = 0; // usable inner rows of preview pane
    int preview_cols = 0; // usable inner columns of preview pane
};

struct PictureInfo
{
    std::string filename;
    int width = 0;
    int height = 0;
};

enum class UiEvent
{
    None,
    Redraw,
    Changed,
    Save,
    SaveAs,
    Command,
    Quit,
};

struct UiAction
{
    UiEvent event = UiEvent::None;
    std::string extension; // chosen save format extension, e.g. ".png"
    int quality = 85;      // JPEG/WebP quality, 1..100

    UiAction() = default;
    UiAction(UiEvent e) : event(e) {}
    UiAction(UiEvent e, std::string ext)
        : event(e), extension(std::move(ext)) {}
    UiAction(UiEvent e, std::string ext, int q)
        : event(e), extension(std::move(ext)), quality(q) {}
};

bool ui_init(UiLayout* layout, const std::string& theme_name);
bool ui_resize(UiLayout* layout);
void ui_show_logo_preview();
void ui_draw_panes(const Editor& editor, const PictureInfo& info);
void ui_redraw_side(const Editor& editor);
void ui_set_status(const std::string& status);
bool ui_wait_for_valid_terminal();
void ui_set_default_quality(int quality);
bool ui_set_theme(const std::string& name, std::string& error);
std::string ui_current_theme();
void ui_set_icons_enabled(bool enabled);
bool ui_icons_enabled();
void ui_set_redraw_callback(std::function<void()> callback);
void ui_set_preview_refresh_callback(std::function<void()> callback);
void ui_show_preview(const std::vector<unsigned char>& png_bytes,
                     int display_cols, int display_rows);
int ui_read_key();
bool ui_is_resize_key(int key);
enum class OverwriteChoice
{
    Overwrite,
    NewFile,
    Cancel,
};

bool ui_prompt_save_path(std::string& path, const std::string& extension);
bool ui_prompt_open_path(std::string& path, const std::string& error);
bool ui_prompt_text_input(std::string& text);
OverwriteChoice ui_confirm_overwrite(const std::string& path,
                                     const std::string& new_path);
bool ui_prompt_command(std::string& command);
void ui_shutdown();

// Handles all non-save/non-save-as/non-quit keys, editing the editor state
// and UI modes (filter picker, save-format picker, crop mode) only.
UiAction ui_handle_key(int key, Editor& editor, const PictureInfo& info);
