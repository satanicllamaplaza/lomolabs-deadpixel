#pragma once

#include <string>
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

struct Brightness
{
    int amount = 0; // -100..100
};

struct Contrast
{
    int percent = 100; // 0..200
};

struct Saturation
{
    int percent = 100; // 0..200
};

struct Temperature
{
    int amount = 0; // -100..100
};

struct Hue
{
    int degrees = 0; // -180..180
};

struct Tint
{
    int amount = 0; // -100..100 (green positive, magenta negative)
};

struct Exposure
{
    int amount = 0; // -100..100
};

struct Gamma
{
    int percent = 100; // 20..300
};

struct Highlights
{
    int amount = 0; // -100..100
};

struct Shadows
{
    int amount = 0; // -100..100
};

struct SCurve
{
    int strength = 100; // 0..100
};

struct Fade
{
    int strength = 50; // 0..100
};

struct Grayscale
{
    int strength = 100; // 0..100
};

struct Sepia
{
    int strength = 100; // 0..100
};

struct Duotone
{
    int strength = 100; // 0..100
};

struct SplitTone
{
    int strength = 50; // 0..100
};

struct CrossProcess
{
    int strength = 100; // 0..100
};

struct Noise
{
    int amount = 50; // 0..100
};

struct Blur
{
    int amount = 30; // 0..100
};

struct BoxBlur
{
    int amount = 30; // 0..100
};

struct MotionBlur
{
    int amount = 30; // 0..100
};

struct RadialBlur
{
    int amount = 30; // 0..100
};

struct Sharpen
{
    int amount = 50; // 0..100
};

struct Vignette
{
    int strength = 50; // 0..100
};

struct LightLeak
{
    int strength = 50; // 0..100
};

struct Bloom
{
    int strength = 50; // 0..100
};

struct ChromaticAberration
{
    int strength = 50; // 0..100
};

struct Crt
{
    int strength = 50; // 0..100
};

struct Glitch
{
    int strength = 50; // 0..100
};

struct Border
{
    int width = 5;   // 0..20 percent of shorter side
    int shade = 95;  // 0 (black) .. 100 (white)
    int side = 0;    // 0 all, 1 bottom, 2 left, 3 top, 4 right
    int radius = 0;  // 0..100 percent of half the shorter side, inner corners
};

const char* border_side_name(int side);

struct Text
{
    std::string text = "Text";
    int vertical = 50;   // 0 top .. 100 bottom (text center)
    int horizontal = 50; // 0 left .. 100 right (text center)
    int shade = 95;      // 0 black .. 100 white
    int size = 10;       // 1..100 percent of image height
};

using Filter = std::variant<
    RedGain, GreenGain, BlueGain, Brightness, Contrast, Saturation, Temperature,
    Hue, Tint, Exposure, Gamma, Highlights, Shadows, SCurve, Fade, Grayscale,
    Sepia, Duotone, SplitTone, CrossProcess, Noise, Blur, BoxBlur, MotionBlur,
    RadialBlur, Sharpen, Vignette, LightLeak, Bloom, ChromaticAberration, Crt,
    Glitch, Border, Text>;

struct FilterEntry
{
    Filter filter;
    bool enabled = true;
};

using FilterStack = std::vector<FilterEntry>;

enum class FilterKind
{
    RedGain,
    GreenGain,
    BlueGain,
    Brightness,
    Contrast,
    Saturation,
    Temperature,
    Hue,
    Tint,
    Exposure,
    Gamma,
    Highlights,
    Shadows,
    SCurve,
    Fade,
    Grayscale,
    Sepia,
    Duotone,
    SplitTone,
    CrossProcess,
    Noise,
    Blur,
    BoxBlur,
    MotionBlur,
    RadialBlur,
    Sharpen,
    Vignette,
    LightLeak,
    Bloom,
    ChromaticAberration,
    Crt,
    Glitch,
    Border,
    Text,
};

struct FilterCategory
{
    const char* name;
    const FilterKind* kinds;
    int count;
};

int filter_category_count();
const FilterCategory& filter_category(int index);

const char* kind_name(FilterKind kind);
Filter make_filter(FilterKind kind);

const char* filter_name(const Filter& filter);
const char* filter_description(const Filter& filter);
int filter_min(const Filter& filter);
int filter_max(const Filter& filter);
int filter_step(const Filter& filter);
int filter_value(const Filter& filter);
int filter_default(const Filter& filter);
void set_filter_value(Filter& filter, int value);
void adjust_filter(Filter& filter, int direction, int step = 5);

// Multi-parameter filters (currently Border: width + color shade). Single-param
// filters simply have count 1 and param 0 is the normal value.
int filter_param_count(const Filter& filter);
const char* filter_param_name(const Filter& filter, int param);
int filter_param_min(const Filter& filter, int param);
int filter_param_max(const Filter& filter, int param);
int filter_param_value(const Filter& filter, int param);
int filter_param_default(const Filter& filter, int param);
void set_filter_param_value(Filter& filter, int param, int value);
void adjust_filter_param(Filter& filter, int param, int direction, int step);
bool filter_param_is_text(const Filter& filter, int param);
std::string filter_param_text(const Filter& filter, int param);
void set_filter_param_text(Filter& filter, int param,
                           const std::string& value);

} // namespace filters
