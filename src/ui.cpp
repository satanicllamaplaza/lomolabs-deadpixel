#include "ui.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ncurses.h>

namespace
{
constexpr int LEFT_WIDTH = 34;
constexpr int HOTKEY_HEIGHT = 9;
constexpr int MIN_COLS = LEFT_WIDTH + 30;
constexpr int MIN_ROWS = HOTKEY_HEIGHT + 5;
constexpr int BAR_WIDTH = 10;
constexpr int KEY_CTRL_R = 18;

WINDOW* side_win = nullptr;
WINDOW* preview_win = nullptr;
WINDOW* hotkey_win = nullptr;

int preview_inner_row = 1;
int preview_inner_col = LEFT_WIDTH + 1;
int preview_inner_rows = 0;
int preview_inner_cols = 0;
int side_scroll = 0;
bool add_picker_active = false;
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

std::string filter_line(int index, const filters::Filter& filter, bool selected)
{
    const int value = filters::filter_value(filter);
    const int maximum = filters::filter_max(filter);
    const int filled = maximum > 0
        ? (int)((double)value / maximum * BAR_WIDTH + 0.5)
        : 0;
    std::string bar((size_t)std::clamp(filled, 0, BAR_WIDTH), '#');
    bar.append((size_t)std::max(0, BAR_WIDTH - (int)bar.size()), '-');

    char line[80];
    std::snprintf(line, sizeof(line), "%c%2d %-10s [%s] %3d%%",
                  selected ? '>' : ' ', index + 1,
                  filters::filter_name(filter), bar.c_str(), value);
    return line;
}

void draw_side_pane(const Editor& editor)
{
    if (side_win == nullptr) {
        return;
    }

    werase(side_win);
    box(side_win, 0, 0);
    mvwprintw(side_win, 0, 2, " LomoLabs DeadPixel ");
    mvwprintw(side_win, 1, 1, " Filter stack (%d)", editor.size());

    const int inner = getmaxx(side_win) - 2;
    const int visible = std::max(1, getmaxy(side_win) - 3);

    if (editor.empty()) {
        draw_line(side_win, 2, "  (empty)");
        draw_line(side_win, 3, "  press a to add a filter");
    } else {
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
            std::string text = filter_line(index, stack[(size_t)index], selected);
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

    wrefresh(side_win);
}

void draw_bottom_bar(const Editor& editor, const PictureInfo& info)
{
    if (hotkey_win == nullptr) {
        return;
    }

    werase(hotkey_win);
    box(hotkey_win, 0, 0);
    mvwprintw(hotkey_win, 0, 2, " Controls ");

    draw_line(hotkey_win, 1,
              "File: " + info.filename + "  " + std::to_string(info.width) +
                  "x" + std::to_string(info.height));

    if (const filters::Filter* selected = editor.selected_filter()) {
        char line[128];
        std::snprintf(line, sizeof(line), "Selected %d/%d: %s %d%%",
                      editor.selected() + 1, editor.size(),
                      filters::filter_name(*selected),
                      filters::filter_value(*selected));
        draw_line(hotkey_win, 2, line);
    } else {
        draw_line(hotkey_win, 2, "Selected: (none)");
    }

    draw_line(hotkey_win, 3,
              "j/k select  h/l adjust  a add  d delete  y yank  p/P paste  J/K move");
    draw_line(hotkey_win, 4,
              "u undo  C-r redo  s save  S save as  q quit");

    if (add_picker_active) {
        draw_line(hotkey_win, 6,
                  "Add filter: [r] red gain  [g] green gain  [b] blue gain  "
                  "[s] grayscale  [n] noise  [Esc] cancel");
    } else if (!status_text.empty()) {
        draw_line(hotkey_win, 6, status_text);
    }

    wrefresh(hotkey_win);
}
} // namespace

bool ui_init(UiLayout* layout)
{
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);

    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    layout->term_rows = rows;
    layout->term_cols = cols;

    if (cols < MIN_COLS || rows < MIN_ROWS) {
        endwin();
        return false;
    }

    side_win = newwin(rows, LEFT_WIDTH, 0, 0);
    const int right_width = cols - LEFT_WIDTH;
    const int preview_height = rows - HOTKEY_HEIGHT;
    preview_win = newwin(preview_height, right_width, 0, LEFT_WIDTH);
    hotkey_win = newwin(HOTKEY_HEIGHT, right_width, preview_height, LEFT_WIDTH);

    if (side_win == nullptr || preview_win == nullptr || hotkey_win == nullptr) {
        endwin();
        return false;
    }

    preview_inner_rows = preview_height - 2;
    preview_inner_cols = right_width - 2;
    preview_inner_row = 1;
    preview_inner_col = LEFT_WIDTH + 1;
    layout->preview_rows = preview_inner_rows;
    layout->preview_cols = preview_inner_cols;
    add_picker_active = false;
    side_scroll = 0;
    status_text.clear();
    return true;
}

void ui_show_splash()
{
    static const char* art[] = {
        "    .-------.",
        "   /  x   x  \\",
        "  |     ^     |",
        "   \\  '---'  /",
        "    '-------'",
    };
    constexpr int art_rows = 5;
    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    erase();

    const int total = art_rows + 4;
    const int top = std::max(0, (rows - total) / 2);
    for (int i = 0; i < art_rows; i++) {
        const int len = (int)std::strlen(art[i]);
        const int col = std::max(0, (cols - len) / 2);
        if (top + i < rows) {
            mvaddstr(top + i, col, art[i]);
        }
    }
    const char* title = "LomoLabs DeadPixel";
    const int title_col = std::max(0, (cols - (int)std::strlen(title)) / 2);
    if (top + art_rows + 1 < rows) {
        attron(A_BOLD);
        mvaddstr(top + art_rows + 1, title_col, title);
        attroff(A_BOLD);
    }
    const char* hint = "press any key to continue";
    const int hint_col = std::max(0, (cols - (int)std::strlen(hint)) / 2);
    if (top + art_rows + 3 < rows) {
        mvaddstr(top + art_rows + 3, hint_col, hint);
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

void ui_show_preview(const std::vector<unsigned char>& png_bytes)
{
    if (preview_win == nullptr) {
        return;
    }

    werase(preview_win);
    box(preview_win, 0, 0);
    mvwprintw(preview_win, 0, 2, " Preview ");
    wrefresh(preview_win);

    if (png_bytes.empty() || preview_inner_rows <= 0 || preview_inner_cols <= 0) {
        return;
    }

    const std::string b64 = base64_encode(png_bytes);
    std::string out;
    // Delete previous placements, then place a new image at the preview
    // pane's inner top-left cell using the Kitty graphics protocol.
    out += "\033_Ga=d,d=A\033\\";
    out += "\033[" + std::to_string(preview_inner_row + 1) + ";" +
           std::to_string(preview_inner_col + 1) + "H";
    append_kitty_image(out, b64, preview_inner_cols, preview_inner_rows);

    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fflush(stdout);
}

int ui_read_key()
{
    return getch();
}

bool ui_prompt_save_path(std::string& path)
{
    if (hotkey_win == nullptr) {
        return false;
    }

    std::string buffer;
    curs_set(1);
    while (true) {
        werase(hotkey_win);
        box(hotkey_win, 0, 0);
        mvwprintw(hotkey_win, 0, 2, " Save as PNG ");
        const int inner = std::max(0, getmaxx(hotkey_win) - 2);
        const std::string label = "Save as: ";
        const int avail = std::max(0, inner - (int)label.size());
        std::string shown = buffer;
        if ((int)shown.size() > avail) {
            shown = shown.substr(shown.size() - (size_t)avail);
        }
        mvwaddnstr(hotkey_win, 1, 1, (label + shown).c_str(), inner);
        draw_line(hotkey_win, 3,
                  "Enter saves. If you omit the extension, .png is added.");
        draw_line(hotkey_win, 4,
                  "Relative paths save from this folder; absolute paths start with /.");
        draw_line(hotkey_win, 5,
                  "Only .png output is supported. The folder must already exist.");
        draw_line(hotkey_win, 6,
                  "Existing files are overwritten. Esc cancels.");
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

UiEvent ui_handle_key(int key, Editor& editor)
{
    if (add_picker_active) {
        filters::FilterKind kind;
        switch (key) {
            case 'r': kind = filters::FilterKind::RedGain; break;
            case 'g': kind = filters::FilterKind::GreenGain; break;
            case 'b': kind = filters::FilterKind::BlueGain; break;
            case 's': kind = filters::FilterKind::Grayscale; break;
            case 'n': kind = filters::FilterKind::Noise; break;
            case 27:
                add_picker_active = false;
                ui_set_status("Add cancelled");
                return UiEvent::Redraw;
            default:
                return UiEvent::None;
        }
        add_picker_active = false;
        editor.add_filter(kind);
        ui_set_status(std::string("Added ") + filters::kind_name(kind));
        return UiEvent::Changed;
    }

    switch (key) {
        case 'q':
            return UiEvent::Quit;
        case 's':
            return UiEvent::Save;
        case 'S':
            return UiEvent::SaveAs;
        case 'a':
            add_picker_active = true;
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
            if (editor.adjust_selected(-1)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'l':
        case KEY_RIGHT:
            if (editor.adjust_selected(1)) {
                return UiEvent::Changed;
            }
            ui_set_status("Stack empty - press a to add a filter");
            return UiEvent::Redraw;
        case 'd':
            if (editor.delete_selected()) {
                const auto& item = editor.clipboard();
                ui_set_status(std::string("Deleted and yanked ") +
                              (item.has_value()
                                   ? filters::filter_name(*item)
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
                              filters::filter_name(*editor.clipboard()));
                return UiEvent::Changed;
            }
            ui_set_status("Register empty");
            return UiEvent::Redraw;
        case 'P':
            if (editor.paste_before()) {
                ui_set_status(std::string("Pasted ") +
                              filters::filter_name(*editor.clipboard()));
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
