#include "ui.hpp"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ncurses.h>

#include "logo_art.hpp"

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
    ":save [fmt]        :saveas <path>",
    ":open <path>       :reset",
    ":q",
};

enum PalettePair
{
    PAIR_BLACK = 1,
    PAIR_BLUE,
    PAIR_WHITE,
    PAIR_YELLOW,
    PAIR_RED,
    PAIR_FILTER_BG,
    PAIR_FILTER_SEL,
    PAIR_SAVE_BG,
    PAIR_SAVE_SEL,
    PAIR_HELP_BG,
    PAIR_HELP_SEL,
    PAIR_COMMAND_BG,
    PAIR_COMMAND_SEL,
    PAIR_CROP_BG,
    PAIR_CROP_SEL,
};

struct SaveFormat
{
    const char* label;
    const char* extension;
};

constexpr SaveFormat SAVE_FORMATS[] = {
    {"PNG  (.png)", ".png"},
    {"JPEG (.jpg)", ".jpg"},
    {"WebP (.webp)", ".webp"},
    {"BMP  (.bmp)", ".bmp"},
    {"TIFF (.tiff)", ".tiff"},
};

enum class ModalMode
{
    None,
    AddFilter,
    SaveFormat,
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
            out += "f=100,a=T,q=2,c=" + std::to_string(columns) +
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

int logo_attributes(char marker)
{
    switch (marker) {
        case 'k':
            return colors_enabled ? COLOR_PAIR(PAIR_BLACK) : A_DIM;
        case 'd':
            return (colors_enabled ? COLOR_PAIR(PAIR_BLUE) : 0) | A_DIM;
        case 'm':
            return (colors_enabled ? COLOR_PAIR(PAIR_WHITE) : 0) | A_DIM;
        case 'l':
            return colors_enabled ? COLOR_PAIR(PAIR_WHITE) : A_NORMAL;
        case 'w':
            return (colors_enabled ? COLOR_PAIR(PAIR_WHITE) : 0) | A_BOLD;
        case 'c':
            return (colors_enabled ? COLOR_PAIR(PAIR_YELLOW) : 0) | A_BOLD;
        case 'r':
            return (colors_enabled ? COLOR_PAIR(PAIR_RED) : 0) | A_BOLD;
        default:
            return A_NORMAL;
    }
}

void draw_logo_row(int row, int left_col, const char* markup)
{
    attrset(A_NORMAL);
    move(row, left_col);
    std::string run;
    auto flush = [&run]() {
        if (!run.empty()) {
            waddnstr(stdscr, run.data(), static_cast<int>(run.size()));
            run.clear();
        }
    };
    for (const char* p = markup; *p != '\0';) {
        if (p[0] == '{' && p[1] != '\0' && p[2] == '}') {
            flush();
            attrset(logo_attributes(p[1]));
            p += 3;
        } else {
            run.push_back(*p++);
        }
    }
    flush();
    attrset(A_NORMAL);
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
        case ModalMode::Help:
            return (int)(sizeof(HELP_LINES) / sizeof(HELP_LINES[0]));
        case ModalMode::Crop:
        case ModalMode::None:
            break;
    }
    return 0;
}

int modal_bg_pair_id()
{
    switch (modal_mode) {
        case ModalMode::AddFilter: return PAIR_FILTER_BG;
        case ModalMode::SaveFormat: return PAIR_SAVE_BG;
        case ModalMode::Help: return PAIR_HELP_BG;
        case ModalMode::Crop: return PAIR_CROP_BG;
        case ModalMode::None: break;
    }
    return PAIR_FILTER_BG;
}

int modal_sel_pair_id()
{
    switch (modal_mode) {
        case ModalMode::AddFilter: return PAIR_FILTER_SEL;
        case ModalMode::SaveFormat: return PAIR_SAVE_SEL;
        case ModalMode::Help: return PAIR_HELP_SEL;
        case ModalMode::Crop: return PAIR_CROP_SEL;
        case ModalMode::None: break;
    }
    return PAIR_FILTER_SEL;
}

int modal_background_attr()
{
    return colors_enabled ? COLOR_PAIR(modal_bg_pair_id()) : A_NORMAL;
}

void mark_selected_row(WINDOW* win, int row, int inner)
{
    if (colors_enabled) {
        mvwchgat(win, row, 1, inner, A_BOLD, modal_sel_pair_id(), nullptr);
    } else {
        mvwchgat(win, row, 1, inner, A_REVERSE, 0, nullptr);
    }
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
    const int modal_attr = modal_background_attr();
    if (modal && colors_enabled) {
        wattron(side_win, modal_attr);
    }
    box(side_win, 0, 0);
    mvwprintw(side_win, 0, 2, " LomoLabs DeadPixel ");
    if (modal && colors_enabled) {
        wattroff(side_win, modal_attr);
    }

    const int inner = getmaxx(side_win) - 2;
    const int modal_visible = std::max(1, getmaxy(side_win) - 3);
    const int visible = std::max(1, getmaxy(side_win) - 4);

    if (modal_mode == ModalMode::Crop) {
        const transforms::Transform& t = editor.transform();
        if (colors_enabled) {
            wattron(side_win, modal_attr);
        } else {
            wattron(side_win, A_BOLD);
        }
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
        wattroff(side_win, colors_enabled ? modal_attr : A_BOLD);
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
        if (colors_enabled) {
            wattron(side_win, modal_attr);
        } else {
            wattron(side_win, A_BOLD);
        }
        mvwprintw(side_win, 1, 1, "%s", heading.c_str());
        wattroff(side_win, colors_enabled ? modal_attr : A_BOLD);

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
            if (colors_enabled) {
                wattron(side_win, modal_attr);
            } else if (selected) {
                wattron(side_win, A_REVERSE);
            }
            mvwaddnstr(side_win, 2 + row, 1, padded.c_str(), inner);
            if (colors_enabled) {
                wattroff(side_win, modal_attr);
            } else if (selected) {
                wattroff(side_win, A_REVERSE);
            }
            if (selected && modal_mode != ModalMode::Help) {
                mark_selected_row(side_win, 2 + row, inner);
            }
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
                wattron(side_win, A_REVERSE);
            }
            mvwaddnstr(side_win, 2 + row, 1, text.c_str(), inner);
            if (selected) {
                wattroff(side_win, A_REVERSE);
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

    if (modal_mode != ModalMode::None) {
        const int theme = colors_enabled
            ? COLOR_PAIR(modal_bg_pair_id())
            : A_BOLD;
        wattron(hotkey_win, theme);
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
        } else if (modal_mode == ModalMode::Crop) {
            draw_line(hotkey_win, 6,
                      "Crop: h/j/k/l move  H/L/K/J size  p aspect  r rot  f/F flip  [ ] str  Enter/Esc");
        } else {
            draw_line(hotkey_win, 6,
                      "Help: j/k scroll  Esc close");
        }
        wattroff(hotkey_win, theme);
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
        init_pair(PAIR_BLACK, COLOR_BLACK, bg);
        init_pair(PAIR_BLUE, COLOR_BLUE, bg);
        init_pair(PAIR_WHITE, COLOR_WHITE, bg);
        init_pair(PAIR_YELLOW, COLOR_YELLOW, bg);
        init_pair(PAIR_RED, COLOR_RED, bg);
        init_pair(PAIR_FILTER_BG, COLOR_BLACK, COLOR_CYAN);
        init_pair(PAIR_FILTER_SEL, COLOR_BLACK, COLOR_YELLOW);
        init_pair(PAIR_SAVE_BG, COLOR_BLACK, COLOR_MAGENTA);
        init_pair(PAIR_SAVE_SEL, COLOR_BLACK, COLOR_YELLOW);
        init_pair(PAIR_HELP_BG, COLOR_WHITE, COLOR_BLUE);
        init_pair(PAIR_HELP_SEL, COLOR_BLACK, COLOR_YELLOW);
        init_pair(PAIR_COMMAND_BG, COLOR_BLACK, COLOR_GREEN);
        init_pair(PAIR_COMMAND_SEL, COLOR_BLACK, COLOR_YELLOW);
        init_pair(PAIR_CROP_BG, COLOR_WHITE, COLOR_RED);
        init_pair(PAIR_CROP_SEL, COLOR_BLACK, COLOR_YELLOW);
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
    static const char* compact_art[] = {
        "    .-------.",
        "   /  x   x  \\",
        "  |     ^     |",
        "   \\  '---'  /",
        "    '-------'",
    };
    constexpr int compact_rows = 5;

    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    erase();

    const char* title = "LomoLabs DeadPixel";
    const char* hint = "press any key to continue";
    const int full_total = logo_art::row_count + 3;
    int hint_row = 0;

    if (rows >= full_total) {
        const int top = (rows - full_total) / 2;
        const int left = std::max(0, (cols - logo_art::width) / 2);
        for (int i = 0; i < logo_art::row_count; i++) {
            draw_logo_row(top + i, left, logo_art::rows[i]);
        }
        attron(A_BOLD);
        mvaddstr(top + logo_art::row_count + 1,
                 std::max(0, (cols - (int)std::strlen(title)) / 2), title);
        attroff(A_BOLD);
        hint_row = top + logo_art::row_count + 2;
    } else {
        const int total = compact_rows + 3;
        const int top = std::max(0, (rows - total) / 2);
        attron(A_BOLD);
        for (int i = 0; i < compact_rows && top + i < rows; i++) {
            const int col =
                std::max(0, (cols - (int)std::strlen(compact_art[i])) / 2);
            mvaddstr(top + i, col, compact_art[i]);
        }
        attroff(A_BOLD);
        if (top + compact_rows + 1 < rows) {
            mvaddstr(top + compact_rows + 1,
                     std::max(0, (cols - (int)std::strlen(title)) / 2), title);
        }
        hint_row = top + compact_rows + 2;
    }

    if (hint_row < rows) {
        mvaddstr(hint_row,
                 std::max(0, (cols - (int)std::strlen(hint)) / 2), hint);
    }
    refresh();
    getch();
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

void ui_show_preview(const std::vector<unsigned char>& png_bytes,
                     int display_cols, int display_rows)
{
    if (preview_win == nullptr) {
        return;
    }

    werase(preview_win);
    box(preview_win, 0, 0);
    if (preview_bypassed_display) {
        mvwprintw(preview_win, 0, 2, " Preview [ORIGINAL] ");
    } else if (modal_mode == ModalMode::Crop) {
        mvwprintw(preview_win, 0, 2, " Preview [CROP] ");
    } else {
        mvwprintw(preview_win, 0, 2, " Preview ");
    }
    wrefresh(preview_win);

    if (png_bytes.empty() || preview_inner_rows <= 0 || preview_inner_cols <= 0) {
        return;
    }

    display_cols = std::clamp(display_cols, 1, preview_inner_cols);
    display_rows = std::clamp(display_rows, 1, preview_inner_rows);
    const int offset_col =
        preview_inner_col + (preview_inner_cols - display_cols) / 2;
    const int offset_row =
        preview_inner_row + (preview_inner_rows - display_rows) / 2;

    const std::string b64 = base64_encode(png_bytes);
    std::string out;
    // Delete previous placements, then center the image inside the preview
    // pane using the Kitty graphics protocol.
    out += "\033_Ga=d,d=A\033\\";
    out += "\033[" + std::to_string(offset_row + 1) + ";" +
           std::to_string(offset_col + 1) + "H";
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

bool ui_prompt_save_path(std::string& path, const std::string& extension)
{
    if (hotkey_win == nullptr) {
        return false;
    }

    const std::string label_name = format_label_from_extension(extension);
    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_SAVE_BG) : A_NORMAL;

    std::string buffer;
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
        draw_line(hotkey_win, 3,
                  "Enter saves. If you omit the extension, " + extension +
                      " is added.");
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
        if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            buffer.push_back((char)ch);
        }
    }
    curs_set(0);
    if (buffer.empty()) {
        return false;
    }
    path = buffer;
    return true;
}

bool ui_prompt_command(std::string& command)
{
    if (hotkey_win == nullptr) {
        return false;
    }

    const int menu_attr =
        colors_enabled ? COLOR_PAIR(PAIR_COMMAND_BG) : A_NORMAL;
    std::string buffer;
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
        draw_line(hotkey_win, 3,
                  ":save [png|jpg|webp|bmp|tiff]   :saveas <path>");
        draw_line(hotkey_win, 4,
                  ":open <path>   :reset   :q");
        draw_line(hotkey_win, 5,
                  "Relative paths use this folder; absolute paths start with /.");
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
        if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!buffer.empty()) {
                buffer.pop_back();
            }
        } else if (ch >= 32 && ch <= 126 && buffer.size() < 240) {
            buffer.push_back((char)ch);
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

    if (modal_mode != ModalMode::None) {
        const int count = modal_item_count();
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
                const std::string extension =
                    SAVE_FORMATS[modal_index].extension;
                const bool save_as = modal_save_as;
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
            return UiEvent::Redraw;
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
            return UiEvent::Redraw;
        case 'S':
            modal_mode = ModalMode::SaveFormat;
            modal_index = 0;
            modal_scroll = 0;
            modal_save_as = true;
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
