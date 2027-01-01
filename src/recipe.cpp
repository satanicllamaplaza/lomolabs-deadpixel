#include "recipe.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace recipe
{
namespace
{
constexpr const char* HEADER = "deadpixel_recipe 1";
constexpr const char* LEGACY_HEADER = "dead_pixel_recipe 1";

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

bool kind_from_name(const std::string& name, filters::FilterKind& out)
{
    const std::string wanted = lowercase(trim(name));
    for (int c = 0; c < filters::filter_category_count(); ++c) {
        const filters::FilterCategory& category = filters::filter_category(c);
        for (int i = 0; i < category.count; ++i) {
            if (lowercase(filters::kind_name(category.kinds[i])) == wanted) {
                out = category.kinds[i];
                return true;
            }
        }
    }
    return false;
}

bool parse_int(const std::string& text, int& out)
{
    if (text.empty()) {
        return false;
    }
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto result = std::from_chars(begin, end, out);
    return result.ec == std::errc() && result.ptr == end;
}
} // namespace

std::string serialize(const filters::FilterStack& stack)
{
    std::ostringstream out;
    out << HEADER << '\n';
    for (const filters::FilterEntry& entry : stack) {
        if (!entry.enabled) {
            out << "- ";
        }
        out << filters::filter_name(entry.filter) << ' '
            << filters::filter_value(entry.filter) << '\n';
    }
    return out.str();
}

bool parse(const std::string& text, filters::FilterStack& stack,
           std::string& error)
{
    error.clear();
    filters::FilterStack parsed;
    std::istringstream in(text);
    std::string line;
    bool header_seen = false;
    int line_number = 0;

    while (std::getline(in, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        if (!header_seen) {
            if (trimmed != HEADER && trimmed != LEGACY_HEADER) {
                error = "Line " + std::to_string(line_number) +
                        ": expected '" + HEADER + "'";
                return false;
            }
            header_seen = true;
            continue;
        }

        std::string body = trimmed;
        bool enabled = true;
        if (body[0] == '-') {
            enabled = false;
            body = trim(body.substr(1));
        }
        const size_t split = body.find_last_of(" \t");
        if (split == std::string::npos) {
            error = "Line " + std::to_string(line_number) +
                    ": expected '<filter> <value>'";
            return false;
        }
        const std::string name = trim(body.substr(0, split));
        const std::string value_text = trim(body.substr(split + 1));

        filters::FilterKind kind;
        if (!kind_from_name(name, kind)) {
            error = "Line " + std::to_string(line_number) +
                    ": unknown filter '" + name + "'";
            return false;
        }
        int value = 0;
        if (!parse_int(value_text, value)) {
            error = "Line " + std::to_string(line_number) +
                    ": invalid value '" + value_text + "'";
            return false;
        }
        filters::Filter filter = filters::make_filter(kind);
        const int minimum = filters::filter_min(filter);
        const int maximum = filters::filter_max(filter);
        if (value < minimum || value > maximum) {
            error = "Line " + std::to_string(line_number) + ": " + name +
                    " must be in [" + std::to_string(minimum) + ", " +
                    std::to_string(maximum) + "] (got " +
                    std::to_string(value) + ")";
            return false;
        }
        filters::set_filter_value(filter, value);
        parsed.push_back(filters::FilterEntry{filter, enabled});
    }

    if (!header_seen) {
        error = std::string("Missing '") + HEADER + "' header";
        return false;
    }
    stack = std::move(parsed);
    return true;
}

bool load_file(const std::string& path, filters::FilterStack& stack,
               std::string& error)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "Could not open recipe: " + path;
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str(), stack, error);
}

bool save_file(const std::string& path, const filters::FilterStack& stack,
               std::string& error)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "Could not write recipe: " + path;
        return false;
    }
    const std::string text = serialize(stack);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        error = "Could not write recipe: " + path;
        return false;
    }
    return true;
}

} // namespace recipe
