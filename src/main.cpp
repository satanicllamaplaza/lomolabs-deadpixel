#include <algorithm>
#include <cctype>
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

std::string make_output_path(const std::string& source)
{
    const size_t slash = source.find_last_of("/\\");
    const size_t dot = source.find_last_of('.');
    const size_t stem_end = (dot != std::string::npos &&
                             (slash == std::string::npos || dot > slash))
                                ? dot
                                : source.size();
    return source.substr(0, stem_end) + "_dead_pixel.png";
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

// Validates a Save-as path and returns the normalized path (adding .png when
// no extension was given). On failure returns an empty string and sets error.
std::string normalize_save_path(const std::string& raw, std::string& error)
{
    std::string path = trim_whitespace(raw);
    if (path.empty()) {
        error = "No file name entered";
        return {};
    }
    if (path.back() == '/' || path.back() == '\\') {
        error = "That is a folder; add a file name (for example edited.png)";
        return {};
    }

    std::filesystem::path fs_path(path);
    std::string extension = fs_path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    if (extension.empty()) {
        path += ".png";
        fs_path = std::filesystem::path(path);
    } else if (extension != ".png") {
        error = "Save as writes PNG only; use a .png extension (got '" +
                extension + "')";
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
        std::cerr << "Terminal too small (need at least 64 columns and 14 rows)\n";
        return 1;
    }

    ui_show_splash();

    Editor editor;
    PictureInfo info;
    info.filename = basename_of(renderer.source_path());
    info.width = renderer.width();
    info.height = renderer.height();

    const int preview_width = layout.preview_cols * CELL_WIDTH;
    const int preview_height = layout.preview_rows * CELL_HEIGHT;

    auto refresh_preview = [&]() {
        const cv::Mat preview =
            renderer.render(editor.stack(), preview_width, preview_height);
        std::vector<unsigned char> png;
        if (!preview.empty() && ImageRenderer::encode_png(preview, png)) {
            ui_show_preview(png);
        }
    };

    auto draw_panels = [&]() { ui_draw_panes(editor, info); };

    ui_set_status("Stack empty - press a to add a filter");
    draw_panels();
    refresh_preview();

    while (true) {
        const int key = ui_read_key();
        const UiEvent event = ui_handle_key(key, editor);

        if (event == UiEvent::Quit) {
            break;
        }
        if (event == UiEvent::Save) {
            const std::string output = make_output_path(renderer.source_path());
            if (renderer.save_png(output, editor.stack())) {
                ui_set_status("Saved: " + output);
            } else {
                ui_set_status("Save failed: " + output);
            }
            draw_panels();
            continue;
        }
        if (event == UiEvent::SaveAs) {
            std::string path;
            if (!ui_prompt_save_path(path)) {
                ui_set_status("Save cancelled");
            } else {
                std::string path_error;
                const std::string normalized =
                    normalize_save_path(path, path_error);
                if (normalized.empty()) {
                    ui_set_status("Save failed: " + path_error);
                } else if (renderer.save_png(normalized, editor.stack())) {
                    ui_set_status("Saved: " + normalized);
                } else {
                    ui_set_status("Save failed: could not write PNG to " +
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
