#pragma once

#include <variant>
#include <vector>

// Plain-data filter parameters. Order lives in the vector index, never in a
// struct, so undo/redo can snapshot the stack without touching pixels.
namespace filters
{

struct RedGain
{
    int percent = 100; // 0..200
};

struct GreenGain
{
    int percent = 100; // 0..200
};

struct BlueGain
{
    int percent = 100; // 0..200
};

struct Grayscale
{
    int strength = 100; // 0..100
};

struct Noise
{
    int amount = 50; // 0..100
};

using Filter = std::variant<RedGain, GreenGain, BlueGain, Grayscale, Noise>;
using FilterStack = std::vector<Filter>;

enum class FilterKind
{
    RedGain,
    GreenGain,
    BlueGain,
    Grayscale,
    Noise,
};

const char* kind_name(FilterKind kind);
Filter make_filter(FilterKind kind);

const char* filter_name(const Filter& filter);
int filter_min(const Filter& filter);
int filter_max(const Filter& filter);
int filter_step(const Filter& filter);
int filter_value(const Filter& filter);
void adjust_filter(Filter& filter, int direction);

} // namespace filters
