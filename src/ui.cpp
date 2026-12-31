#include "ui.hpp"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <vector>
#include <ncurses.h>

#include "logo_image.hpp"

namespace
{
constexpr int LEFT_WIDTH = 36;
constexpr int HOTKEY_HEIGHT = 9;
constexpr int MIN_COLS = LEFT_WIDTH + 30;
constexpr int MIN_ROWS = HOTKEY_HEIGHT + 5;
constexpr int BAR_WIDTH = 8;
constexpr int KEY_CTRL_R = 18;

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
    ":q",
};

enum PalettePair
{
    PAIR_BLUE = 1,
    PAIR_WHITE,
    PAIR_RED,
    PAIR_CYAN,
    PAIR_MAGENTA,
    PAIR_GREEN,
    PAIR_SELECTED, // highlighted item: black text on yellow background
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

WINDOW* side_win = nullptr;
WINDOW* preview_win = nullptr;
WINDOW* hotkey_win = nullptr;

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
    mvwaddnstr(win, row, 1, text.c_str(), width);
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
        case ModalMode::AddFilter: return PAIR_CYAN;
        case ModalMode::SaveFormat:
        case ModalMode::SaveQuality: return PAIR_MAGENTA;
        case ModalMode::Help: return PAIR_BLUE;
        case ModalMode::Crop: return PAIR_RED;
        case ModalMode::None: break;
    }
    return PAIR_WHITE;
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

std::string filter_line(int index, const filters::FilterEntry& entry,
                        bool selected)
{
    const filters::Filter& filter = entry.filter;
    const int value = filters::filter_value(filter);
    const int minimum = filters::filter_min(filter);
    const int maximum = filters::filter_max(filter);
    const int filled = maximum > minimum
        ? (int)((double)(value - minimum) / (maximum - minimum) * BAR_WIDTH +
                0.5)
        : 0;
    std::string bar((size_t)std::clamp(filled, 0, BAR_WIDTH), '#');
    bar.append((size_t)std::max(0, BAR_WIDTH - (int)bar.size()), '-');

    char line[96];
    std::snprintf(line, sizeof(line), "%c%c%2d %-11s [%s] %3d%%",
                  selected ? '>' : ' ', entry.enabled ? '+' : 'x',
                  index + 1, filters::filter_name(filter), bar.c_str(), value);
    return line;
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
    const int visible = std::max(1, getmaxy(side_win) - 4);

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
        draw_line(side_win, 6, " h/j/k/l   move crop");
        draw_line(side_win, 7, " H/L       width -/+");
        draw_line(side_win, 8, " K/J       height -/+");
        draw_line(side_win, 9, " p         cycle aspect");
        draw_line(side_win, 10, " [ / ]     straighten -/+");
        draw_line(side_win, 11, " r rotate  f/F flip H/V");
        draw_line(side_win, 12, " Enter apply   Esc cancel");
        wattroff(side_win, theme_attr);
    } else if (modal_mode == ModalMode::SaveQuality) {
        wattron(side_win, theme_attr);
        draw_line(side_win, 1, " Save quality (" +
                                  format_label_from_extension(modal_extension) +
                                  ")");
        const int filled =
            (int)((modal_quality - 1) / 99.0 * BAR_WIDTH + 0.5);
        std::string bar((size_t)std::clamp(filled, 0, BAR_WIDTH), '#');
        bar.append((size_t)std::max(0, BAR_WIDTH - (int)bar.size()), '-');
        char line[96];
        std::snprintf(line, sizeof(line), " [%s] %3d%%", bar.c_str(),
                      modal_quality);
        draw_line(side_win, 3, line);
        draw_line(side_win, 5, " h/l       -5 / +5");
        draw_line(side_win, 6, " H/L       -1 / +1");
        draw_line(side_win, 8, " Enter save   Esc cancel");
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
                std::snprintf(text, sizeof(text), "%c %-12s %2d",
                              selected ? '>' : ' ', category.name,
                              category.count);
            } else if (modal_mode == ModalMode::AddFilter) {
                const filters::FilterKind kind =
                    filters::filter_category(add_active_category).kinds[index];
                const filters::Filter sample = filters::make_filter(kind);
                std::snprintf(text, sizeof(text), "%c %-11s %4d%%",
                              selected ? '>' : ' ', filters::kind_name(kind),
                              filters::filter_value(sample));
            } else if (modal_mode == ModalMode::SaveFormat) {
                std::snprintf(text, sizeof(text), "%c %s",
                              selected ? '>' : ' ',
                              SAVE_FORMATS[index].label);
            } else {
                std::snprintf(text, sizeof(text), "  %s",
                              HELP_LINES[index]);
            }
            std::string padded(text);
            if ((int)padded.size() < inner) {
                padded.append((size_t)(inner - (int)padded.size()), ' ');
            }
            const bool highlighted =
                selected && modal_mode != ModalMode::Help;
            const int row_attr =
                highlighted ? selected_attr : theme_attr;
            wattron(side_win, row_attr);
            mvwaddnstr(side_win, 2 + row, 1, padded.c_str(), inner);
            wattroff(side_win, row_attr);
        }
    } else if (editor.empty()) {
        mvwprintw(side_win, 1, 1, " Filter stack (0)");
        draw_line(side_win, 2, "  (empty)");
        draw_line(side_win, 3, "  press a to add a filter");
    } else {
        mvwprintw(side_win, 1, 1, " Filter stack (%d)", editor.size());
        if (editor.selected() < side_scroll) {
            side_scroll = editor.selected();
        }
        if (editor.selected() >= side_scroll + visible) {
            side_scroll = editor.selected() - visible + 1;
        }
        side_scroll = std::clamp(side_scroll, 0,
                                 std::max(0, editor.size() - visible));

        const filters::FilterStack& stack = editor.stack();
        for (int row = 0; row < visible; row++) {
            const int index = side_scroll + row;
            if (index >= editor.size()) {
                break;
            }
            const bool selected = index == editor.selected();
            std::string text =
                filter_line(index, stack[(size_t)index], selected);
            if ((int)text.size() < inner) {
                text.append((size_t)(inner - (int)text.size()), ' ');
            }
            if (selected) {
                wattron(side_win, selected_attr);
            }
            mvwaddnstr(side_win, 2 + row, 1, text.c_str(), inner);
            if (selected) {
                wattroff(side_win, selected_attr);
            }
        }
    }

    if (!modal) {
        draw_line(side_win, getmaxy(side_win) - 2,
                  transform_summary(editor.transform()));
    }

    wrefresh(side_win);
}

void draw_bottom_bar(const Editor& editor, const PictureInfo& info)
{
    if (hotkey_win == nullptr) {
        return;
    }

    preview_bypassed_display = editor.bypass_preview();
    werase(hotkey_win);
    const bool modal = modal_mode != ModalMode::None;
    box(hotkey_win, 0, 0);
    if (editor.bypass_preview()) {
        mvwprintw(hotkey_win, 0, 2, " Controls [ORIGINAL] ");
    } else {
        mvwprintw(hotkey_win, 0, 2, " Controls ");
    }

    draw_line(hotkey_win, 1,
              "File: " + info.filename + "  " + std::to_string(info.width) +
                  "x" + std::to_string(info.height));

    if (const filters::Filter* selected = editor.selected_filter()) {
        char line[128];
        std::snprintf(line, sizeof(line), "Selected %d/%d: %s %d%%%s",
                      editor.selected() + 1, editor.size(),
                      filters::filter_name(*selected),
                      filters::filter_value(*selected),
                      editor.selected_enabled() ? "" : " [off]");
        draw_line(hotkey_win, 2, line);
    } else {
        draw_line(hotkey_win, 2, "Selected: (none)");
    }

    draw_line(hotkey_win, 3,
              "j/k select  h/l adjust  H/L fine  a add  d delete  y yank  x toggle");
    draw_line(hotkey_win, 4,
              "p/P paste  J/K move  u/C-r undo/redo  s/S save  c crop  X bypass  : cmd  ? help");

    if (modal) {
        if (modal_mode == ModalMode::Help && !status_text.empty()) {
            draw_line(hotkey_win, 5, status_text);
        }
        if (modal_mode == ModalMode::AddFilter) {
            draw_line(hotkey_win, 6,
                      modal_add_in_list
                          ? "Add filter: j/k choose  Enter add  h/Esc back"
                          : "Add filter: j/k category  Enter/l open  Esc cancel");
        } else if (modal_mode == ModalMode::SaveFormat) {
            draw_line(hotkey_win, 6,
                      modal_save_as
                          ? "Save as: j/k choose format  Enter choose  Esc cancel"
                          : "Save: j/k choose format  Enter save  Esc cancel");
        } else if (modal_mode == ModalMode::SaveQuality) {
            draw_line(hotkey_win, 6,
                      "Quality: h/l -5/+5  H/L -1/+1  Enter confirm  Esc cancel");
        } else if (modal_mode == ModalMode::Crop) {
            draw_line(hotkey_win, 6,
                      "Crop: h/j/k/l move  H/L/K/J size  p aspect  r rot  f/F flip  [ ] str  Enter/Esc");
        } else {
            draw_line(hotkey_win, 6,
                      "Help: j/k scroll  Esc close");
        }
    } else if (!status_text.empty()) {
        draw_line(hotkey_win, 6, status_text);
    }

    wrefresh(hotkey_win);
}

void destroy_windows()
{
    if (side_win != nullptr) {
        delwin(side_win);
        side_win = nullptr;
    }
    if (preview_win != nullptr) {
        delwin(preview_win);
        preview_win = nullptr;
    }
    if (hotkey_win != nullptr) {
        delwin(hotkey_win);
        hotkey_win = nullptr;
    }
}

bool configure_windows(int rows, int cols, UiLayout* layout)
{
    if (cols < MIN_COLS || rows < MIN_ROWS) {
        return false;
    }
    destroy_windows();
    side_win = newwin(rows, LEFT_WIDTH, 0, 0);
    const int right_width = cols - LEFT_WIDTH;
    const int preview_height = rows - HOTKEY_HEIGHT;
    preview_win = newwin(preview_height, right_width, 0, LEFT_WIDTH);
    hotkey_win =
        newwin(HOTKEY_HEIGHT, right_width, preview_height, LEFT_WIDTH);
    if (side_win == nullptr || preview_win == nullptr ||
        hotkey_win == nullptr) {
        destroy_windows();
        return false;
    }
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

bool ui_init(UiLayout* layout)
{
    std::setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);

    colors_enabled = has_colors();
    if (colors_enabled) {
        start_color();
        const bool default_bg = (use_default_colors() == OK);
        const short bg = default_bg ? -1 : COLOR_BLACK;
        init_pair(PAIR_BLUE, COLOR_BLUE, bg);
        init_pair(PAIR_WHITE, COLOR_WHITE, bg);
        init_pair(PAIR_RED, COLOR_RED, bg);
        init_pair(PAIR_CYAN, COLOR_CYAN, bg);
        init_pair(PAIR_MAGENTA, COLOR_MAGENTA, bg);
        init_pair(PAIR_GREEN, COLOR_GREEN, bg);
        init_pair(PAIR_SELECTED, COLOR_BLACK, COLOR_YELLOW);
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
    return true;
}

bool ui_resize(UiLayout* layout)
{
    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    return configure_windows(rows, cols, layout);
}

void ui_show_splash()
{
    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    erase();

    const char* title = "LomoLabs DeadPixel";
    const char* hint = "press any key to continue";

    // The logo is square and terminal cells are roughly twice as tall as
    // wide, so use two columns per row of image height.
    const int max_cols = std::max(1, std::min(cols - 2, 80));
    const int max_rows = std::max(1, rows - 3);
    int image_rows = std::max(1, std::min(max_rows, max_cols / 2));
    int image_cols = image_rows * 2;
    if (image_cols > max_cols) {
        image_cols = max_cols;
        image_rows = std::max(1, image_cols / 2);
    }

    const int content_rows = image_rows + 3;
    const int top = std::max(0, (rows - content_rows) / 2);
    const int left = std::max(0, (cols - image_cols) / 2);
    const int title_row = top + image_rows + 1;
    const int hint_row = title_row + 1;

    attron(A_BOLD);
    mvaddstr(title_row,
             std::max(0, (cols - (int)std::strlen(title)) / 2), title);
    attroff(A_BOLD);
    if (hint_row < rows) {
        mvaddstr(hint_row,
                 std::max(0, (cols - (int)std::strlen(hint)) / 2), hint);
    }

    // Let ncurses place the cursor at the image origin, then emit the PNG
    // directly via the Kitty graphics protocol without moving the cursor.
    move(top, left);
    refresh();

    const std::vector<unsigned char> png_bytes(
        logo_image::png, logo_image::png + logo_image::png_size);
    const std::string b64 = base64_encode(png_bytes);
    std::string out = "\033_Ga=d,d=A\033\\";
    append_kitty_image(out, b64, image_cols, image_rows);
    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fflush(stdout);

    getch();

    const char* clear = "\033_Ga=d,d=A\033\\";
    std::fwrite(clear, 1, std::strlen(clear), stdout);
    std::fflush(stdout);
    erase();
    refresh();
}

void ui_draw_panes(const Editor& editor, const PictureInfo& info)
{
    draw_side_pane(editor);
    draw_bottom_bar(editor, info);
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
        colors_enabled ? COLOR_PAIR(PAIR_RED) : A_BOLD;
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
bool is_directory_path(const std::filesystem::path& path)
{
    std::error_code ec;
    return std::filesystem::is_directory(path, ec);
}

// Completes the longest common prefix of matching paths from the filesystem.
// Directories get a trailing '/'. When several entries share a prefix, they
// are listed in hint and the buffer is extended only to the common prefix.
void complete_path_buffer(std::string& buffer, std::string& hint)
{
    hint.clear();
    const size_t slash = buffer.find_last_of('/');
    const std::string dir_part =
        slash == std::string::npos ? std::string() : buffer.substr(0, slash + 1);
    const std::string prefix =
        slash == std::string::npos ? buffer : buffer.substr(slash + 1);
    const std::string search_dir = dir_part.empty() ? "." : dir_part;

    std::error_code ec;
    std::filesystem::directory_iterator it(search_dir, ec);
    if (ec) {
        hint = "Cannot list directory: " + search_dir;
        return;
    }
    std::vector<std::string> matches;
    for (const std::filesystem::directory_entry& entry : it) {
        const std::string name = entry.path().filename().string();
        if (name.empty()) {
            continue;
        }
        if (name[0] == '.' && (prefix.empty() || prefix[0] != '.')) {
            continue;
        }
        if (name.compare(0, prefix.size(), prefix) == 0) {
            matches.push_back(name);
        }
    }
    if (matches.empty()) {
        hint = "No matches";
        return;
    }
    std::sort(matches.begin(), matches.end());
    std::string common = matches.front();
    for (const std::string& name : matches) {
        size_t i = 0;
        while (i < common.size() && i < name.size() &&
               common[i] == name[i]) {
            ++i;
        }
        common.resize(i);
    }
    std::string completed = common;
    if (matches.size() == 1 &&
        is_directory_path((std::filesystem::path(search_dir) / common))) {
        completed.push_back('/');
    }
    buffer = dir_part + completed;
    if (matches.size() > 1) {
        std::string listing = "Tab:";
        for (const std::string& name : matches) {
            if (listing.size() + name.size() + 1 > 180) {
                listing += " ...";
                break;
            }
            listing += " " + name;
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
        complete_path_buffer(candidate, local_hint);
        buffer = std::string(prefix) + lead + candidate;
        hint = local_hint;
        return;
    }
    hint = "Tab completes paths after :open, :saveas, :recipe load/save";
}
} // namespace

bool ui_prompt_save_path(std::string& path, const std::string& extension)
{
    if (hotkey_win == nullptr) {
        return false;
    }

    const std::string label_name = format_label_from_extension(extension);
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_MAGENTA) : A_NORMAL;

    std::string buffer;
    std::string completion_hint;
    curs_set(1);
    while (true) {
        werase(hotkey_win);
        if (colors_enabled) {
            wattron(hotkey_win, menu_attr);
        } else {
            wattron(hotkey_win, A_BOLD);
        }
        box(hotkey_win, 0, 0);
        const std::string title = " Save as " + label_name + " ";
        mvwprintw(hotkey_win, 0, 2, "%s", title.c_str());
        const int inner = std::max(0, getmaxx(hotkey_win) - 2);
        const std::string label = "Save as: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(hotkey_win, 1, 1, (label + shown).c_str(), inner);
        if (!completion_hint.empty()) {
            draw_line(hotkey_win, 2, completion_hint);
        }
        draw_line(hotkey_win, 3,
                  "Enter saves. Tab completes paths. Extension " + extension +
                      " is added if omitted.");
        draw_line(hotkey_win, 4,
                  "Relative paths save from this folder; absolute paths start with /.");
        draw_line(hotkey_win, 5,
                  "Selected format expects " + extension +
                      ". The folder must already exist.");
        draw_line(hotkey_win, 6,
                  "Existing files are overwritten. Esc cancels.");
        wattroff(hotkey_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(hotkey_win) - 2);
        wmove(hotkey_win, 1, std::max(1, col));
        wrefresh(hotkey_win);

        const int ch = getch();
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

bool ui_prompt_open_path(std::string& path, const std::string& error)
{
    if (hotkey_win == nullptr) {
        return false;
    }
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_GREEN) : A_NORMAL;
    std::string buffer;
    std::string completion_hint;
    std::string shown_error = error;
    curs_set(1);
    while (true) {
        werase(hotkey_win);
        if (colors_enabled) {
            wattron(hotkey_win, menu_attr);
        } else {
            wattron(hotkey_win, A_BOLD);
        }
        box(hotkey_win, 0, 0);
        mvwprintw(hotkey_win, 0, 2, " Open image ");
        const int inner = std::max(0, getmaxx(hotkey_win) - 2);
        const std::string label = "Open: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(hotkey_win, 1, 1, (label + shown).c_str(), inner);
        if (!shown_error.empty()) {
            draw_line(hotkey_win, 2, "Error: " + shown_error);
        } else if (!completion_hint.empty()) {
            draw_line(hotkey_win, 2, completion_hint);
        }
        draw_line(hotkey_win, 3,
                  "Enter opens. Tab completes paths. Esc quits.");
        draw_line(hotkey_win, 4,
                  "Relative paths use this folder; absolute paths start with /.");
        draw_line(hotkey_win, 5,
                  "PNG, JPEG, WebP, BMP, TIFF (any image OpenCV can read).");
        draw_line(hotkey_win, 6, "Type a path and press Enter.");
        wattroff(hotkey_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(hotkey_win) - 2);
        wmove(hotkey_win, 1, std::max(1, col));
        wrefresh(hotkey_win);

        const int ch = getch();
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            if (buffer.empty()) {
                shown_error = "No file name entered";
                continue;
            }
            break;
        }
        if (ch == 27) {
            curs_set(0);
            path.clear();
            return false;
        }
        if (ch == '\t') {
            complete_path_buffer(buffer, completion_hint);
            shown_error.clear();
        } else if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
            completion_hint.clear();
            shown_error.clear();
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            buffer.push_back((char)ch);
            completion_hint.clear();
            shown_error.clear();
        }
    }
    curs_set(0);
    path = buffer;
    return true;
}

bool ui_confirm_overwrite(const std::string& path)
{
    if (hotkey_win == nullptr) {
        return false;
    }
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_MAGENTA) : A_NORMAL;
    werase(hotkey_win);
    if (colors_enabled) {
        wattron(hotkey_win, menu_attr);
    } else {
        wattron(hotkey_win, A_BOLD);
    }
    box(hotkey_win, 0, 0);
    mvwprintw(hotkey_win, 0, 2, " Overwrite existing file? ");
    const int inner = std::max(0, getmaxx(hotkey_win) - 2);
    draw_line(hotkey_win, 1, "File already exists:");
    std::string shown = path;
    if ((int)shown.size() > inner) {
        const int keep = std::max(0, inner - 3);
        shown = "..." + shown.substr(shown.size() - (size_t)keep);
    }
    draw_line(hotkey_win, 2, shown);
    draw_line(hotkey_win, 4, "Press y to overwrite. Any other key cancels.");
    wattroff(hotkey_win, colors_enabled ? menu_attr : A_BOLD);
    wrefresh(hotkey_win);
    const int ch = getch();
    return ch == 'y' || ch == 'Y';
}

bool ui_prompt_command(std::string& command)
{
    if (hotkey_win == nullptr) {
        return false;
    }

    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_GREEN) : A_NORMAL;
    std::string buffer;
    std::string completion_hint;
    curs_set(1);
    while (true) {
        werase(hotkey_win);
        if (colors_enabled) {
            wattron(hotkey_win, menu_attr);
        } else {
            wattron(hotkey_win, A_BOLD);
        }
        box(hotkey_win, 0, 0);
        mvwprintw(hotkey_win, 0, 2, " Command ");
        const int inner = std::max(0, getmaxx(hotkey_win) - 2);
        const std::string label = ":";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(hotkey_win, 1, 1, (label + shown).c_str(), inner);
        if (!completion_hint.empty()) {
            draw_line(hotkey_win, 2, completion_hint);
        }
        draw_line(hotkey_win, 3,
                  ":save [png|jpg|webp|bmp|tiff] [quality]   :saveas <path>");
        draw_line(hotkey_win, 4,
                  ":open <path>   :reset   :recipe load/save <path>   :q");
        draw_line(hotkey_win, 5,
                  "Tab completes paths. Relative paths use this folder; absolute start with /.");
        draw_line(hotkey_win, 6, "Enter runs command. Esc cancels.");
        wattroff(hotkey_win, colors_enabled ? menu_attr : A_BOLD);
        const int col = std::min(1 + (int)label.size() + (int)shown.size(),
                                 getmaxx(hotkey_win) - 2);
        wmove(hotkey_win, 1, std::max(1, col));
        wrefresh(hotkey_win);

        const int ch = getch();
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            break;
        }
        if (ch == 27) {
            curs_set(0);
            command.clear();
            return false;
        }
        if (ch == '\t') {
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
    if (hotkey_win != nullptr) {
        delwin(hotkey_win);
        hotkey_win = nullptr;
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
