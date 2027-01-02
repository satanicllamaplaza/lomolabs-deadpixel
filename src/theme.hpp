#pragma once

#include <string>

// Built-in color themes. Colors are xterm-256 indexes; -1 means the terminal's
// own default color.
namespace theme
{

struct Theme
{
    const char* id;
    const char* label;
    bool light;
    int bg;
    int fg;
    int muted;
    int accent_filter;
    int accent_save;
    int accent_help;
    int accent_crop;
    int accent_command;
    int alert;
    int selected_fg;
    int selected_bg;
    int bar_filled;
    int bar_empty;
};

int count();
const Theme& at(int index);
int default_index();

// Accepts canonical ids and loose aliases (spaces or hyphens instead of
// underscores, and "gruvbox"/"tokyo night" for their dark variants).
const Theme* find(const std::string& name);

// Persists the selected theme id in the user's settings file. Returns the
// settings path (empty when no config directory can be determined).
std::string load_saved_theme();
bool save_theme(const std::string& id);

// Nerd Font icon toggle stored in the same settings file (off by default).
bool load_saved_icons_enabled();
bool save_icons_enabled(bool enabled);

} // namespace theme
