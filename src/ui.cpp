#include "ui.hpp"

#include <algorithm>
#include <cctype>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <vector>
#include <ncurses.h>

#include "logo_image.hpp"
#include "theme.hpp"

namespace
{
constexpr int LEFT_WIDTH = 38;
constexpr int KEYS_HEIGHT = 7;
constexpr int DETAILS_HEIGHT = 9;
constexpr int MIN_COLS = LEFT_WIDTH + 30;
constexpr int MIN_ROWS = 16;
constexpr int BAR_WIDTH = 8;
constexpr int SLIDER_TRACK = 11; // 11 track cells + 1 knob = 12 columns
constexpr int KEY_CTRL_N = 14;
constexpr int KEY_CTRL_P = 16;
constexpr int KEY_CTRL_R = 18;
constexpr int KEY_CTRL_Y = 25;

const char* const HELP_LINES[] = {
    "j/k      select filter",
    "h/l      adjust -5/+5",
    "H/L      fine adjust -1/+1",
    "a        add filter (categories)",
    "d        delete + yank",
    "y        yank filter",
    "p/P      paste after/before",
    "J/K      move down/up",
    "x        toggle filter on/off",
    "X        bypass all (preview original)",
    "c        crop / transform mode",
    "r        reset stack + geometry",
    "u        undo (grouped)",
    "Ctrl-r   redo",
    "s        save (pick format)",
    "S        save as (pick format)",
    ":        command mode",
    "?        this help",
    "q        quit",
    "",
    ":save [fmt] [q]    :saveas <path>",
    ":open <path>       :reset",
    ":recipe load/save <path>",
    ":theme <name>      :icons on|off",
    ":q",
};

enum PalettePair
{
    PAIR_BASE = 1,
    PAIR_MUTED,
    PAIR_FILTER,
    PAIR_SAVE,
    PAIR_HELP,
    PAIR_CROP,
    PAIR_COMMAND,
    PAIR_ALERT,
    PAIR_SELECTED, // highlighted item: theme selected_fg on selected_bg
    PAIR_SELECTED_OK,
    PAIR_SELECTED_ERR,
    PAIR_BAR_FILLED,
    PAIR_BAR_EMPTY,
};

struct SaveFormat
{
    const char* label;
    const char* extension;
    bool lossy;
};

constexpr SaveFormat SAVE_FORMATS[] = {
    {"PNG  (.png)", ".png", false},
    {"JPEG (.jpg)", ".jpg", true},
    {"WebP (.webp)", ".webp", true},
    {"BMP  (.bmp)", ".bmp", false},
    {"TIFF (.tiff)", ".tiff", false},
};

enum class ModalMode
{
    None,
    AddFilter,
    SaveFormat,
    SaveQuality,
    Help,
    Crop,
};

constexpr double CROP_ASPECTS[] = {0.0, 1.0, 4.0 / 3.0, 3.0 / 2.0, 16.0 / 9.0};
constexpr const char* CROP_ASPECT_NAMES[] = {
    "Free", "1:1", "4:3", "3:2", "16:9",
};

bool colors_enabled = false;
bool icons_enabled = false;
int active_theme_index = theme::default_index();
UiLayout* active_layout = nullptr;
std::function<void()> redraw_callback;
std::function<void()> preview_refresh_callback;
bool prompt_preview_pending = false;

WINDOW* side_win = nullptr;
WINDOW* keys_win = nullptr;
WINDOW* preview_win = nullptr;
WINDOW* details_win = nullptr;

int preview_inner_row = 1;
int preview_inner_col = LEFT_WIDTH + 1;
int preview_inner_rows = 0;
int preview_inner_cols = 0;
int side_scroll = 0;
ModalMode modal_mode = ModalMode::None;
int modal_index = 0;
int modal_scroll = 0;
bool modal_save_as = false;
std::string modal_extension;
int modal_quality = 85;
int default_quality = 85;
bool modal_add_in_list = false;
int add_active_category = 0;
int crop_aspect_index = 0;
bool preview_bypassed_display = false;
std::string status_text;

const char* b64chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64_encode(const std::vector<unsigned char>& data)
{
    std::string out;
    int val = 0;
    int valb = -6;
    for (unsigned char c : data) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(b64chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        out.push_back(b64chars[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (out.size() % 4 != 0) {
        out.push_back('=');
    }
    return out;
}

void append_kitty_image(std::string& out, const std::string& b64,
                        int columns, int rows)
{
    constexpr size_t CHUNK = 4096;
    size_t pos = 0;
    bool first = true;
    while (pos < b64.size()) {
        const size_t n = std::min(CHUNK, b64.size() - pos);
        const bool more = pos + n < b64.size();
        out += "\033_G";
        if (first) {
            // C=1 keeps the cursor where ncurses placed it so the terminal
            // and ncurses cursor state stay in sync.
            out += "f=100,a=T,q=2,C=1,c=" + std::to_string(columns) +
                   ",r=" + std::to_string(rows);
            out += more ? ",m=1" : ",m=0";
        } else {
            out += more ? "m=1" : "m=0";
        }
        out += ";";
        out.append(b64, pos, n);
        out += "\033\\";
        pos += n;
        first = false;
    }
}

std::string clip_utf8_columns(const std::string& text, int columns)
{
    if (columns <= 0) {
        return {};
    }
    int used = 0;
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        size_t length = 1;
        if ((c & 0xE0) == 0xC0) {
            length = 2;
        } else if ((c & 0xF0) == 0xE0) {
            length = 3;
        } else if ((c & 0xF8) == 0xF0) {
            length = 4;
        }
        if (i + length > text.size()) {
            length = text.size() - i;
        }
        if (used + 1 > columns) {
            break;
        }
        i += length;
        ++used;
    }
    return text.substr(0, i);
}

void draw_line(WINDOW* win, int row, const std::string& text)
{
    if (win == nullptr) {
        return;
    }
    const int width = getmaxx(win) - 2;
    const int height = getmaxy(win);
    if (width <= 0 || row < 0 || row >= height) {
        return;
    }
    const std::string clipped = clip_utf8_columns(text, width);
    mvwaddnstr(win, row, 1, clipped.c_str(),
               static_cast<int>(clipped.size()));
}

int modal_item_count()
{
    switch (modal_mode) {
        case ModalMode::AddFilter:
            if (modal_add_in_list) {
                return filters::filter_category(add_active_category).count;
            }
            return filters::filter_category_count();
        case ModalMode::SaveFormat:
            return (int)(sizeof(SAVE_FORMATS) / sizeof(SAVE_FORMATS[0]));
        case ModalMode::SaveQuality:
            return 0;
        case ModalMode::Help:
            return (int)(sizeof(HELP_LINES) / sizeof(HELP_LINES[0]));
        case ModalMode::Crop:
        case ModalMode::None:
            break;
    }
    return 0;
}

// Each mode tints only foreground text/borders; backgrounds stay untouched
// except for the highlighted row.
int modal_fg_pair_id()
{
    switch (modal_mode) {
        case ModalMode::AddFilter: return PAIR_FILTER;
        case ModalMode::SaveFormat:
        case ModalMode::SaveQuality: return PAIR_SAVE;
        case ModalMode::Help: return PAIR_HELP;
        case ModalMode::Crop: return PAIR_CROP;
        case ModalMode::None: break;
    }
    return PAIR_BASE;
}

int modal_text_attr()
{
    return colors_enabled ? COLOR_PAIR(modal_fg_pair_id()) : A_BOLD;
}

int selected_row_attr()
{
    return colors_enabled ? (COLOR_PAIR(PAIR_SELECTED) | A_BOLD) : A_REVERSE;
}

std::string transform_summary(const transforms::Transform& transform)
{
    if (transform.is_identity()) {
        return "Geo: none";
    }
    std::string out = "Geo:";
    if (transform.rotation != 0) {
        out += " r" + std::to_string(transform.rotation);
    }
    if (transform.flip_h) {
        out += " fH";
    }
    if (transform.flip_v) {
        out += " fV";
    }
    if (transform.straighten != 0) {
        out += " s" + std::to_string(transform.straighten);
    }
    if (!(transform.crop_x == 0.0 && transform.crop_y == 0.0 &&
          transform.crop_w == 1.0 && transform.crop_h == 1.0)) {
        char crop[64];
        std::snprintf(crop, sizeof(crop), " crop%dx%d",
                      (int)std::lround(transform.crop_w * 100.0),
                      (int)std::lround(transform.crop_h * 100.0));
        out += crop;
    }
    return out;
}

double current_image_aspect(const transforms::Transform& transform,
                            const PictureInfo& info)
{
    if (info.width <= 0 || info.height <= 0) {
        return 1.0;
    }
    double aspect = (double)info.width / info.height;
    if (transform.rotation == 90 || transform.rotation == 270) {
        aspect = 1.0 / aspect;
    }
    return aspect;
}

void clamp_crop(transforms::Transform& transform)
{
    transform.crop_w = std::clamp(transform.crop_w, 0.05, 1.0);
    transform.crop_h = std::clamp(transform.crop_h, 0.05, 1.0);
    transform.crop_x =
        std::clamp(transform.crop_x, 0.0, 1.0 - transform.crop_w);
    transform.crop_y =
        std::clamp(transform.crop_y, 0.0, 1.0 - transform.crop_h);
}

void set_crop_aspect(transforms::Transform& transform, double image_aspect,
                     double aspect)
{
    if (aspect <= 0.0) {
        return;
    }
    const double ratio = aspect / image_aspect; // crop_w / crop_h
    double w = 1.0;
    double h = 1.0;
    if (ratio <= 1.0) {
        w = ratio;
    } else {
        h = 1.0 / ratio;
    }
    transform.crop_w = w;
    transform.crop_h = h;
    transform.crop_x = (1.0 - w) * 0.5;
    transform.crop_y = (1.0 - h) * 0.5;
    clamp_crop(transform);
}

void resize_crop(transforms::Transform& transform, double dw, double dh,
                 double aspect, double image_aspect)
{
    const double cx = transform.crop_x + transform.crop_w * 0.5;
    const double cy = transform.crop_y + transform.crop_h * 0.5;
    double w = transform.crop_w;
    double h = transform.crop_h;
    if (aspect > 0.0) {
        const double ratio = aspect / image_aspect; // w / h
        if (dw != 0.0) {
            w = std::clamp(w + dw, 0.05, 1.0);
            h = w / ratio;
        } else {
            h = std::clamp(h + dh, 0.05, 1.0);
            w = h * ratio;
        }
        if (w > 1.0) {
            w = 1.0;
            h = w / ratio;
        }
        if (h > 1.0) {
            h = 1.0;
            w = h * ratio;
        }
    } else {
        if (dw != 0.0) {
            w = std::clamp(w + dw, 0.05, 1.0);
        }
        if (dh != 0.0) {
            h = std::clamp(h + dh, 0.05, 1.0);
        }
    }
    transform.crop_w = w;
    transform.crop_h = h;
    transform.crop_x = std::clamp(cx - w * 0.5, 0.0, 1.0 - w);
    transform.crop_y = std::clamp(cy - h * 0.5, 0.0, 1.0 - h);
    clamp_crop(transform);
}

std::string format_label_from_extension(const std::string& extension)
{
    if (extension == ".png") {
        return "PNG";
    }
    if (extension == ".jpg" || extension == ".jpeg") {
        return "JPEG";
    }
    if (extension == ".webp") {
        return "WebP";
    }
    if (extension == ".bmp") {
        return "BMP";
    }
    if (extension == ".tiff" || extension == ".tif") {
        return "TIFF";
    }
    return extension;
}

const char* filter_state_marker(bool enabled)
{
    if (!icons_enabled) {
        return enabled ? "+" : "x";
    }
    return enabled ? "\uf00c" : "\uf00d";
}

const char* category_icon(int index)
{
    switch (index) {
        case 0: return "\uf1fc"; // paint brush
        case 1: return "\uf042"; // adjust
        case 2: return "\uf00e"; // search-plus / detail
        default: return "\uf0d0"; // magic / effects
    }
}

int visible_columns(const std::string& text)
{
    int columns = 0;
    for (unsigned char c : text) {
        if ((c & 0xC0) != 0x80) {
            ++columns;
        }
    }
    return columns;
}

std::string slider_bar(int value, int minimum, int maximum)
{
    const double fraction = maximum > minimum
        ? (double)(value - minimum) / (maximum - minimum)
        : 0.0;
    const int pos = std::clamp(
        (int)std::lround(fraction * SLIDER_TRACK), 0, SLIDER_TRACK);
    std::string bar;
    for (int i = 0; i < pos; ++i) {
        bar += "━";
    }
    bar += "●";
    for (int i = pos; i < SLIDER_TRACK; ++i) {
        bar += "─";
    }
    return bar;
}

void draw_filter_param_row(int row, int index, int param,
                           const filters::FilterEntry& entry,
                           bool selected, int inner)
{
    const filters::Filter& filter = entry.filter;
    const int value = filters::filter_param_value(filter, param);
    if (filters::filter_param_is_text(filter, param)) {
        char pbody[96];
        std::snprintf(pbody, sizeof(pbody), "%2d %-11s ", index + 1,
                      filters::filter_name(filter));
        std::string preview =
            "\"" + filters::filter_param_text(filter, param) + "\"";
        const int avail = std::max(0, inner - 17);
        if ((int)preview.size() > avail) {
            if (avail > 3) {
                preview = preview.substr(0, (size_t)(avail - 3)) + "...";
            } else {
                preview = preview.substr(0, (size_t)avail);
            }
        }
        const int cols = 17 + (int)preview.size();
        const char* marker = filter_state_marker(entry.enabled);
        if (selected) {
            const int attr = selected_row_attr();
            const int marker_attr =
                icons_enabled && colors_enabled
                    ? COLOR_PAIR(entry.enabled ? PAIR_SELECTED_OK
                                               : PAIR_SELECTED_ERR)
                    : attr;
            wattron(side_win, attr);
            wmove(side_win, row, 1);
            waddch(side_win, ' ');
            wattroff(side_win, attr);
            wattron(side_win, marker_attr);
            waddstr(side_win, marker);
            wattroff(side_win, marker_attr);
            wattron(side_win, attr);
            waddstr(side_win, pbody);
            waddstr(side_win, preview.c_str());
            for (int i = cols; i < inner; ++i) {
                waddch(side_win, ' ');
            }
            wattroff(side_win, attr);
            return;
        }
        const bool muted = !entry.enabled;
        const int muted_attr =
            colors_enabled ? (COLOR_PAIR(PAIR_MUTED) | A_DIM) : A_DIM;
        int marker_attr = 0;
        if (muted) {
            marker_attr = colors_enabled ? COLOR_PAIR(PAIR_ALERT) : A_DIM;
        } else if (icons_enabled) {
            marker_attr = colors_enabled ? COLOR_PAIR(PAIR_COMMAND) : A_BOLD;
        }
        wmove(side_win, row, 1);
        if (muted) {
            wattron(side_win, muted_attr);
        }
        waddch(side_win, ' ');
        if (muted) {
            wattroff(side_win, muted_attr);
        }
        if (marker_attr != 0) {
            wattron(side_win, marker_attr);
        }
        waddstr(side_win, marker);
        if (marker_attr != 0) {
            wattroff(side_win, marker_attr);
        }
        if (muted) {
            wattron(side_win, muted_attr);
        }
        waddstr(side_win, pbody);
        waddstr(side_win, preview.c_str());
        if (muted) {
            wattroff(side_win, muted_attr);
        }
        return;
    }
    if (param == 2 &&
        std::string(filters::filter_param_name(filter, param)) == "side") {
        char side_body[96];
        std::snprintf(side_body, sizeof(side_body), "    %-10s ",
                      filters::filter_param_name(filter, 2));
        const std::string side_text =
            std::string("  ") + filters::border_side_name(value);
        const int cols = 17 + (int)side_text.size();
        if (selected) {
            const int attr = selected_row_attr();
            wattron(side_win, attr);
            wmove(side_win, row, 1);
            waddch(side_win, ' ');
            waddch(side_win, ' ');
            waddstr(side_win, side_body);
            waddstr(side_win, side_text.c_str());
            for (int i = cols; i < inner; ++i) {
                waddch(side_win, ' ');
            }
            wattroff(side_win, attr);
            return;
        }
        const bool muted = !entry.enabled;
        const int muted_attr =
            colors_enabled ? (COLOR_PAIR(PAIR_MUTED) | A_DIM) : A_DIM;
        wmove(side_win, row, 1);
        if (muted) {
            wattron(side_win, muted_attr);
        }
        waddch(side_win, ' ');
        waddch(side_win, ' ');
        waddstr(side_win, side_body);
        waddstr(side_win, side_text.c_str());
        if (muted) {
            wattroff(side_win, muted_attr);
        }
        return;
    }
    const int minimum = filters::filter_param_min(filter, param);
    const int maximum = filters::filter_param_max(filter, param);
    const double fraction = maximum > minimum
        ? (double)(value - minimum) / (maximum - minimum)
        : 0.0;
    const int pos = std::clamp(
        (int)std::lround(fraction * SLIDER_TRACK), 0, SLIDER_TRACK);

    char body[96];
    if (param == 0) {
        std::snprintf(body, sizeof(body), "%2d %-11s ", index + 1,
                      filters::filter_name(filter));
    } else {
        std::snprintf(body, sizeof(body), "    %-10s ",
                      filters::filter_param_name(filter, param));
    }
    const char* marker =
        param == 0 ? filter_state_marker(entry.enabled) : " ";
    std::string filled;
    for (int i = 0; i < pos; ++i) {
        filled += "━";
    }
    std::string empty;
    for (int i = pos; i < SLIDER_TRACK; ++i) {
        empty += "─";
    }
    char suffix[32];
    std::snprintf(suffix, sizeof(suffix), " %3d%%", value);

    const int cols = 17 + SLIDER_TRACK + 1 + (int)std::strlen(suffix);
    if (selected) {
        const int attr = selected_row_attr();
        const int marker_attr =
            param == 0 && icons_enabled && colors_enabled
                ? COLOR_PAIR(entry.enabled ? PAIR_SELECTED_OK
                                           : PAIR_SELECTED_ERR)
                : attr;
        wattron(side_win, attr);
        wmove(side_win, row, 1);
        waddch(side_win, ' ');
        wattroff(side_win, attr);
        wattron(side_win, marker_attr);
        waddstr(side_win, marker);
        wattroff(side_win, marker_attr);
        wattron(side_win, attr);
        waddstr(side_win, body);
        waddstr(side_win, filled.c_str());
        waddstr(side_win, "●");
        waddstr(side_win, empty.c_str());
        waddstr(side_win, suffix);
        for (int i = cols; i < inner; ++i) {
            waddch(side_win, ' ');
        }
        wattroff(side_win, attr);
        return;
    }

    const bool muted = !entry.enabled;
    const int muted_attr =
        colors_enabled ? (COLOR_PAIR(PAIR_MUTED) | A_DIM) : A_DIM;
    int marker_attr = 0;
    if (param == 0) {
        if (muted) {
            marker_attr = colors_enabled ? COLOR_PAIR(PAIR_ALERT) : A_DIM;
        } else if (icons_enabled) {
            marker_attr = colors_enabled ? COLOR_PAIR(PAIR_COMMAND) : A_BOLD;
        }
    }
    wmove(side_win, row, 1);
    if (muted) {
        wattron(side_win, muted_attr);
    }
    waddch(side_win, ' ');
    if (muted) {
        wattroff(side_win, muted_attr);
    }
    if (marker_attr != 0) {
        wattron(side_win, marker_attr);
    }
    waddstr(side_win, marker);
    if (marker_attr != 0) {
        wattroff(side_win, marker_attr);
    }
    if (muted) {
        wattron(side_win, muted_attr);
    }
    waddstr(side_win, body);
    if (muted) {
        waddstr(side_win, filled.c_str());
        waddstr(side_win, "●");
        waddstr(side_win, empty.c_str());
        waddstr(side_win, suffix);
        wattroff(side_win, muted_attr);
        return;
    }
    const int fill_attr =
        colors_enabled ? COLOR_PAIR(PAIR_BAR_FILLED) : A_BOLD;
    wattron(side_win, fill_attr);
    waddstr(side_win, filled.c_str());
    waddstr(side_win, "●");
    wattroff(side_win, fill_attr);
    const int empty_attr =
        colors_enabled ? COLOR_PAIR(PAIR_BAR_EMPTY) : A_DIM;
    wattron(side_win, empty_attr);
    waddstr(side_win, empty.c_str());
    wattroff(side_win, empty_attr);
    waddstr(side_win, suffix);
}

void draw_side_pane(const Editor& editor)
{
    if (side_win == nullptr) {
        return;
    }

    werase(side_win);
    const bool modal = modal_mode != ModalMode::None;
    const int theme_attr = modal_text_attr();
    const int selected_attr = selected_row_attr();

    if (modal) {
        wattron(side_win, theme_attr);
    }
    box(side_win, 0, 0);
    mvwprintw(side_win, 0, 2, " LomoLabs DeadPixel ");
    if (modal) {
        wattroff(side_win, theme_attr);
    }

    const int inner = getmaxx(side_win) - 2;
    const int modal_visible = std::max(1, getmaxy(side_win) - 3);
    const int visible = std::max(1, getmaxy(side_win) - 3);

    if (modal_mode == ModalMode::Crop) {
        const transforms::Transform& t = editor.transform();
        wattron(side_win, theme_attr);
        draw_line(side_win, 1, " Crop / Transform");
        char line[96];
        std::snprintf(line, sizeof(line), " Crop: x%2d y%2d w%2d h%2d",
                      (int)std::lround(t.crop_x * 100.0),
                      (int)std::lround(t.crop_y * 100.0),
                      (int)std::lround(t.crop_w * 100.0),
                      (int)std::lround(t.crop_h * 100.0));
        draw_line(side_win, 2, line);
        std::snprintf(line, sizeof(line), " Aspect: %-4s  Rot: %3d  Str: %+d",
                      CROP_ASPECT_NAMES[crop_aspect_index], t.rotation,
                      t.straighten);
        draw_line(side_win, 3, line);
        std::snprintf(line, sizeof(line), " Flip H: %-3s  Flip V: %-3s",
                      t.flip_h ? "on" : "off", t.flip_v ? "on" : "off");
        draw_line(side_win, 4, line);
        draw_line(side_win, 6, " h/j/k/l  move crop");
        draw_line(side_win, 7, " H/L/K/J  size");
        draw_line(side_win, 8, " p        cycle aspect");
        draw_line(side_win, 9, " [ / ]    straighten");
        draw_line(side_win, 10, " r        rotate");
        draw_line(side_win, 11, " f / F    flip H/V");
        draw_line(side_win, 12, " Enter    apply");
        draw_line(side_win, 13, " Esc      cancel");
        wattroff(side_win, theme_attr);
    } else if (modal_mode == ModalMode::SaveQuality) {
        wattron(side_win, theme_attr);
        draw_line(side_win, 1, " Save quality (" +
                                  format_label_from_extension(modal_extension) +
                                  ")");
        char line[96];
        std::snprintf(line, sizeof(line), " %s %3d%%",
                      slider_bar(modal_quality, 1, 100).c_str(),
                      modal_quality);
        draw_line(side_win, 3, line);
        draw_line(side_win, 5, " h/l       -5 / +5");
        draw_line(side_win, 6, " H/L       -1 / +1");
        draw_line(side_win, 7, " Enter save   Esc cancel");
        wattroff(side_win, theme_attr);
    } else if (modal) {
        const int count = modal_item_count();
        std::string heading = " Add filter";
        if (modal_mode == ModalMode::AddFilter) {
            if (modal_add_in_list) {
                heading = std::string(" Add filter > ") +
                          filters::filter_category(add_active_category).name;
            } else {
                heading = " Add filter > Category";
            }
        } else if (modal_mode == ModalMode::SaveFormat) {
            heading = " Save format";
        } else {
            heading = " Help (j/k scroll)";
        }
        wattron(side_win, theme_attr);
        mvwprintw(side_win, 1, 1, "%s", heading.c_str());
        wattroff(side_win, theme_attr);

        if (modal_index < modal_scroll) {
            modal_scroll = modal_index;
        }
        if (modal_index >= modal_scroll + modal_visible) {
            modal_scroll = modal_index - modal_visible + 1;
        }
        modal_scroll = std::clamp(modal_scroll, 0,
                                  std::max(0, count - modal_visible));

        for (int row = 0; row < modal_visible; row++) {
            const int index = modal_scroll + row;
            if (index >= count) {
                break;
            }
            const bool selected = index == modal_index;
            char text[96];
            if (modal_mode == ModalMode::AddFilter && !modal_add_in_list) {
                const filters::FilterCategory& category =
                    filters::filter_category(index);
                if (icons_enabled) {
                    std::snprintf(text, sizeof(text), " %s %-12s %2d",
                                  category_icon(index), category.name,
                                  category.count);
                } else {
                    std::snprintf(text, sizeof(text), " %-12s %2d",
                                  category.name, category.count);
                }
            } else if (modal_mode == ModalMode::AddFilter) {
                const filters::FilterKind kind =
                    filters::filter_category(add_active_category).kinds[index];
                const filters::Filter sample = filters::make_filter(kind);
                std::snprintf(text, sizeof(text), " %-11s %4d%%",
                              filters::kind_name(kind),
                              filters::filter_value(sample));
            } else if (modal_mode == ModalMode::SaveFormat) {
                std::snprintf(text, sizeof(text), " %s",
                              SAVE_FORMATS[index].label);
            } else {
                std::snprintf(text, sizeof(text), "  %s",
                              HELP_LINES[index]);
            }
            std::string padded(text);
            const int padded_cols = visible_columns(padded);
            if (padded_cols < inner) {
                padded.append((size_t)(inner - padded_cols), ' ');
            }
            const bool highlighted =
                selected && modal_mode != ModalMode::Help;
            const int row_attr =
                highlighted ? selected_attr : theme_attr;
            wattron(side_win, row_attr);
            if (icons_enabled && modal_mode == ModalMode::AddFilter &&
                !modal_add_in_list) {
                mvwaddstr(side_win, 2 + row, 1, padded.c_str());
            } else {
                mvwaddnstr(side_win, 2 + row, 1, padded.c_str(), inner);
            }
            wattroff(side_win, row_attr);
        }
    } else if (editor.empty()) {
        mvwprintw(side_win, 1, 1, " Filter stack (0)");
        draw_line(side_win, 2, "  (empty)");
        draw_line(side_win, 3, "  press a to add a filter");
    } else {
        mvwprintw(side_win, 1, 1, " Filter stack (%d)", editor.size());
        const filters::FilterStack& stack = editor.stack();
        struct VisibleRow
        {
            int entry;
            int param;
        };
        std::vector<VisibleRow> rows;
        for (int entry = 0; entry < editor.size(); ++entry) {
            const int params = filters::filter_param_count(
                stack[static_cast<size_t>(entry)].filter);
            for (int param = 0; param < params; ++param) {
                rows.push_back(VisibleRow{entry, param});
            }
        }
        int selected_row = 0;
        for (int i = 0; i < (int)rows.size(); ++i) {
            if (rows[(size_t)i].entry == editor.selected() &&
                rows[(size_t)i].param == editor.selected_param()) {
                selected_row = i;
                break;
            }
        }
        if (selected_row < side_scroll) {
            side_scroll = selected_row;
        }
        if (selected_row >= side_scroll + visible) {
            side_scroll = selected_row - visible + 1;
        }
        side_scroll = std::clamp(side_scroll, 0,
                                 std::max(0, (int)rows.size() - visible));

        for (int row = 0; row < visible; ++row) {
            const int row_index = side_scroll + row;
            if (row_index >= (int)rows.size()) {
                break;
            }
            const VisibleRow& ref = rows[(size_t)row_index];
            const bool selected = row_index == selected_row;
            draw_filter_param_row(2 + row, ref.entry, ref.param,
                                  stack[(size_t)ref.entry], selected, inner);
        }
    }

    wrefresh(side_win);
}

void draw_keys_box(bool open_prompt = false)
{
    if (keys_win == nullptr) {
        return;
    }
    werase(keys_win);
    box(keys_win, 0, 0);
    mvwprintw(keys_win, 0, 2, " Keys ");
    if (open_prompt) {
        draw_line(keys_win, 1, " Enter open  Esc quit");
        draw_line(keys_win, 2, " Tab / ^N next  ^P prev  ^Y select");
        draw_line(keys_win, 3, " Accepted: .png .jpg .jpeg .webp");
        draw_line(keys_win, 4, "           .bmp .tif .tiff");
        draw_line(keys_win, 5, " Directories can be entered too.");
    } else {
        draw_line(keys_win, 1, " j/k select  h/l adjust  H/L fine");
        draw_line(keys_win, 2, " a add  d delete  y yank  p/P paste");
        draw_line(keys_win, 3, " J/K move  x toggle  u/C-r undo/redo");
        draw_line(keys_win, 4, " s/S save  c crop  X bypass  r reset");
        draw_line(keys_win, 5, " : command  ? help  q quit");
    }
    wrefresh(keys_win);
}

void draw_details_box(const Editor& editor, const PictureInfo& info)
{
    if (details_win == nullptr) {
        return;
    }

    preview_bypassed_display = editor.bypass_preview();
    werase(details_win);
    box(details_win, 0, 0);
    mvwprintw(details_win, 0, 2, " Details ");

    if (info.filename.empty()) {
        draw_line(details_win, 1, "Image: (none)");
    } else {
        draw_line(details_win, 1,
                  "Image: " + info.filename + "  " +
                      std::to_string(info.width) + "x" +
                      std::to_string(info.height));
    }
    draw_line(details_win, 2, transform_summary(editor.transform()));

    if (modal_mode == ModalMode::AddFilter) {
        char line[192];
        if (modal_add_in_list) {
            const filters::FilterCategory& category =
                filters::filter_category(add_active_category);
            const int index =
                std::clamp(modal_index, 0, std::max(0, category.count - 1));
            if (category.count > 0) {
                const filters::Filter sample =
                    filters::make_filter(category.kinds[index]);
                std::snprintf(line, sizeof(line), "Highlight: %s",
                              filters::filter_name(sample));
                draw_line(details_win, 3, line);
                draw_line(details_win, 4,
                          filters::filter_description(sample));
                std::snprintf(line, sizeof(line),
                              "Range %d..%d, default %d",
                              filters::filter_min(sample),
                              filters::filter_max(sample),
                              filters::filter_default(sample));
                draw_line(details_win, 5, line);
            }
        } else {
            const filters::FilterCategory& category =
                filters::filter_category(modal_index);
            std::snprintf(line, sizeof(line), "Category: %s (%d filters)",
                          category.name, category.count);
            draw_line(details_win, 3, line);
            draw_line(details_win, 4,
                      "Enter/l opens a category to browse filters.");
            draw_line(details_win, 5, "Esc cancels.");
        }
    } else if (const filters::Filter* selected = editor.selected_filter()) {
        char line[192];
        const int param = editor.selected_param();
        const bool text_param =
            filters::filter_param_is_text(*selected, param);
        std::string label = filters::filter_name(*selected);
        if (filters::filter_param_count(*selected) > 1 && !text_param) {
            label += ' ';
            label += filters::filter_param_name(*selected, param);
        }
        const bool side_param =
            std::string(filters::filter_param_name(*selected, param)) ==
            "side";
        if (text_param) {
            std::snprintf(line, sizeof(line), "Filter %d/%d: %s \"%s\"%s",
                          editor.selected() + 1, editor.size(), label.c_str(),
                          filters::filter_param_text(*selected, param).c_str(),
                          editor.selected_enabled() ? "" : " [off]");
        } else if (side_param) {
            std::snprintf(
                line, sizeof(line), "Filter %d/%d: %s %s%s",
                editor.selected() + 1, editor.size(), label.c_str(),
                filters::border_side_name(
                    filters::filter_param_value(*selected, param)),
                editor.selected_enabled() ? "" : " [off]");
        } else {
            std::snprintf(line, sizeof(line), "Filter %d/%d: %s %d%%%s",
                          editor.selected() + 1, editor.size(), label.c_str(),
                          filters::filter_param_value(*selected, param),
                          editor.selected_enabled() ? "" : " [off]");
        }
        draw_line(details_win, 3, line);
        draw_line(details_win, 4, filters::filter_description(*selected));
        if (text_param) {
            draw_line(details_win, 5, "Press Enter to edit text.");
        } else if (side_param) {
            draw_line(details_win, 5,
                      "Sides: all, bottom, left, top, right (default all)");
        } else {
            std::snprintf(line, sizeof(line), "Range %d..%d, default %d",
                          filters::filter_param_min(*selected, param),
                          filters::filter_param_max(*selected, param),
                          filters::filter_param_default(*selected, param));
            draw_line(details_win, 5, line);
        }
    } else if (editor.empty()) {
        draw_line(details_win, 3, "No filter selected");
        draw_line(details_win, 4, "Press a to add a filter.");
        draw_line(details_win, 5, "Filters stack in order, top to bottom.");
    } else {
        draw_line(details_win, 3, "No filter selected");
        draw_line(details_win, 4, "Use j/k to choose a filter.");
        draw_line(details_win, 5, "");
    }

    if (!status_text.empty()) {
        draw_line(details_win, 6, status_text);
    }

    if (modal_mode != ModalMode::None) {
        if (modal_mode == ModalMode::AddFilter) {
            draw_line(details_win, 7,
                      modal_add_in_list
                          ? "Add: j/k choose  Enter add  h/Esc back"
                          : "Add: j/k category  Enter/l open  Esc cancel");
        } else if (modal_mode == ModalMode::SaveFormat) {
            draw_line(details_win, 7,
                      modal_save_as
                          ? "Save as: j/k format  Enter  Esc cancel"
                          : "Save: j/k format  Enter  Esc cancel");
        } else if (modal_mode == ModalMode::SaveQuality) {
            draw_line(details_win, 7,
                      "Quality: h/l -5/+5  H/L -1/+1  Enter/Esc");
        } else if (modal_mode == ModalMode::Crop) {
            draw_line(details_win, 7,
                      "Crop: h/j/k/l move  H/L/K/J size  p aspect  Enter/Esc");
        } else {
            draw_line(details_win, 7,
                      "Help: j/k scroll  : command  Esc close");
        }
    }

    wrefresh(details_win);
}

void destroy_windows()
{
    if (side_win != nullptr) {
        delwin(side_win);
        side_win = nullptr;
    }
    if (keys_win != nullptr) {
        delwin(keys_win);
        keys_win = nullptr;
    }
    if (preview_win != nullptr) {
        delwin(preview_win);
        preview_win = nullptr;
    }
    if (details_win != nullptr) {
        delwin(details_win);
        details_win = nullptr;
    }
}

bool default_colors_available = false;

void init_theme_pairs()
{
    if (!colors_enabled) {
        return;
    }
    const theme::Theme& chosen = theme::at(active_theme_index);
    const bool terminal_or_256 =
        std::strcmp(chosen.id, "terminal") == 0 || COLORS >= 256;
    const theme::Theme& t =
        terminal_or_256 ? chosen : theme::at(0);
    auto resolve = [](int color, int fallback) -> short {
        if (color < 0) {
            return default_colors_available ? (short)-1 : (short)fallback;
        }
        if (color >= COLORS) {
            return (short)fallback;
        }
        return (short)color;
    };
    const short bg = resolve(t.bg, COLOR_BLACK);
    const short fg = resolve(t.fg, COLOR_WHITE);
    init_pair(PAIR_BASE, fg, bg);
    init_pair(PAIR_MUTED, resolve(t.muted, fg), bg);
    init_pair(PAIR_FILTER, resolve(t.accent_filter, COLOR_CYAN), bg);
    init_pair(PAIR_SAVE, resolve(t.accent_save, COLOR_MAGENTA), bg);
    init_pair(PAIR_HELP, resolve(t.accent_help, COLOR_BLUE), bg);
    init_pair(PAIR_CROP, resolve(t.accent_crop, COLOR_RED), bg);
    init_pair(PAIR_COMMAND, resolve(t.accent_command, COLOR_GREEN), bg);
    init_pair(PAIR_ALERT, resolve(t.alert, COLOR_RED), bg);
    init_pair(PAIR_BAR_FILLED, resolve(t.bar_filled, COLOR_CYAN), bg);
    init_pair(PAIR_BAR_EMPTY, resolve(t.bar_empty, fg), bg);
    const short selected_bg = resolve(t.selected_bg, COLOR_YELLOW);
    init_pair(PAIR_SELECTED, resolve(t.selected_fg, COLOR_BLACK),
              selected_bg);
    init_pair(PAIR_SELECTED_OK, resolve(t.accent_command, COLOR_GREEN),
              selected_bg);
    init_pair(PAIR_SELECTED_ERR, resolve(t.alert, COLOR_RED), selected_bg);
}

void apply_window_backgrounds()
{
    const chtype blank =
        ' ' | (colors_enabled ? COLOR_PAIR(PAIR_BASE) : A_NORMAL);
    bkgd(blank);
    if (side_win != nullptr) {
        wbkgd(side_win, blank);
    }
    if (keys_win != nullptr) {
        wbkgd(keys_win, blank);
    }
    if (preview_win != nullptr) {
        wbkgd(preview_win, blank);
    }
    if (details_win != nullptr) {
        wbkgd(details_win, blank);
    }
}

bool configure_windows(int rows, int cols, UiLayout* layout)
{
    if (cols < MIN_COLS || rows < MIN_ROWS) {
        return false;
    }
    destroy_windows();
    const int filter_height = rows - KEYS_HEIGHT;
    side_win = newwin(filter_height, LEFT_WIDTH, 0, 0);
    keys_win = newwin(KEYS_HEIGHT, LEFT_WIDTH, filter_height, 0);
    const int right_width = cols - LEFT_WIDTH;
    const int preview_height = rows - DETAILS_HEIGHT;
    preview_win = newwin(preview_height, right_width, 0, LEFT_WIDTH);
    details_win =
        newwin(DETAILS_HEIGHT, right_width, preview_height, LEFT_WIDTH);
    if (side_win == nullptr || keys_win == nullptr ||
        preview_win == nullptr || details_win == nullptr) {
        destroy_windows();
        return false;
    }
    apply_window_backgrounds();
    preview_inner_rows = preview_height - 2;
    preview_inner_cols = right_width - 2;
    preview_inner_row = 1;
    preview_inner_col = LEFT_WIDTH + 1;
    layout->term_rows = rows;
    layout->term_cols = cols;
    layout->preview_rows = preview_inner_rows;
    layout->preview_cols = preview_inner_cols;
    return true;
}
} // namespace

bool ui_init(UiLayout* layout, const std::string& theme_name)
{
    active_layout = layout;
    std::setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);

    active_theme_index = theme::default_index();
    if (const theme::Theme* found = theme::find(theme_name)) {
        for (int i = 0; i < theme::count(); ++i) {
            if (&theme::at(i) == found) {
                active_theme_index = i;
                break;
            }
        }
    }

    colors_enabled = has_colors();
    if (colors_enabled) {
        start_color();
        default_colors_available = (use_default_colors() == OK);
        init_theme_pairs();
    }

    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    if (cols < MIN_COLS || rows < MIN_ROWS) {
        endwin();
        return false;
    }
    if (!configure_windows(rows, cols, layout)) {
        endwin();
        return false;
    }
    modal_mode = ModalMode::None;
    modal_index = 0;
    modal_scroll = 0;
    modal_save_as = false;
    modal_extension.clear();
    modal_quality = default_quality;
    side_scroll = 0;
    status_text.clear();

    // Flush ncurses's initial full-screen clear now, before any panes or
    // preview images are drawn. Otherwise the first getch() on stdscr would
    // trigger that clear and wipe the editor UI.
    erase();
    refresh();
    return true;
}

bool ui_resize(UiLayout* layout)
{
    active_layout = layout;
    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    if (!configure_windows(rows, cols, layout)) {
        return false;
    }
    // Flush stdscr at the new terminal dimensions before redrawing windows.
    // Without this, ncurses can keep clipping newly grown windows to the old
    // screen width (missing right column borders) until the next full clear.
    erase();
    refresh();
    clearok(curscr, TRUE);
    return true;
}

bool ui_wait_for_valid_terminal()
{
    while (active_layout != nullptr) {
        int rows = 0;
        int cols = 0;
        getmaxyx(stdscr, rows, cols);
        erase();
        const char* title = "Terminal too small";
        const char* hint = "Need at least 68 columns x 16 rows (q to quit)";
        char info[96];
        std::snprintf(info, sizeof(info), "Current size: %d columns x %d rows",
                      cols, rows);
        if (rows > 0 && cols > 0) {
            const int row = rows / 2;
            if (row >= 1) {
                mvaddnstr(row - 1, std::max(0, (cols - (int)std::strlen(title)) / 2),
                          title, cols);
            }
            if (row < rows) {
                mvaddnstr(row, std::max(0, (cols - (int)std::strlen(hint)) / 2),
                          hint, cols);
                mvaddnstr(row + 1, std::max(0, (cols - (int)std::strlen(info)) / 2),
                          info, cols);
            }
        }
        refresh();
        const int ch = getch();
        if (ch == 'q' || ch == 'Q') {
            return false;
        }
        if (ch == KEY_RESIZE && ui_resize(active_layout)) {
            if (redraw_callback) {
                redraw_callback();
            }
            return true;
        }
    }
    return false;
}

void ui_show_logo_preview()
{
    if (preview_inner_rows <= 0 || preview_inner_cols <= 0) {
        ui_show_preview({}, 0, 0);
        return;
    }
    // The logo is square and terminal cells are roughly twice as tall as
    // wide, so use two columns per row of image height.
    const int display_rows =
        std::max(1, std::min(preview_inner_rows, preview_inner_cols / 2));
    const int display_cols =
        std::min(preview_inner_cols, display_rows * 2);
    const std::vector<unsigned char> png_bytes(
        logo_image::png, logo_image::png + logo_image::png_size);
    ui_show_preview(png_bytes, display_cols, display_rows);
}

void ui_draw_panes(const Editor& editor, const PictureInfo& info)
{
    draw_side_pane(editor);
    draw_keys_box();
    draw_details_box(editor, info);
}

void ui_redraw_side(const Editor& editor)
{
    draw_side_pane(editor);
}

void ui_set_status(const std::string& status)
{
    status_text = status;
}

void ui_set_default_quality(int quality)
{
    default_quality = std::clamp(quality, 1, 100);
    modal_quality = default_quality;
}

bool ui_set_theme(const std::string& name, std::string& error)
{
    const theme::Theme* found = theme::find(name);
    if (found == nullptr) {
        error = "Unknown theme: " + name;
        return false;
    }
    for (int i = 0; i < theme::count(); ++i) {
        if (&theme::at(i) == found) {
            active_theme_index = i;
            break;
        }
    }
    if (colors_enabled) {
        init_theme_pairs();
    }
    apply_window_backgrounds();
    clearok(curscr, TRUE);
    return true;
}

std::string ui_current_theme()
{
    return theme::at(active_theme_index).id;
}

void ui_set_icons_enabled(bool enabled)
{
    icons_enabled = enabled;
}

bool ui_icons_enabled()
{
    return icons_enabled;
}

void ui_set_redraw_callback(std::function<void()> callback)
{
    redraw_callback = std::move(callback);
}

void ui_set_preview_refresh_callback(std::function<void()> callback)
{
    preview_refresh_callback = std::move(callback);
}

void ui_show_preview(const std::vector<unsigned char>& png_bytes,
                     int display_cols, int display_rows)
{
    if (preview_win == nullptr) {
        return;
    }

    werase(preview_win);
    const bool alert_preview =
        preview_bypassed_display || modal_mode == ModalMode::Crop;
    const int preview_attr =
        colors_enabled ? COLOR_PAIR(PAIR_ALERT) : A_BOLD;
    if (alert_preview) {
        wattron(preview_win, preview_attr);
    }
    box(preview_win, 0, 0);
    if (preview_bypassed_display) {
        mvwprintw(preview_win, 0, 2, " Preview [ORIGINAL] ");
    } else if (modal_mode == ModalMode::Crop) {
        mvwprintw(preview_win, 0, 2, " Preview [CROP] ");
    } else {
        mvwprintw(preview_win, 0, 2, " Preview ");
    }
    if (alert_preview) {
        wattroff(preview_win, preview_attr);
    }

    if (png_bytes.empty() || preview_inner_rows <= 0 ||
        preview_inner_cols <= 0) {
        wrefresh(preview_win);
        return;
    }

    display_cols = std::clamp(display_cols, 1, preview_inner_cols);
    display_rows = std::clamp(display_rows, 1, preview_inner_rows);
    const int offset_col =
        preview_inner_col + (preview_inner_cols - display_cols) / 2;
    const int offset_row =
        preview_inner_row + (preview_inner_rows - display_rows) / 2;

    // Let ncurses place the cursor at the image origin and refresh the pane
    // first. Kitty is told not to move the cursor (C=1), so ncurses's cursor
    // tracking stays accurate for the next refresh of any pane.
    wmove(preview_win, offset_row, offset_col - LEFT_WIDTH);
    wrefresh(preview_win);

    const std::string b64 = base64_encode(png_bytes);
    std::string out;
    // Delete previous placements, then draw the centered image at the cursor.
    out += "\033_Ga=d,d=A\033\\";
    append_kitty_image(out, b64, display_cols, display_rows);

    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fflush(stdout);
}

int ui_read_key()
{
    return getch();
}

bool ui_is_resize_key(int key)
{
    return key == KEY_RESIZE;
}

namespace
{
struct PathMatch
{
    std::string name;
    bool is_dir = false;
};

struct PathMatches
{
    std::string dir_part;
    std::string prefix;
    std::vector<PathMatch> entries;
};

bool is_supported_image_path(const std::filesystem::path& path)
{
    static const char* const EXTENSIONS[] = {
        ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tif", ".tiff",
    };
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    for (const char* accepted : EXTENSIONS) {
        if (extension == accepted) {
            return true;
        }
    }
    return false;
}

// Collects matching entries for the path in buffer. Returns false and fills
// message when the directory cannot be listed or there are no matches.
bool collect_path_matches(const std::string& buffer, bool images_only,
                          PathMatches& out, std::string& message)
{
    message.clear();
    out = PathMatches{};
    const size_t slash = buffer.find_last_of('/');
    out.dir_part =
        slash == std::string::npos ? std::string() : buffer.substr(0, slash + 1);
    out.prefix =
        slash == std::string::npos ? buffer : buffer.substr(slash + 1);
    const std::string search_dir = out.dir_part.empty() ? "." : out.dir_part;

    std::error_code ec;
    std::filesystem::directory_iterator it(search_dir, ec);
    if (ec) {
        message = "Cannot list directory: " + search_dir;
        return false;
    }
    for (const std::filesystem::directory_entry& entry : it) {
        const std::string name = entry.path().filename().string();
        if (name.empty()) {
            continue;
        }
        if (name[0] == '.' && (out.prefix.empty() || out.prefix[0] != '.')) {
            continue;
        }
        if (name.compare(0, out.prefix.size(), out.prefix) != 0) {
            continue;
        }
        std::error_code entry_ec;
        const bool is_dir = entry.is_directory(entry_ec);
        if (images_only && !is_dir && !is_supported_image_path(entry.path())) {
            continue;
        }
        out.entries.push_back(PathMatch{name, is_dir});
    }
    if (out.entries.empty()) {
        message = "No matches";
        return false;
    }
    std::sort(out.entries.begin(), out.entries.end(),
              [](const PathMatch& a, const PathMatch& b) {
                  return a.name < b.name;
              });
    return true;
}

std::string common_prefix(const std::vector<PathMatch>& entries)
{
    std::string common = entries.front().name;
    for (const PathMatch& entry : entries) {
        size_t i = 0;
        while (i < common.size() && i < entry.name.size() &&
               common[i] == entry.name[i]) {
            ++i;
        }
        common.resize(i);
    }
    return common;
}

// Completes the longest common prefix of matching paths from the filesystem.
// Directories get a trailing '/'. When several entries share a prefix, they
// are listed in hint and the buffer is extended only to the common prefix.
// When images_only is set, non-directory entries must have a supported image
// extension.
void complete_path_buffer(std::string& buffer, std::string& hint,
                          bool images_only = false)
{
    hint.clear();
    PathMatches matches;
    std::string message;
    if (!collect_path_matches(buffer, images_only, matches, message)) {
        hint = message;
        return;
    }
    std::string completed = common_prefix(matches.entries);
    if (matches.entries.size() == 1 && matches.entries.front().is_dir) {
        completed.push_back('/');
    }
    buffer = matches.dir_part + completed;
    if (matches.entries.size() > 1) {
        std::string listing = "Tab:";
        for (const PathMatch& entry : matches.entries) {
            if (listing.size() + entry.name.size() + 1 > 180) {
                listing += " ...";
                break;
            }
            listing += " " + entry.name;
        }
        hint = listing;
    }
}

// Completes the path argument of a command-mode line, preserving the command
// prefix (and any extra leading whitespace) before the path.
void complete_command_path(std::string& buffer, std::string& hint)
{
    static const char* const PREFIXES[] = {
        "open ", "saveas ", "recipe load ", "recipe save ",
    };
    for (const char* prefix : PREFIXES) {
        const size_t prefix_len = std::strlen(prefix);
        if (buffer.compare(0, prefix_len, prefix) != 0) {
            continue;
        }
        const std::string rest = buffer.substr(prefix_len);
        const size_t lead_count = rest.find_first_not_of(" \t");
        const std::string lead = lead_count == std::string::npos
                                     ? rest
                                     : rest.substr(0, lead_count);
        std::string candidate = lead_count == std::string::npos
                                    ? std::string()
                                    : rest.substr(lead_count);
        std::string local_hint;
        const bool images_only = std::strcmp(prefix, "open ") == 0;
        complete_path_buffer(candidate, local_hint, images_only);
        buffer = std::string(prefix) + lead + candidate;
        hint = local_hint;
        return;
    }
    hint = "Tab completes paths after :open, :saveas, :recipe load/save";
}

bool handle_prompt_resize()
{
    if (active_layout == nullptr) {
        return false;
    }
    if (ui_resize(active_layout)) {
        prompt_preview_pending = true;
        if (redraw_callback) {
            redraw_callback();
        }
        return true;
    }
    if (!ui_wait_for_valid_terminal()) {
        return false;
    }
    prompt_preview_pending = true;
    return true;
}

void flush_prompt_screen(int cursor_row, int cursor_col)
{
    wmove(details_win, cursor_row, cursor_col);
    wrefresh(details_win);
    if (prompt_preview_pending) {
        prompt_preview_pending = false;
        if (preview_refresh_callback) {
            preview_refresh_callback();
        }
        wmove(details_win, cursor_row, cursor_col);
        wrefresh(details_win);
    }
}

void flush_prompt_preview_only()
{
    if (prompt_preview_pending) {
        prompt_preview_pending = false;
        if (preview_refresh_callback) {
            preview_refresh_callback();
        }
    }
}
} // namespace

bool ui_prompt_save_path(std::string& path, const std::string& extension)
{
    if (details_win == nullptr) {
        return false;
    }

    const std::string label_name = format_label_from_extension(extension);
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_SAVE) : A_NORMAL;

    std::string buffer;
    std::string completion_hint;
    curs_set(1);
    while (true) {
        werase(details_win);
        if (colors_enabled) {
            wattron(details_win, menu_attr);
        } else {
            wattron(details_win, A_BOLD);
        }
        box(details_win, 0, 0);
        const std::string title = " Save as " + label_name + " ";
        mvwprintw(details_win, 0, 2, "%s", title.c_str());
        const int inner = std::max(0, getmaxx(details_win) - 2);
        const std::string label = "Save as: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(details_win, 1, 1, (label + shown).c_str(), inner);
        if (!completion_hint.empty()) {
            draw_line(details_win, 2, completion_hint);
        }
        draw_line(details_win, 3,
                  "Enter saves. Tab completes paths. Extension " + extension +
                      " is added if omitted.");
        draw_line(details_win, 4,
                  "Relative paths save from this folder; absolute paths start with /.");
        draw_line(details_win, 5,
                  "Selected format expects " + extension +
                      ". The folder must already exist.");
        draw_line(details_win, 6,
                  "Existing files ask before overwriting. Esc cancels.");
        wattroff(details_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(details_win) - 2);
        flush_prompt_screen(1, std::max(1, col));

        const int ch = getch();
        if (ch == KEY_RESIZE) {
            if (handle_prompt_resize()) {
                draw_keys_box(false);
                completion_hint.clear();
            } else {
                curs_set(0);
                path.clear();
                return false;
            }
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            break;
        }
        if (ch == 27) {
            curs_set(0);
            path.clear();
            return false;
        }
        if (ch == '\t') {
            complete_path_buffer(buffer, completion_hint);
        } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
            completion_hint.clear();
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            buffer.push_back((char)ch);
            completion_hint.clear();
        }
    }
    curs_set(0);
    if (buffer.empty()) {
        return false;
    }
    path = buffer;
    return true;
}

namespace
{
bool run_open_path_prompt(std::string& path, const std::string& error,
                          const std::string& initial_path,
                          bool activate_completion)
{
    if (details_win == nullptr) {
        return false;
    }
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_COMMAND) : A_NORMAL;
    const int candidate_attr =
        colors_enabled ? COLOR_PAIR(PAIR_FILTER) : A_BOLD;
    std::string buffer = initial_path;
    std::string shown_error = error;
    std::string completion_note;
    std::vector<PathMatch> completion_entries;
    std::string completion_dir;
    int completion_index = -1;
    int completion_scroll = 0;

    auto handle_tab = [&]() {
        shown_error.clear();
        if (completion_index >= 0 && !completion_entries.empty()) {
            completion_index =
                (completion_index + 1) %
                (int)completion_entries.size();
            completion_note.clear();
            return;
        }
        completion_note.clear();
        PathMatches matches;
        std::string message;
        if (!collect_path_matches(buffer, true, matches, message)) {
            completion_entries.clear();
            completion_index = -1;
            completion_scroll = 0;
            completion_note = message;
        } else if (matches.entries.size() == 1) {
            const PathMatch& match = matches.entries.front();
            buffer = matches.dir_part + match.name +
                     (match.is_dir ? "/" : "");
            completion_entries.clear();
            completion_index = -1;
            completion_scroll = 0;
        } else {
            buffer = matches.dir_part + common_prefix(matches.entries);
            completion_dir = matches.dir_part;
            completion_entries = matches.entries;
            completion_index = 0;
            completion_scroll = 0;
        }
    };

    auto take_highlighted = [&]() -> int {
        if (completion_index < 0 ||
            completion_index >= (int)completion_entries.size()) {
            return 0;
        }
        const PathMatch match =
            completion_entries[(size_t)completion_index];
        if (match.is_dir) {
            buffer = completion_dir + match.name + "/";
            completion_entries.clear();
            completion_index = -1;
            completion_scroll = 0;
            completion_note.clear();
            shown_error.clear();
            return 1;
        }
        buffer = completion_dir + match.name;
        return 2;
    };

    draw_keys_box(true);
    if (activate_completion) {
        handle_tab();
    }
    curs_set(1);
    while (true) {
        werase(details_win);
        if (colors_enabled) {
            wattron(details_win, menu_attr);
        } else {
            wattron(details_win, A_BOLD);
        }
        box(details_win, 0, 0);
        mvwprintw(details_win, 0, 2, " Open image ");
        const int inner = std::max(0, getmaxx(details_win) - 2);
        const std::string label = "Open: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(details_win, 1, 1, (label + shown).c_str(), inner);
        std::string status_line = "Type a relative or absolute path.";
        if (!shown_error.empty()) {
            status_line = "Error: " + shown_error;
        } else if (!completion_note.empty()) {
            status_line = completion_note;
        } else if (completion_index >= 0 && !completion_entries.empty()) {
            char status[64];
            std::snprintf(status, sizeof(status), "Tab: %d/%d  Enter selects",
                          completion_index + 1,
                          (int)completion_entries.size());
            status_line = status;
        }
        draw_line(details_win, 2, status_line);
        wattroff(details_win, colors_enabled ? menu_attr : A_BOLD);

        if (completion_index >= 0 && !completion_entries.empty()) {
            const int list_top = 3;
            const int list_rows =
                std::max(0, getmaxy(details_win) - 1 - list_top);
            if (completion_index < completion_scroll) {
                completion_scroll = completion_index;
            }
            if (list_rows > 0 &&
                completion_index >= completion_scroll + list_rows) {
                completion_scroll = completion_index - list_rows + 1;
            }
            completion_scroll =
                std::clamp(completion_scroll, 0,
                           std::max(0, (int)completion_entries.size() -
                                           list_rows));
            for (int row = 0; row < list_rows; ++row) {
                const int index = completion_scroll + row;
                if (index >= (int)completion_entries.size()) {
                    break;
                }
                const PathMatch& match = completion_entries[(size_t)index];
                const bool selected = index == completion_index;
                std::string text;
                if (icons_enabled) {
                    const char* icon =
                        match.is_dir ? "\uf07b" : "\uf03e";
                    text = std::string(" ") + icon + " " + match.name +
                           (match.is_dir ? "/" : "");
                } else {
                    text = "  " + match.name +
                           (match.is_dir ? "/" : "");
                }
                const int cols = visible_columns(text);
                if (cols < inner) {
                    text.append((size_t)(inner - cols), ' ');
                }
                const int row_attr =
                    selected ? selected_row_attr() : candidate_attr;
                wattron(details_win, row_attr);
                mvwaddstr(details_win, list_top + row, 1, text.c_str());
                wattroff(details_win, row_attr);
            }
        }

        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(details_win) - 2);
        flush_prompt_screen(1, std::max(1, col));

        const int ch = getch();
        if (ch == KEY_RESIZE) {
            if (handle_prompt_resize()) {
                draw_keys_box(true);
                shown_error.clear();
            } else {
                curs_set(0);
                draw_keys_box(false);
                path.clear();
                return false;
            }
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            const int result = take_highlighted();
            if (result == 1) {
                continue;
            }
            if (result == 0 && buffer.empty()) {
                shown_error = "No file name entered";
                continue;
            }
            break;
        }
        if (ch == 27) {
            curs_set(0);
            draw_keys_box(false);
            path.clear();
            return false;
        }
        if (ch == KEY_CTRL_N) {
            shown_error.clear();
            if (completion_index >= 0 && !completion_entries.empty()) {
                completion_index =
                    (completion_index + 1) %
                    (int)completion_entries.size();
                completion_note.clear();
            } else {
                handle_tab();
            }
        } else if (ch == KEY_CTRL_P) {
            shown_error.clear();
            if (completion_index >= 0 && !completion_entries.empty()) {
                completion_index =
                    (completion_index - 1 +
                     (int)completion_entries.size()) %
                    (int)completion_entries.size();
                completion_note.clear();
            } else {
                handle_tab();
                if (completion_index >= 0 && !completion_entries.empty()) {
                    completion_index =
                        (int)completion_entries.size() - 1;
                }
            }
        } else if (ch == KEY_CTRL_Y) {
            if (take_highlighted() == 2) {
                break;
            }
            continue;
        } else if (ch == '\t') {
            handle_tab();
        } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            completion_entries.clear();
            completion_index = -1;
            completion_scroll = 0;
            completion_note.clear();
            shown_error.clear();
            if (!buffer.empty()) {
                buffer.pop_back();
            }
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            completion_entries.clear();
            completion_index = -1;
            completion_scroll = 0;
            completion_note.clear();
            shown_error.clear();
            buffer.push_back((char)ch);
        }
    }
    curs_set(0);
    draw_keys_box(false);
    path = buffer;
    return true;
}
} // namespace

bool ui_prompt_open_path(std::string& path, const std::string& error)
{
    return run_open_path_prompt(path, error, "", false);
}

bool ui_prompt_text_input(std::string& text)
{
    if (details_win == nullptr) {
        return false;
    }
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_COMMAND) : A_NORMAL;
    std::string buffer = text;
    std::string shown_error;
    curs_set(1);
    while (true) {
        werase(details_win);
        if (colors_enabled) {
            wattron(details_win, menu_attr);
        } else {
            wattron(details_win, A_BOLD);
        }
        box(details_win, 0, 0);
        mvwprintw(details_win, 0, 2, " Text ");
        const int inner = std::max(0, getmaxx(details_win) - 2);
        const std::string label = "Text: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(details_win, 1, 1, (label + shown).c_str(), inner);
        if (!shown_error.empty()) {
            draw_line(details_win, 2, "Error: " + shown_error);
        }
        draw_line(details_win, 3, "Enter confirms. Esc cancels.");
        draw_line(details_win, 4, "ASCII printable characters only.");
        draw_line(details_win, 5, "Max 120 characters. Backspace deletes.");
        wattroff(details_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(details_win) - 2);
        wmove(details_win, 1, std::max(1, col));
        wrefresh(details_win);
        const int ch = getch();
        if (ch == KEY_RESIZE) {
            if (handle_prompt_resize()) {
                draw_keys_box(false);
                shown_error.clear();
            } else {
                curs_set(0);
                text.clear();
                return false;
            }
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            if (buffer.empty()) {
                shown_error = "Text cannot be empty";
                continue;
            }
            break;
        }
        if (ch == 27) {
            curs_set(0);
            text.clear();
            return false;
        }
        if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
            shown_error.clear();
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 120) {
            buffer.push_back((char)ch);
            shown_error.clear();
        }
    }
    curs_set(0);
    text = buffer;
    return true;
}

OverwriteChoice ui_confirm_overwrite(const std::string& path,
                                     const std::string& new_path)
{
    if (details_win == nullptr) {
        return OverwriteChoice::Cancel;
    }
    auto fit_path = [&](const std::string& raw, int inner) {
        std::string shown = raw;
        if ((int)shown.size() > inner) {
            const int keep = std::max(0, inner - 3);
            shown = "..." + shown.substr(shown.size() - (size_t)keep);
        }
        return shown;
    };
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_SAVE) : A_NORMAL;
    while (true) {
        werase(details_win);
        if (colors_enabled) {
            wattron(details_win, menu_attr);
        } else {
            wattron(details_win, A_BOLD);
        }
        box(details_win, 0, 0);
        mvwprintw(details_win, 0, 2, " File exists ");
        const int inner = std::max(0, getmaxx(details_win) - 2);
        draw_line(details_win, 1, "File already exists:");
        draw_line(details_win, 2, fit_path(path, inner));
        draw_line(details_win, 3, "n would save as:");
        draw_line(details_win, 4, fit_path(new_path, inner));
        draw_line(details_win, 6, "y overwrite  n new  c cancel");
        wattroff(details_win, colors_enabled ? menu_attr : A_BOLD);
        wrefresh(details_win);
        flush_prompt_preview_only();
        const int ch = getch();
        if (ch == KEY_RESIZE) {
            if (handle_prompt_resize()) {
                draw_keys_box(false);
            } else {
                return OverwriteChoice::Cancel;
            }
            continue;
        }
        if (ch == 'y' || ch == 'Y') {
            return OverwriteChoice::Overwrite;
        }
        if (ch == 'n' || ch == 'N') {
            return OverwriteChoice::NewFile;
        }
        return OverwriteChoice::Cancel;
    }
}

bool ui_prompt_command(std::string& command)
{
    if (details_win == nullptr) {
        return false;
    }

    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_COMMAND) : A_NORMAL;
    std::string buffer;
    std::string completion_hint;
    curs_set(1);
    while (true) {
        werase(details_win);
        if (colors_enabled) {
            wattron(details_win, menu_attr);
        } else {
            wattron(details_win, A_BOLD);
        }
        box(details_win, 0, 0);
        mvwprintw(details_win, 0, 2, " Command ");
        const int inner = std::max(0, getmaxx(details_win) - 2);
        const std::string label = ":";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(details_win, 1, 1, (label + shown).c_str(), inner);
        if (!completion_hint.empty()) {
            draw_line(details_win, 2, completion_hint);
        }
        draw_line(details_win, 3,
                  ":save [png|jpg|webp|bmp|tiff] [quality]   :saveas <path>");
        draw_line(details_win, 4,
                  ":open <path>  :reset  :recipe load/save <path>  :theme <name>  :q");
        draw_line(details_win, 5,
                  "Tab completes paths. Relative paths use this folder; absolute start with /.");
        draw_line(details_win, 6, "Enter runs command. Esc cancels.");
        wattroff(details_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(details_win) - 2);
        flush_prompt_screen(1, std::max(1, col));

        const int ch = getch();
        if (ch == KEY_RESIZE) {
            if (handle_prompt_resize()) {
                draw_keys_box(false);
                completion_hint.clear();
            } else {
                curs_set(0);
                command.clear();
                return false;
            }
            continue;
        }
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            break;
        }
        if (ch == 27) {
            curs_set(0);
            command.clear();
            return false;
        }
        if (ch == '\t') {
            if (buffer.compare(0, 5, "open ") == 0) {
                const std::string rest = buffer.substr(5);
                const size_t lead_count = rest.find_first_not_of(" \t");
                const std::string lead =
                    lead_count == std::string::npos ? rest
                                                    : rest.substr(0, lead_count);
                std::string candidate_path =
                    lead_count == std::string::npos
                        ? std::string()
                        : rest.substr(lead_count);
                std::string chosen;
                if (!run_open_path_prompt(chosen, "", candidate_path, true)) {
                    curs_set(0);
                    command.clear();
                    return false;
                }
                command = "open " + lead + chosen;
                curs_set(0);
                return true;
            }
            complete_command_path(buffer, completion_hint);
        } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
            completion_hint.clear();
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            buffer.push_back((char)ch);
            completion_hint.clear();
        }
    }
    curs_set(0);
    if (buffer.empty()) {
        return false;
    }
    command = buffer;
    return true;
}

void ui_shutdown()
{
    if (preview_win != nullptr) {
        // Remove the terminal image before leaving the alternate screen.
        const char* clear = "\033_Ga=d,d=A\033\\";
        std::fwrite(clear, 1, std::strlen(clear), stdout);
        std::fflush(stdout);
    }
    if (side_win != nullptr) {
        delwin(side_win);
        side_win = nullptr;
    }
    if (preview_win != nullptr) {
        delwin(preview_win);
        preview_win = nullptr;
    }
    if (details_win != nullptr) {
        delwin(details_win);
        details_win = nullptr;
    }
    endwin();
}

UiAction ui_handle_key(int key, Editor& editor, const PictureInfo& info)
{
    if (modal_mode == ModalMode::Crop) {
        transforms::Transform transform = editor.transform();
        const double aspect = CROP_ASPECTS[crop_aspect_index];
        const double image_aspect = current_image_aspect(transform, info);
        switch (key) {
            case 'h':
                transform.crop_x -= 0.02;
                clamp_crop(transform);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'l':
                transform.crop_x += 0.02;
                clamp_crop(transform);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'k':
                transform.crop_y -= 0.02;
                clamp_crop(transform);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'j':
                transform.crop_y += 0.02;
                clamp_crop(transform);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'H':
                resize_crop(transform, -0.02, 0.0, aspect, image_aspect);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'L':
                resize_crop(transform, 0.02, 0.0, aspect, image_aspect);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'K':
                resize_crop(transform, 0.0, -0.02, aspect, image_aspect);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'J':
                resize_crop(transform, 0.0, 0.02, aspect, image_aspect);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'p':
                crop_aspect_index =
                    (crop_aspect_index + 1) %
                    (int)(sizeof(CROP_ASPECTS) / sizeof(CROP_ASPECTS[0]));
                if (CROP_ASPECTS[crop_aspect_index] > 0.0) {
                    set_crop_aspect(transform, image_aspect,
                                    CROP_ASPECTS[crop_aspect_index]);
                    editor.update_transform(transform);
                    return UiEvent::Changed;
                }
                return UiEvent::Redraw;
            case '[':
                transform.straighten =
                    std::clamp(transform.straighten - 1, -45, 45);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case ']':
                transform.straighten =
                    std::clamp(transform.straighten + 1, -45, 45);
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'r':
                transform.rotation = (transform.rotation + 90) % 360;
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'f':
                transform.flip_h = !transform.flip_h;
                editor.update_transform(transform);
                return UiEvent::Changed;
            case 'F':
                transform.flip_v = !transform.flip_v;
                editor.update_transform(transform);
                return UiEvent::Changed;
            case '\n':
            case '\r':
            case KEY_ENTER:
                editor.end_transform_session(true);
                modal_mode = ModalMode::None;
                ui_set_status("Transform applied");
                return UiEvent::Changed;
            case 27:
                editor.end_transform_session(false);
                modal_mode = ModalMode::None;
                ui_set_status("Transform cancelled");
                return UiEvent::Changed;
            default:
                return UiEvent::None;
        }
    }

    if (modal_mode == ModalMode::SaveQuality) {
        auto adjust_quality = [&](int delta) {
            modal_quality = std::clamp(modal_quality + delta, 1, 100);
        };
        switch (key) {
            case 27:
                modal_mode = ModalMode::None;
                ui_set_status("Save cancelled");
                return UiEvent::Redraw;
            case 'h':
            case KEY_LEFT:
                adjust_quality(-5);
                return UiEvent::Redraw;
            case 'l':
            case KEY_RIGHT:
                adjust_quality(5);
                return UiEvent::Redraw;
            case 'H':
                adjust_quality(-1);
                return UiEvent::Redraw;
            case 'L':
                adjust_quality(1);
                return UiEvent::Redraw;
            case '\n':
            case '\r':
            case KEY_ENTER: {
                const bool save_as = modal_save_as;
                const std::string extension = modal_extension;
                modal_mode = ModalMode::None;
                ui_set_status(save_as
                                  ? "Choose save path for " + extension
                                  : "Saving as " + extension);
                return UiAction(save_as ? UiEvent::SaveAs : UiEvent::Save,
                                extension, modal_quality);
            }
            default:
                return UiEvent::None;
        }
    }

    if (modal_mode != ModalMode::None) {
        const int count = modal_item_count();
        if (key == ':' && modal_mode == ModalMode::Help) {
            return UiEvent::Command;
        }
        if (key == 27) {
            if (modal_mode == ModalMode::AddFilter && modal_add_in_list) {
                modal_add_in_list = false;
                modal_index = add_active_category;
                modal_scroll = 0;
                return UiEvent::Redraw;
            }
            const ModalMode previous = modal_mode;
            modal_mode = ModalMode::None;
            if (previous == ModalMode::AddFilter) {
                ui_set_status("Add cancelled");
            } else if (previous == ModalMode::SaveFormat) {
                ui_set_status("Save cancelled");
            } else {
                ui_set_status("");
            }
            return UiEvent::Redraw;
        }
        switch (key) {
            case 'j':
            case KEY_DOWN:
                if (modal_index + 1 < count) {
                    modal_index++;
                }
                return UiEvent::Redraw;
            case 'k':
            case KEY_UP:
                if (modal_index > 0) {
                    modal_index--;
                }
                return UiEvent::Redraw;
            case 'l':
            case KEY_RIGHT:
                if (modal_mode == ModalMode::AddFilter &&
                    !modal_add_in_list) {
                    add_active_category = modal_index;
                    modal_add_in_list = true;
                    modal_index = 0;
                    modal_scroll = 0;
                    return UiEvent::Redraw;
                }
                return UiEvent::None;
            case 'h':
            case KEY_LEFT:
                if (modal_mode == ModalMode::AddFilter &&
                    modal_add_in_list) {
                    modal_add_in_list = false;
                    modal_index = add_active_category;
                    modal_scroll = 0;
                    return UiEvent::Redraw;
                }
                return UiEvent::None;
            case '\n':
            case '\r':
            case KEY_ENTER: {
                if (modal_mode == ModalMode::Help) {
                    modal_mode = ModalMode::None;
                    return UiEvent::Redraw;
                }
                if (modal_mode == ModalMode::AddFilter) {
                    if (!modal_add_in_list) {
                        add_active_category = modal_index;
                        modal_add_in_list = true;
                        modal_index = 0;
                        modal_scroll = 0;
                        return UiEvent::Redraw;
                    }
                    const filters::FilterKind kind =
                        filters::filter_category(add_active_category)
                            .kinds[modal_index];
                    if (kind == filters::FilterKind::Text) {
                        std::string text;
                        if (!ui_prompt_text_input(text)) {
                            ui_set_status("Add cancelled");
                            return UiEvent::Redraw;
                        }
                        modal_mode = ModalMode::None;
                        modal_add_in_list = false;
                        filters::Filter filter = filters::make_filter(kind);
                        filters::set_filter_param_text(filter, 0, text);
                        editor.add_filter(std::move(filter));
                        ui_set_status("Added text");
                        return UiEvent::Changed;
                    }
                    modal_mode = ModalMode::None;
                    modal_add_in_list = false;
                    editor.add_filter(kind);
                    ui_set_status(std::string("Added ") +
                                  filters::kind_name(kind));
                    return UiEvent::Changed;
                }
                const SaveFormat& format = SAVE_FORMATS[modal_index];
                const bool save_as = modal_save_as;
                if (format.lossy) {
                    modal_extension = format.extension;
                    modal_quality = default_quality;
                    modal_mode = ModalMode::SaveQuality;
                    return UiEvent::Redraw;
                }
                const std::string extension = format.extension;
                modal_mode = ModalMode::None;
                ui_set_status(save_as
                                  ? "Choose save path for " + extension
                                  : "Saving as " + extension);
                return UiAction(save_as ? UiEvent::SaveAs : UiEvent::Save,
                                extension);
            }
            default:
                return UiEvent::None;
        }
    }

    switch (key) {
        case 'q':
            return UiEvent::Quit;
        case '\n':
        case '\r':
        case KEY_ENTER: {
            const filters::Filter* selected = editor.selected_filter();
            if (selected != nullptr &&
                filters::filter_param_is_text(*selected,
                                              editor.selected_param())) {
                std::string text =
                    filters::filter_param_text(*selected,
                                               editor.selected_param());
                if (!ui_prompt_text_input(text)) {
                    ui_set_status("Text edit cancelled");
                    return UiEvent::Redraw;
                }
                if (editor.set_selected_text(text)) {
                    ui_set_status("Edited text");
                    return UiEvent::Changed;
                }
                return UiEvent::Redraw;
            }
            return UiEvent::None;
        }
        case ':':
            return UiEvent::Command;
        case '?':
            modal_mode = ModalMode::Help;
            modal_index = 0;
            modal_scroll = 0;
            return UiEvent::Redraw;
        case 'c':
            editor.begin_transform_session();
            modal_mode = ModalMode::Crop;
            crop_aspect_index = 0;
            return UiEvent::Changed;
        case 'X':
            editor.toggle_bypass_preview();
            if (editor.bypass_preview()) {
                ui_set_status("Preview: ORIGINAL (press X to restore filters)");
            } else {
                ui_set_status("Preview: filters on");
            }
            return UiEvent::Changed;
        case 's':
            modal_mode = ModalMode::SaveFormat;
            modal_index = 0;
            modal_scroll = 0;
            modal_save_as = false;
            modal_quality = default_quality;
            return UiEvent::Redraw;
        case 'S':
            modal_mode = ModalMode::SaveFormat;
            modal_index = 0;
            modal_scroll = 0;
            modal_save_as = true;
            modal_quality = default_quality;
            return UiEvent::Redraw;
        case 'a':
            modal_mode = ModalMode::AddFilter;
            modal_add_in_list = false;
            add_active_category = 0;
            modal_index = 0;
            modal_scroll = 0;
            return UiEvent::Redraw;
        case 'r':
            if (editor.clear_stack()) {
                ui_set_status("Stack and geometry reset");
                return UiEvent::Changed;
            }
            ui_set_status("Stack already empty");
            return UiEvent::Redraw;
        case 'x':
            if (editor.toggle_selected()) {
                ui_set_status(std::string(editor.selected_enabled()
                                              ? "Enabled "
                                              : "Disabled ") +
                              filters::filter_name(*editor.selected_filter()));
                return UiEvent::Changed;
            }
            ui_set_status("No filter selected");
            return UiEvent::Redraw;
        case 'j':
        case KEY_DOWN:
            editor.select_next();
            return UiEvent::Redraw;
        case 'k':
        case KEY_UP:
            editor.select_prev();
            return UiEvent::Redraw;
        case 'h':
        case KEY_LEFT:
            if (editor.adjust_selected(-1, 5)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'l':
        case KEY_RIGHT:
            if (editor.adjust_selected(1, 5)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'H':
            if (editor.adjust_selected(-1, 1)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'L':
            if (editor.adjust_selected(1, 1)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'd':
            if (editor.delete_selected()) {
                const auto& item = editor.clipboard();
                ui_set_status(std::string("Deleted and yanked ") +
                              (item.has_value()
                                   ? filters::filter_name(item->filter)
                                   : "filter"));
                return UiEvent::Changed;
            }
            ui_set_status("Nothing to delete");
            return UiEvent::Redraw;
        case 'y':
            if (editor.yank_selected()) {
                ui_set_status(std::string("Yanked ") +
                              filters::filter_name(*editor.selected_filter()));
            } else {
                ui_set_status("Nothing to yank");
            }
            return UiEvent::Redraw;
        case 'p':
            if (editor.paste_after()) {
                ui_set_status(std::string("Pasted ") +
                              filters::filter_name(
                                  editor.clipboard()->filter));
                return UiEvent::Changed;
            }
            ui_set_status("Register empty");
            return UiEvent::Redraw;
        case 'P':
            if (editor.paste_before()) {
                ui_set_status(std::string("Pasted ") +
                              filters::filter_name(
                                  editor.clipboard()->filter));
                return UiEvent::Changed;
            }
            ui_set_status("Register empty");
            return UiEvent::Redraw;
        case 'J':
            if (editor.move_selected(1)) {
                ui_set_status(std::string("Moved ") +
                              filters::filter_name(*editor.selected_filter()) +
                              " down");
                return UiEvent::Changed;
            }
            ui_set_status("Cannot move down");
            return UiEvent::Redraw;
        case 'K':
            if (editor.move_selected(-1)) {
                ui_set_status(std::string("Moved ") +
                              filters::filter_name(*editor.selected_filter()) +
                              " up");
                return UiEvent::Changed;
            }
            ui_set_status("Cannot move up");
            return UiEvent::Redraw;
        case 'u':
            if (editor.undo()) {
                ui_set_status("Undo");
                return UiEvent::Changed;
            }
            ui_set_status("Nothing to undo");
            return UiEvent::Redraw;
        case KEY_CTRL_R: // Ctrl-r
            if (editor.redo()) {
                ui_set_status("Redo");
                return UiEvent::Changed;
            }
            ui_set_status("Nothing to redo");
            return UiEvent::Redraw;
        case 27:
            status_text.clear();
            return UiEvent::Redraw;
        default:
            return UiEvent::None;
    }
}
