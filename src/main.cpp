#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <unistd.h>
#include <vector>

#include <opencv2/core.hpp>

#include "editor.hpp"
#include "recipe.hpp"
#include "renderer.hpp"
#include "theme.hpp"
#include "ui.hpp"

#ifndef DEADPIXEL_VERSION
#define DEADPIXEL_VERSION "dev"
#endif

namespace
{
constexpr int CELL_WIDTH = 8;
constexpr int CELL_HEIGHT = 16;

std::string trim_whitespace(const std::string& text);
std::string lowercase(std::string text);

struct CliOptions
{
    std::string image;
    std::string recipe_path;
    std::string out_path;
    std::string theme_name;
    int icons_override = -1; // -1 unset, 0 off, 1 on
    int quality = 85;
    bool force = false;
    bool help = false;
    bool version = false;
    bool list_filters = false;
    bool list_themes = false;
};

bool file_exists(const std::string& path)
{
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

std::string numbered_path(const std::string& path, int index)
{
    const size_t slash = path.find_last_of("/\\");
    const size_t dot = path.find_last_of('.');
    const size_t name_start =
        slash == std::string::npos ? 0 : slash + 1;
    const bool has_extension = dot != std::string::npos &&
                               dot > name_start && dot + 1 < path.size();
    const std::string stem =
        has_extension ? path.substr(0, dot) : path;
    const std::string extension =
        has_extension ? path.substr(dot) : std::string();
    return stem + std::to_string(index) + extension;
}

std::string next_available_path(const std::string& path)
{
    for (int index = 1; index < 100000; ++index) {
        const std::string candidate = numbered_path(path, index);
        if (!file_exists(candidate)) {
            return candidate;
        }
    }
    return numbered_path(path, 1);
}

bool parse_quality_text(const std::string& text, int& out)
{
    const std::string trimmed = trim_whitespace(text);
    if (trimmed.empty()) {
        return false;
    }
    int value = 0;
    const char* begin = trimmed.data();
    const char* end = begin + trimmed.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc() || result.ptr != end ||
        value < 1 || value > 100) {
        return false;
    }
    out = value;
    return true;
}

void print_usage(std::ostream& out)
{
    out << "Usage: deadpixel [<image>] [options]\n"
           "\n"
           "With no image, opens the editor with an image-path prompt.\n"
           "\n"
           "Options:\n"
           "  --recipe <path>   load a filter recipe on startup\n"
           "  --out <path>      headless: render image + recipe to <path> and exit\n"
           "  --quality <1-100> lossy save quality for JPEG/WebP (default 85)\n"
           "  --theme <name>    select a theme (saved for future runs)\n"
           "  --icons on|off    toggle Nerd Font icons (saved for future runs)\n"
           "  --list-themes     print available themes\n"
           "  --force           allow --out to overwrite an existing file\n"
           "  --list-filters    print filter categories and names\n"
           "  --version         print version and exit\n"
           "  --help            show this help\n";
}

void print_filters(std::ostream& out)
{
    for (int c = 0; c < filters::filter_category_count(); ++c) {
        const filters::FilterCategory& category = filters::filter_category(c);
        out << category.name << ":\n";
        for (int i = 0; i < category.count; ++i) {
            out << "  " << filters::kind_name(category.kinds[i]) << '\n';
        }
    }
}

bool parse_cli(int argc, char** argv, CliOptions& options,
               std::string& error)
{
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto require_value = [&](const std::string& name,
                                 std::string& target) -> bool {
            if (i + 1 >= argc) {
                error = "Missing value for " + name;
                return false;
            }
            target = argv[++i];
            return true;
        };
        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--version") {
            options.version = true;
        } else if (arg == "--force") {
            options.force = true;
        } else if (arg == "--list-filters") {
            options.list_filters = true;
        } else if (arg == "--list-themes") {
            options.list_themes = true;
        } else if (arg == "--theme") {
            if (!require_value(arg, options.theme_name)) {
                return false;
            }
        } else if (arg == "--icons") {
            std::string text;
            if (!require_value(arg, text)) {
                return false;
            }
            const std::string value = lowercase(trim_whitespace(text));
            if (value == "on") {
                options.icons_override = 1;
            } else if (value == "off") {
                options.icons_override = 0;
            } else {
                error = "--icons expects 'on' or 'off'";
                return false;
            }
        } else if (arg == "--recipe") {
            if (!require_value(arg, options.recipe_path)) {
                return false;
            }
        } else if (arg == "--out") {
            if (!require_value(arg, options.out_path)) {
                return false;
            }
        } else if (arg == "--quality") {
            std::string text;
            if (!require_value(arg, text)) {
                return false;
            }
            if (!parse_quality_text(text, options.quality)) {
                error = "--quality expects an integer from 1 to 100";
                return false;
            }
        } else if (!arg.empty() && arg[0] == '-' && arg != "-") {
            error = "Unknown option: " + arg;
            return false;
        } else if (options.image.empty()) {
            options.image = arg;
        } else {
            error = "Unexpected argument: " + arg;
            return false;
        }
    }
    return true;
}

std::string make_output_path(const std::string& source,
                             const std::string& extension)
{
    const size_t slash = source.find_last_of("/\\");
    const size_t dot = source.find_last_of('.');
    const size_t stem_end = (dot != std::string::npos &&
                             (slash == std::string::npos || dot > slash))
                                ? dot
                                : source.size();
    return source.substr(0, stem_end) + "_deadpixel" + extension;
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
    CliOptions options;
    std::string cli_error;
    if (!parse_cli(argc, argv, options, cli_error)) {
        std::cerr << cli_error << '\n';
        print_usage(std::cerr);
        return 1;
    }
    if (options.version) {
        std::cout << "deadpixel " << DEADPIXEL_VERSION << '\n';
        return 0;
    }
    if (options.help) {
        print_usage(std::cout);
        return 0;
    }
    if (options.list_filters) {
        print_filters(std::cout);
        return 0;
    }
    if (options.list_themes) {
        for (int i = 0; i < theme::count(); ++i) {
            const theme::Theme& t = theme::at(i);
            const char* kind =
                std::string(t.id) == "terminal"
                    ? "follows terminal"
                    : (t.light ? "light" : "dark");
            std::cout << t.id << "  (" << t.label << ", " << kind << ')'
                      << (i == theme::default_index() ? "  [default]" : "")
                      << '\n';
        }
        return 0;
    }
    const theme::Theme* cli_theme = nullptr;
    if (!options.theme_name.empty()) {
        cli_theme = theme::find(options.theme_name);
        if (cli_theme == nullptr) {
            std::cerr << "Unknown theme: " << options.theme_name
                      << " (use --list-themes)\n";
            return 1;
        }
    }

    filters::FilterStack cli_recipe;
    if (!options.recipe_path.empty()) {
        std::string recipe_error;
        if (!recipe::load_file(options.recipe_path, cli_recipe,
                               recipe_error)) {
            std::cerr << "Recipe error: " << recipe_error << '\n';
            return 1;
        }
    }

    const bool has_image = !options.image.empty();
    if (!has_image && (!options.out_path.empty() || !isatty(STDIN_FILENO) ||
                       !isatty(STDOUT_FILENO))) {
        std::cerr << "No image given\n";
        print_usage(std::cerr);
        return 1;
    }

    ImageRenderer renderer;
    std::string error;
    if (has_image && !renderer.load(options.image, error)) {
        std::cerr << error << '\n';
        return 1;
    }

    if (!options.out_path.empty()) {
        if (!options.force && file_exists(options.out_path)) {
            std::cerr << "Refusing to overwrite existing file: "
                      << options.out_path
                      << " (pass --force to overwrite)\n";
            return 1;
        }
        if (!renderer.save_image(options.out_path, transforms::Transform{},
                                 cli_recipe, options.quality)) {
            std::cerr << "Save failed: could not write " << options.out_path
                      << '\n';
            return 1;
        }
        std::cout << "Saved: " << options.out_path << '\n';
        return 0;
    }

    UiLayout layout;
    std::string theme_name = cli_theme != nullptr ? cli_theme->id
                                                  : theme::load_saved_theme();
    const theme::Theme* active_theme = theme::find(theme_name);
    if (active_theme == nullptr) {
        active_theme = &theme::at(theme::default_index());
    }
    if (!ui_init(&layout, active_theme->id)) {
        std::cerr << "Terminal too small (need at least 68 columns and 16 rows)\n";
        return 1;
    }
    if (cli_theme != nullptr) {
        theme::save_theme(cli_theme->id);
    }
    ui_set_default_quality(options.quality);
    const bool icons_enabled =
        options.icons_override >= 0 ? options.icons_override == 1
                                    : theme::load_saved_icons_enabled();
    ui_set_icons_enabled(icons_enabled);
    if (options.icons_override >= 0) {
        theme::save_icons_enabled(icons_enabled);
    }

    Editor editor;
    if (!cli_recipe.empty()) {
        editor.replace_stack(std::move(cli_recipe));
    }
    PictureInfo info;
    if (has_image) {
        info.filename = basename_of(renderer.source_path());
        info.width = renderer.width();
        info.height = renderer.height();
    }

    auto refresh_preview = [&]() {
        if (renderer.empty()) {
            ui_show_logo_preview();
            return;
        }
        const int preview_width = layout.preview_cols * CELL_WIDTH;
        const int preview_height = layout.preview_rows * CELL_HEIGHT;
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
    ui_set_redraw_callback([&]() { ui_redraw_side(editor); });
    ui_set_preview_refresh_callback(refresh_preview);

    if (!has_image) {
        draw_panels();
        refresh_preview();
        std::string open_error;
        while (true) {
            std::string path;
            if (!ui_prompt_open_path(path, open_error)) {
                ui_shutdown();
                return 0;
            }
            if (renderer.load(path, open_error)) {
                info.filename = basename_of(renderer.source_path());
                info.width = renderer.width();
                info.height = renderer.height();
                break;
            }
        }
    }

    // Returns false only when the user cancels the overwrite prompt. Choosing
    // "new" replaces target with the next available numbered path.
    auto resolve_target = [&](std::string& target) -> bool {
        if (!file_exists(target)) {
            return true;
        }
        const std::string new_path = next_available_path(target);
        draw_panels();
        const OverwriteChoice choice = ui_confirm_overwrite(target, new_path);
        if (choice == OverwriteChoice::Cancel) {
            return false;
        }
        if (choice == OverwriteChoice::NewFile) {
            target = new_path;
        }
        return true;
    };

    if (!options.recipe_path.empty()) {
        ui_set_status("Loaded recipe: " + options.recipe_path + " (" +
                      std::to_string(editor.size()) + " filters)");
    } else {
        ui_set_status("Stack empty - press a to add a filter");
    }
    draw_panels();
    refresh_preview();

    while (true) {
        const int key = ui_read_key();
        if (ui_is_resize_key(key)) {
            if (ui_resize(&layout)) {
                draw_panels();
                refresh_preview();
            } else if (!ui_wait_for_valid_terminal()) {
                break;
            } else {
                draw_panels();
                refresh_preview();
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
                std::string format_arg = args;
                std::string quality_arg;
                const size_t split = args.find_first_of(" \t");
                if (split != std::string::npos) {
                    format_arg = args.substr(0, split);
                    quality_arg = trim_whitespace(args.substr(split + 1));
                }
                std::string extension = ".png";
                if (!format_arg.empty()) {
                    extension = extension_from_format_name(format_arg);
                    if (extension.empty()) {
                        ui_set_status("Unknown format: " + format_arg);
                        draw_panels();
                        continue;
                    }
                }
                int quality = options.quality;
                if (!quality_arg.empty() &&
                    !parse_quality_text(quality_arg, quality)) {
                    ui_set_status("Quality must be an integer from 1 to 100");
                    draw_panels();
                    continue;
                }
                std::string output =
                    make_output_path(renderer.source_path(), extension);
                if (!resolve_target(output)) {
                    ui_set_status("Save cancelled - file exists: " + output);
                    draw_panels();
                    continue;
                }
                if (renderer.save_image(output, editor.transform(),
                                        editor.stack(), quality)) {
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
                std::string target =
                    normalize_save_path(args, expected, path_error);
                if (target.empty()) {
                    ui_set_status("Save failed: " + path_error);
                } else if (!resolve_target(target)) {
                    ui_set_status("Save cancelled - file exists: " + target);
                } else if (renderer.save_image(target, editor.transform(),
                                               editor.stack(),
                                               options.quality)) {
                    ui_set_status("Saved: " + target);
                } else {
                    ui_set_status("Save failed: could not write " + target +
                                  " (check folder permissions)");
                }
                draw_panels();
                continue;
            }
            if (name == "theme") {
                if (args.empty()) {
                    ui_set_status("Theme: " + ui_current_theme() +
                                  " (use :theme <name>)");
                    draw_panels();
                    continue;
                }
                std::string theme_error;
                if (!ui_set_theme(args, theme_error)) {
                    ui_set_status(theme_error + " (see --list-themes)");
                    draw_panels();
                    continue;
                }
                const std::string id = ui_current_theme();
                const theme::Theme* found = theme::find(id);
                theme::save_theme(id);
                ui_set_status("Theme: " +
                              std::string(found != nullptr ? found->label
                                                           : id.c_str()));
                draw_panels();
                refresh_preview();
                continue;
            }
            if (name == "icons") {
                const std::string value = lowercase(trim_whitespace(args));
                if (value.empty()) {
                    ui_set_status(std::string("Icons: ") +
                                  (ui_icons_enabled() ? "on" : "off") +
                                  " (use :icons on|off)");
                    draw_panels();
                    continue;
                }
                if (value != "on" && value != "off") {
                    ui_set_status("Usage: :icons on|off");
                    draw_panels();
                    continue;
                }
                const bool enable = value == "on";
                ui_set_icons_enabled(enable);
                theme::save_icons_enabled(enable);
                ui_set_status(std::string("Icons: ") +
                              (enable ? "on" : "off"));
                draw_panels();
                continue;
            }
            if (name == "recipe") {
                auto recipe_usage = [&]() {
                    ui_set_status("Usage: :recipe load <path> | :recipe save <path>");
                    draw_panels();
                };
                std::string subcommand = args;
                std::string path;
                const size_t split = args.find_first_of(" \t");
                if (split != std::string::npos) {
                    subcommand = args.substr(0, split);
                    path = trim_whitespace(args.substr(split + 1));
                } else if (!args.empty()) {
                    subcommand = args;
                    path.clear();
                }
                if (subcommand == "load") {
                    if (path.empty()) {
                        recipe_usage();
                        continue;
                    }
                    filters::FilterStack loaded;
                    std::string recipe_error;
                    std::string loaded_path = path;
                    bool loaded_ok =
                        recipe::load_file(loaded_path, loaded, recipe_error);
                    if (!loaded_ok &&
                        std::filesystem::path(path).extension().empty()) {
                        const std::string with_extension = path + ".recipe";
                        std::string retry_error;
                        if (recipe::load_file(with_extension, loaded,
                                              retry_error)) {
                            loaded_ok = true;
                            loaded_path = with_extension;
                        } else {
                            recipe_error = retry_error;
                        }
                    }
                    if (!loaded_ok) {
                        ui_set_status("Recipe load failed: " + recipe_error);
                    } else {
                        editor.replace_stack(std::move(loaded));
                        ui_set_status("Loaded recipe: " + loaded_path + " (" +
                                      std::to_string(editor.size()) +
                                      " filters)");
                        draw_panels();
                        refresh_preview();
                        continue;
                    }
                    draw_panels();
                    continue;
                }
                if (subcommand == "save") {
                    if (path.empty()) {
                        recipe_usage();
                        continue;
                    }
                    if (std::filesystem::path(path).extension().empty()) {
                        path += ".recipe";
                    }
                    if (!resolve_target(path)) {
                        ui_set_status("Recipe save cancelled - file exists: " +
                                      path);
                        draw_panels();
                        continue;
                    }
                    std::string recipe_error;
                    if (recipe::save_file(path, editor.stack(),
                                          recipe_error)) {
                        ui_set_status("Saved recipe: " + path);
                    } else {
                        ui_set_status("Recipe save failed: " + recipe_error);
                    }
                    draw_panels();
                    continue;
                }
                recipe_usage();
                continue;
            }
            ui_set_status("Unknown command: " + name);
            draw_panels();
            continue;
        }
        if (event == UiEvent::Save) {
            std::string output =
                make_output_path(renderer.source_path(), action.extension);
            if (!resolve_target(output)) {
                ui_set_status("Save cancelled - file exists: " + output);
                draw_panels();
                continue;
            }
            if (renderer.save_image(output, editor.transform(),
                                    editor.stack(), action.quality)) {
                ui_set_status("Saved: " + output);
            } else {
                ui_set_status("Save failed: could not write " + output);
            }
            draw_panels();
            continue;
        }
        if (event == UiEvent::SaveAs) {
            // Restore the normal panes before prompting so the filter list is
            // back to its normal color and only the prompt box is highlighted.
            draw_panels();
            std::string path;
            if (!ui_prompt_save_path(path, action.extension)) {
                ui_set_status("Save cancelled");
            } else {
                std::string path_error;
                std::string target =
                    normalize_save_path(path, action.extension, path_error);
                if (target.empty()) {
                    ui_set_status("Save failed: " + path_error);
                } else if (!resolve_target(target)) {
                    ui_set_status("Save cancelled - file exists: " + target);
                } else if (renderer.save_image(target, editor.transform(),
                                               editor.stack(),
                                               action.quality)) {
                    ui_set_status("Saved: " + target);
                } else {
                    ui_set_status("Save failed: could not write " + target +
                                  " (check folder permissions)");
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
