#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#include <opencv2/core.hpp>

#include "editor.hpp"
#include "renderer.hpp"
#include "ui.hpp"

namespace
{
constexpr int CELL_WIDTH = 8;
constexpr int CELL_HEIGHT = 16;

std::string make_output_path(const std::string& source,
                             const std::string& extension)
{
    const size_t slash = source.find_last_of("/\\");
    const size_t dot = source.find_last_of('.');
    const size_t stem_end = (dot != std::string::npos &&
                             (slash == std::string::npos || dot > slash))
                                ? dot
                                : source.size();
    return source.substr(0, stem_end) + "_dead_pixel" + extension;
}

std::string basename_of(const std::string& path)
{
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string trim_whitespace(const std::string& text)
{
    const size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

bool extension_matches(const std::string& extension,
                       const std::string& expected)
{
    if (extension == expected) {
        return true;
    }
    if (expected == ".jpg") {
        return extension == ".jpeg";
    }
    if (expected == ".tiff") {
        return extension == ".tif";
    }
    return false;
}

std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

std::string extension_from_format_name(const std::string& raw)
{
    std::string name = lowercase(trim_whitespace(raw));
    if (!name.empty() && name[0] == '.') {
        name.erase(0, 1);
    }
    if (name == "png") {
        return ".png";
    }
    if (name == "jpg" || name == "jpeg") {
        return ".jpg";
    }
    if (name == "webp") {
        return ".webp";
    }
    if (name == "bmp") {
        return ".bmp";
    }
    if (name == "tiff" || name == "tif") {
        return ".tiff";
    }
    return {};
}

std::string expected_extension_for_path(const std::string& path)
{
    return extension_from_format_name(
        std::filesystem::path(path).extension().string());
}

// Validates a Save-as path against the chosen save format and returns the
// normalized path (adding the format extension when none was given). On
// failure returns an empty string and sets error.
std::string normalize_save_path(const std::string& raw,
                                const std::string& expected_extension,
                                std::string& error)
{
    std::string path = trim_whitespace(raw);
    if (path.empty()) {
        error = "No file name entered";
        return {};
    }
    if (path.back() == '/' || path.back() == '\\') {
        error = "That is a folder; add a file name (for example edited" +
                expected_extension + ")";
        return {};
    }

    std::filesystem::path fs_path(path);
    std::string extension = fs_path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    if (extension.empty()) {
        path += expected_extension;
        fs_path = std::filesystem::path(path);
    } else if (!extension_matches(extension, expected_extension)) {
        error = "Selected format expects " + expected_extension +
                " (got '" + extension + "')";
        return {};
    }

    const std::filesystem::path parent =
        fs_path.has_parent_path() ? fs_path.parent_path()
                                  : std::filesystem::path(".");
    std::error_code ec;
    if (!std::filesystem::exists(parent, ec) ||
        !std::filesystem::is_directory(parent, ec)) {
        error = "Folder does not exist: " + parent.string();
        return {};
    }
    return path;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "Usage: dead_pixel <image>\n";
        return 1;
    }

    ImageRenderer renderer;
    std::string error;
    if (!renderer.load(argv[1], error)) {
        std::cerr << error << '\n';
        return 1;
    }

    UiLayout layout;
    if (!ui_init(&layout)) {
        std::cerr << "Terminal too small (need at least 66 columns and 14 rows)\n";
        return 1;
    }

    ui_show_splash();

    Editor editor;
    PictureInfo info;
    info.filename = basename_of(renderer.source_path());
    info.width = renderer.width();
    info.height = renderer.height();

    int preview_width = layout.preview_cols * CELL_WIDTH;
    int preview_height = layout.preview_rows * CELL_HEIGHT;

    auto refresh_preview = [&]() {
        static const transforms::Transform identity_transform;
        static const filters::FilterStack empty_stack;
        const cv::Mat preview =
            editor.bypass_preview()
                ? renderer.render(identity_transform, empty_stack,
                                  preview_width, preview_height)
                : renderer.render(editor.transform(), editor.stack(),
                                  preview_width, preview_height);
        std::vector<unsigned char> png;
        if (!preview.empty() && ImageRenderer::encode_png(preview, png)) {
            // Keep terminal cells square relative to the image pixel aspect
            // so Kitty does not stretch the preview to fill the pane.
            const double cell_aspect =
                (double)preview.cols / preview.rows * CELL_HEIGHT / CELL_WIDTH;
            int display_cols = layout.preview_cols;
            int display_rows = layout.preview_rows;
            if (cell_aspect >= (double)layout.preview_cols /
                                   layout.preview_rows) {
                display_cols = layout.preview_cols;
                display_rows = std::max(
                    1, (int)std::lround(display_cols / cell_aspect));
            } else {
                display_rows = layout.preview_rows;
                display_cols = std::max(
                    1, (int)std::lround(display_rows * cell_aspect));
            }
            ui_show_preview(png, display_cols, display_rows);
        }
    };

    auto draw_panels = [&]() { ui_draw_panes(editor, info); };

    ui_set_status("Stack empty - press a to add a filter");
    draw_panels();
    refresh_preview();

    while (true) {
        const int key = ui_read_key();
        if (ui_is_resize_key(key)) {
            if (ui_resize(&layout)) {
                preview_width = layout.preview_cols * CELL_WIDTH;
                preview_height = layout.preview_rows * CELL_HEIGHT;
                draw_panels();
                refresh_preview();
            } else {
                ui_set_status(
                    "Terminal too small (need at least 66 columns and 14 rows)");
                draw_panels();
            }
            continue;
        }
        const UiAction action = ui_handle_key(key, editor, info);
        const UiEvent event = action.event;

        if (event == UiEvent::Quit) {
            break;
        }
        if (event == UiEvent::Command) {
            std::string command;
            if (!ui_prompt_command(command)) {
                ui_set_status("Command cancelled");
                draw_panels();
                continue;
            }
            command = trim_whitespace(command);
            if (!command.empty() && command[0] == ':') {
                command = trim_whitespace(command.substr(1));
            }
            std::string name = command;
            std::string args;
            const size_t split = command.find_first_of(" \t");
            if (split != std::string::npos) {
                name = command.substr(0, split);
                args = trim_whitespace(command.substr(split + 1));
            }

            if (name == "q" || name == "quit") {
                break;
            }
            if (name == "reset") {
                if (editor.clear_stack()) {
                    ui_set_status("Stack reset");
                    draw_panels();
                    refresh_preview();
                } else {
                    ui_set_status("Stack already empty");
                    draw_panels();
                }
                continue;
            }
            if (name == "open") {
                if (args.empty()) {
                    ui_set_status("Usage: :open <path>");
                    draw_panels();
                    continue;
                }
                std::string open_error;
                if (renderer.load(args, open_error)) {
                    info.filename = basename_of(renderer.source_path());
                    info.width = renderer.width();
                    info.height = renderer.height();
                    editor.update_transform(transforms::Transform{});
                    ui_set_status("Opened: " + renderer.source_path());
                    draw_panels();
                    refresh_preview();
                } else {
                    ui_set_status("Open failed: " + open_error);
                    draw_panels();
                }
                continue;
            }
            if (name == "save") {
                std::string extension = ".png";
                if (!args.empty()) {
                    extension = extension_from_format_name(args);
                    if (extension.empty()) {
                        ui_set_status("Unknown format: " + args);
                        draw_panels();
                        continue;
                    }
                }
                const std::string output =
                    make_output_path(renderer.source_path(), extension);
                if (renderer.save_image(output, editor.transform(),
                                        editor.stack())) {
                    ui_set_status("Saved: " + output);
                } else {
                    ui_set_status("Save failed: could not write " + output);
                }
                draw_panels();
                continue;
            }
            if (name == "saveas") {
                if (args.empty()) {
                    ui_set_status("Usage: :saveas <path>");
                    draw_panels();
                    continue;
                }
                std::string expected = expected_extension_for_path(args);
                if (expected.empty()) {
                    expected = ".png";
                    args += expected;
                }
                std::string path_error;
                const std::string normalized =
                    normalize_save_path(args, expected, path_error);
                if (normalized.empty()) {
                    ui_set_status("Save failed: " + path_error);
                } else if (renderer.save_image(normalized,
                                               editor.transform(),
                                               editor.stack())) {
                    ui_set_status("Saved: " + normalized);
                } else {
                    ui_set_status("Save failed: could not write " +
                                  normalized + " (check folder permissions)");
                }
                draw_panels();
                continue;
            }
            ui_set_status("Unknown command: " + name);
            draw_panels();
            continue;
        }
        if (event == UiEvent::Save) {
            const std::string output =
                make_output_path(renderer.source_path(), action.extension);
            if (renderer.save_image(output, editor.transform(),
                                    editor.stack())) {
                ui_set_status("Saved: " + output);
            } else {
                ui_set_status("Save failed: could not write " + output);
            }
            draw_panels();
            continue;
        }
        if (event == UiEvent::SaveAs) {
            std::string path;
            if (!ui_prompt_save_path(path, action.extension)) {
                ui_set_status("Save cancelled");
            } else {
                std::string path_error;
                const std::string normalized =
                    normalize_save_path(path, action.extension, path_error);
                if (normalized.empty()) {
                    ui_set_status("Save failed: " + path_error);
                } else if (renderer.save_image(normalized,
                                               editor.transform(),
                                               editor.stack())) {
                    ui_set_status("Saved: " + normalized);
                } else {
                    ui_set_status("Save failed: could not write " +
                                  normalized + " (check folder permissions)");
                }
            }
            draw_panels();
            continue;
        }

        if (event == UiEvent::Changed) {
            draw_panels();
            refresh_preview();
        } else if (event == UiEvent::Redraw) {
            draw_panels();
        }
    }

    ui_shutdown();
    return 0;
}
