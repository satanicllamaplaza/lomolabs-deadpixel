#include "theme.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace theme
{
namespace
{
// Roles: bg fg muted filter save help crop command alert sel_fg sel_bg bar_fill bar_empty
constexpr Theme THEMES[] = {
    {"terminal", "Terminal", false,
     -1, -1, -1,
     6, 5, 4, 1, 2, 1,
     0, 3,
     6, -1},
    {"gruvbox_dark", "Gruvbox Dark", false,
     235, 223, 245,
     108, 175, 109, 203, 142, 203,
     235, 214,
     108, 240},
    {"gruvbox_light", "Gruvbox Light", true,
     229, 237, 245,
     72, 132, 66, 167, 106, 167,
     237, 172,
     72, 245},
    {"dracula", "Dracula", false,
     236, 231, 61,
     117, 212, 141, 203, 84, 203,
     236, 141,
     117, 61},
    {"tokyo_night", "Tokyo Night", false,
     234, 189, 60,
     117, 141, 111, 204, 113, 204,
     234, 179,
     117, 60},
    {"tokyo_night_day", "Tokyo Night Day", true,
     254, 68, 103,
     31, 98, 68, 161, 64, 161,
     231, 68,
     31, 103},
};

constexpr int THEME_COUNT =
    static_cast<int>(sizeof(THEMES) / sizeof(THEMES[0]));
constexpr int DEFAULT_THEME = 1; // gruvbox_dark

std::string trim(const std::string& text)
{
    const size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

std::string normalize(const std::string& name)
{
    std::string out = lowercase(trim(name));
    for (char& c : out) {
        if (c == '-' || c == ' ') {
            c = '_';
        }
    }
    while (!out.empty() && out.back() == '_') {
        out.pop_back();
    }
    return out;
}

std::string settings_path_for(const char* directory)
{
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::filesystem::path base;
    if (xdg != nullptr && xdg[0] != '\0') {
        base = std::filesystem::path(xdg);
    } else {
        const char* home = std::getenv("HOME");
        if (home == nullptr || home[0] == '\0') {
            return {};
        }
        base = std::filesystem::path(home) / ".config";
    }
    return (base / directory / "settings").string();
}

std::string settings_path()
{
    return settings_path_for("deadpixel");
}

bool read_setting_from(const std::string& path, const std::string& key,
                       std::string& value)
{
    if (path.empty()) {
        return false;
    }
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    const std::string prefix = key + "=";
    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = trim(line);
        if (trimmed.compare(0, prefix.size(), prefix) == 0) {
            value = trim(trimmed.substr(prefix.size()));
            return true;
        }
    }
    return false;
}

bool write_setting(const std::string& key, const std::string& value)
{
    const std::string path = settings_path();
    if (path.empty()) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path fs_path(path);
    std::filesystem::create_directories(fs_path.parent_path(), ec);
    if (ec) {
        return false;
    }

    const std::string prefix = key + "=";
    std::vector<std::string> lines;
    {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            if (trim(line).compare(0, prefix.size(), prefix) != 0) {
                lines.push_back(line);
            }
        }
    }
    lines.push_back(prefix + value);
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        return false;
    }
    for (const std::string& line : lines) {
        out << line << '\n';
    }
    return static_cast<bool>(out);
}
} // namespace

int count()
{
    return THEME_COUNT;
}

const Theme& at(int index)
{
    return THEMES[std::clamp(index, 0, THEME_COUNT - 1)];
}

int default_index()
{
    return DEFAULT_THEME;
}

const Theme* find(const std::string& name)
{
    const std::string wanted = normalize(name);
    for (int i = 0; i < THEME_COUNT; ++i) {
        if (normalize(THEMES[i].id) == wanted ||
            normalize(THEMES[i].label) == wanted) {
            return &THEMES[i];
        }
    }
    if (wanted == "gruvbox") {
        return &THEMES[1];
    }
    if (wanted == "tokyonight" || wanted == "tokyo_night") {
        return &THEMES[4];
    }
    if (wanted == "tokyonight_day") {
        return &THEMES[5];
    }
    return nullptr;
}

std::string load_saved_theme()
{
    std::string value;
    if (read_setting_from(settings_path(), "theme", value)) {
        return value;
    }
    // Fall back to the pre-1.0 settings directory name.
    if (read_setting_from(settings_path_for("dead_pixel"), "theme", value)) {
        return value;
    }
    return {};
}

bool save_theme(const std::string& id)
{
    return write_setting("theme", id);
}

bool load_saved_icons_enabled()
{
    std::string value;
    if (!read_setting_from(settings_path(), "icons", value)) {
        return false;
    }
    value = lowercase(value);
    return value == "on" || value == "true" || value == "1";
}

bool save_icons_enabled(bool enabled)
{
    return write_setting("icons", enabled ? "on" : "off");
}

} // namespace theme
