#pragma once

#include <string>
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
    Quit,
};

bool ui_init(UiLayout* layout);
void ui_show_splash();
void ui_draw_panes(const Editor& editor, const PictureInfo& info);
void ui_set_status(const std::string& status);
void ui_show_preview(const std::vector<unsigned char>& png_bytes);
int ui_read_key();
bool ui_prompt_save_path(std::string& path);
void ui_shutdown();

// Handles all non-save/non-save-as/non-quit keys, editing the editor state
// and UI mode (the add-filter picker) only.
UiEvent ui_handle_key(int key, Editor& editor);
