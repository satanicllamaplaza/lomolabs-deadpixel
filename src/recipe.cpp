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

bool tokenize(const std::string& line, std::vector<std::string>& tokens)
{
    tokens.clear();
    size_t i = 0;
    const size_t n = line.size();
    while (i < n) {
        while (i < n && std::isspace(static_cast<unsigned char>(line[i]))) {
            ++i;
        }
        if (i >= n) {
            break;
        }
        std::string token;
        if (line[i] == '"') {
            ++i;
            bool closed = false;
            while (i < n) {
                const char c = line[i];
                if (c == '\\' && i + 1 < n) {
                    token.push_back(line[i + 1]);
                    i += 2;
                    continue;
                }
                if (c == '"') {
                    ++i;
                    closed = true;
                    break;
                }
                token.push_back(c);
                ++i;
            }
            if (!closed) {
                return false;
            }
        } else {
            const size_t start = i;
            while (i < n &&
                   !std::isspace(static_cast<unsigned char>(line[i]))) {
                ++i;
            }
            token = line.substr(start, i - start);
        }
        tokens.push_back(token);
    }
    return true;
}

std::string quote_text(const std::string& text)
{
    std::string out = "\"";
    for (char c : text) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    out.push_back('"');
    return out;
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
        out << filters::filter_name(entry.filter);
        const int params = filters::filter_param_count(entry.filter);
        for (int param = 0; param < params; ++param) {
            if (filters::filter_param_is_text(entry.filter, param)) {
                out << ' '
                    << quote_text(
                           filters::filter_param_text(entry.filter, param));
                continue;
            }
            const int value =
                filters::filter_param_value(entry.filter, param);
            if (std::string(filters::filter_param_name(entry.filter,
                                                       param)) == "side") {
                out << ' ' << filters::border_side_name(value);
            } else {
                out << ' ' << value;
            }
        }
        out << '\n';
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
        std::vector<std::string> tokens;
        if (!tokenize(body, tokens)) {
            error = "Line " + std::to_string(line_number) +
                    ": unterminated quote";
            return false;
        }
        if (tokens.size() < 2) {
            error = "Line " + std::to_string(line_number) +
                    ": expected '<filter> <value>'";
            return false;
        }

        bool matched = false;
        filters::FilterKind kind = filters::FilterKind::Border;
        std::string name;
        std::vector<int> values;
        std::string text_value;
        const int max_name_tokens =
            std::min(2, static_cast<int>(tokens.size()) - 1);
        for (int name_tokens = max_name_tokens; name_tokens >= 1;
             --name_tokens) {
            std::string candidate;
            for (int i = 0; i < name_tokens; ++i) {
                if (i > 0) {
                    candidate += ' ';
                }
                candidate += tokens[static_cast<size_t>(i)];
            }
            filters::FilterKind candidate_kind;
            if (!kind_from_name(candidate, candidate_kind)) {
                continue;
            }
            const filters::Filter sample = filters::make_filter(candidate_kind);
            const int expected_params = filters::filter_param_count(sample);
            const int provided =
                static_cast<int>(tokens.size()) - name_tokens;
            if (candidate_kind == filters::FilterKind::Border) {
                if (provided < 1 || provided > expected_params) {
                    continue;
                }
            } else if (provided != expected_params) {
                continue;
            }
            std::vector<int> parsed_values;
            std::string parsed_text;
            bool values_ok = true;
            if (candidate_kind == filters::FilterKind::Text) {
                parsed_text = tokens[static_cast<size_t>(name_tokens)];
                for (int i = name_tokens + 1;
                     i < static_cast<int>(tokens.size()); ++i) {
                    int value = 0;
                    if (!parse_int(tokens[static_cast<size_t>(i)], value)) {
                        values_ok = false;
                        break;
                    }
                    parsed_values.push_back(value);
                }
            } else {
                for (int i = name_tokens;
                     i < static_cast<int>(tokens.size()); ++i) {
                    const int param_index = i - name_tokens;
                    int value = 0;
                    if (candidate_kind == filters::FilterKind::Border &&
                        param_index == 2) {
                        const std::string token =
                            lowercase(trim(tokens[static_cast<size_t>(i)]));
                        bool found = false;
                        for (int side = 0; side <= 4; ++side) {
                            if (lowercase(filters::border_side_name(side)) ==
                                token) {
                                value = side;
                                found = true;
                                break;
                            }
                        }
                        if (!found) {
                            values_ok = false;
                            break;
                        }
                    } else if (!parse_int(tokens[static_cast<size_t>(i)],
                                          value)) {
                        values_ok = false;
                        break;
                    }
                    parsed_values.push_back(value);
                }
            }
            if (!values_ok) {
                continue;
            }
            kind = candidate_kind;
            name = candidate;
            values = parsed_values;
            text_value = parsed_text;
            matched = true;
            break;
        }
        if (!matched) {
            const size_t split = body.find_last_of(" \t");
            const std::string maybe_name =
                split == std::string::npos ? body : trim(body.substr(0, split));
            filters::FilterKind ignored;
            if (!kind_from_name(maybe_name, ignored)) {
                error = "Line " + std::to_string(line_number) +
                        ": unknown filter '" + maybe_name + "'";
            } else {
                error = "Line " + std::to_string(line_number) +
                        ": invalid value for '" + maybe_name + "'";
            }
            return false;
        }
        filters::Filter filter = filters::make_filter(kind);
        const int param_offset =
            kind == filters::FilterKind::Text ? 1 : 0;
        if (kind == filters::FilterKind::Text) {
            filters::set_filter_param_text(filter, 0, text_value);
        }
        for (int i = 0; i < static_cast<int>(values.size()); ++i) {
            const int param = i + param_offset;
            const int value = values[static_cast<size_t>(i)];
            const int minimum = filters::filter_param_min(filter, param);
            const int maximum = filters::filter_param_max(filter, param);
            if (value < minimum || value > maximum) {
                error = "Line " + std::to_string(line_number) + ": " + name +
                        " parameter " + std::to_string(param + 1) +
                        " must be in [" + std::to_string(minimum) + ", " +
                        std::to_string(maximum) + "] (got " +
                        std::to_string(value) + ")";
                return false;
            }
            filters::set_filter_param_value(filter, param, value);
        }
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
