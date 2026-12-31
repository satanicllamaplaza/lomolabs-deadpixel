#pragma once

#include <string>

#include "filter_stack.hpp"

// Line-based recipe files: one "dead_pixel_recipe 1" header followed by one
// filter per line in stack order, e.g. "red gain 120", "- vignette 50" for a
// disabled entry. Recipes serialize the filter stack only (no geometry).
namespace recipe
{

std::string serialize(const filters::FilterStack& stack);

// Parses recipe text into stack on success. On failure returns false, sets
// error, and leaves stack untouched.
bool parse(const std::string& text, filters::FilterStack& stack,
           std::string& error);

bool load_file(const std::string& path, filters::FilterStack& stack,
               std::string& error);
bool save_file(const std::string& path, const filters::FilterStack& stack,
               std::string& error);

} // namespace recipe
