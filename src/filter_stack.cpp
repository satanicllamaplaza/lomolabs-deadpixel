#include "filter_stack.hpp"

#include <algorithm>
#include <type_traits>

namespace filters
{
namespace
{
template <typename T>
auto& value_of(T& filter)
{
    using Raw = std::remove_const_t<T>;
    if constexpr (std::is_same_v<Raw, RedGain> ||
                  std::is_same_v<Raw, GreenGain> ||
                  std::is_same_v<Raw, BlueGain> ||
                  std::is_same_v<Raw, Contrast> ||
                  std::is_same_v<Raw, Saturation> ||
                  std::is_same_v<Raw, Gamma>) {
        return filter.percent;
    } else if constexpr (std::is_same_v<Raw, Grayscale> ||
                         std::is_same_v<Raw, Sepia> ||
                         std::is_same_v<Raw, Duotone> ||
                         std::is_same_v<Raw, SplitTone> ||
                         std::is_same_v<Raw, CrossProcess> ||
                         std::is_same_v<Raw, Vignette> ||
                         std::is_same_v<Raw, LightLeak> ||
                         std::is_same_v<Raw, Bloom> ||
                         std::is_same_v<Raw, ChromaticAberration> ||
                         std::is_same_v<Raw, Crt> ||
                         std::is_same_v<Raw, Glitch> ||
                         std::is_same_v<Raw, SCurve> ||
                         std::is_same_v<Raw, Fade>) {
        return filter.strength;
    } else if constexpr (std::is_same_v<Raw, Hue>) {
        return filter.degrees;
    } else if constexpr (std::is_same_v<Raw, Border>) {
        return filter.width;
    } else if constexpr (std::is_same_v<Raw, Text>) {
        return filter.vertical;
    } else {
        return filter.amount;
    }
}

template <typename T>
constexpr int min_of()
{
    if constexpr (std::is_same_v<T, Hue>) {
        return -180;
    } else if constexpr (std::is_same_v<T, Brightness> ||
                         std::is_same_v<T, Temperature> ||
                         std::is_same_v<T, Tint> ||
                         std::is_same_v<T, Exposure> ||
                         std::is_same_v<T, Highlights> ||
                         std::is_same_v<T, Shadows>) {
        return -100;
    } else if constexpr (std::is_same_v<T, Gamma>) {
        return 20;
    } else {
        return 0;
    }
}

template <typename T>
constexpr int max_of()
{
    if constexpr (std::is_same_v<T, RedGain> ||
                  std::is_same_v<T, GreenGain> ||
                  std::is_same_v<T, BlueGain> ||
                  std::is_same_v<T, Contrast> ||
                  std::is_same_v<T, Saturation>) {
        return 200;
    } else if constexpr (std::is_same_v<T, Gamma>) {
        return 300;
    } else if constexpr (std::is_same_v<T, Hue>) {
        return 180;
    } else if constexpr (std::is_same_v<T, Border>) {
        return 20;
    } else {
        return 100;
    }
}

FilterKind kind_of(const Filter& filter)
{
    return std::visit([](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, RedGain>) {
            return FilterKind::RedGain;
        } else if constexpr (std::is_same_v<T, GreenGain>) {
            return FilterKind::GreenGain;
        } else if constexpr (std::is_same_v<T, BlueGain>) {
            return FilterKind::BlueGain;
        } else if constexpr (std::is_same_v<T, Brightness>) {
            return FilterKind::Brightness;
        } else if constexpr (std::is_same_v<T, Contrast>) {
            return FilterKind::Contrast;
        } else if constexpr (std::is_same_v<T, Saturation>) {
            return FilterKind::Saturation;
        } else if constexpr (std::is_same_v<T, Temperature>) {
            return FilterKind::Temperature;
        } else if constexpr (std::is_same_v<T, Hue>) {
            return FilterKind::Hue;
        } else if constexpr (std::is_same_v<T, Tint>) {
            return FilterKind::Tint;
        } else if constexpr (std::is_same_v<T, Exposure>) {
            return FilterKind::Exposure;
        } else if constexpr (std::is_same_v<T, Gamma>) {
            return FilterKind::Gamma;
        } else if constexpr (std::is_same_v<T, Highlights>) {
            return FilterKind::Highlights;
        } else if constexpr (std::is_same_v<T, Shadows>) {
            return FilterKind::Shadows;
        } else if constexpr (std::is_same_v<T, SCurve>) {
            return FilterKind::SCurve;
        } else if constexpr (std::is_same_v<T, Fade>) {
            return FilterKind::Fade;
        } else if constexpr (std::is_same_v<T, Grayscale>) {
            return FilterKind::Grayscale;
        } else if constexpr (std::is_same_v<T, Sepia>) {
            return FilterKind::Sepia;
        } else if constexpr (std::is_same_v<T, Duotone>) {
            return FilterKind::Duotone;
        } else if constexpr (std::is_same_v<T, SplitTone>) {
            return FilterKind::SplitTone;
        } else if constexpr (std::is_same_v<T, CrossProcess>) {
            return FilterKind::CrossProcess;
        } else if constexpr (std::is_same_v<T, Noise>) {
            return FilterKind::Noise;
        } else if constexpr (std::is_same_v<T, Blur>) {
            return FilterKind::Blur;
        } else if constexpr (std::is_same_v<T, BoxBlur>) {
            return FilterKind::BoxBlur;
        } else if constexpr (std::is_same_v<T, MotionBlur>) {
            return FilterKind::MotionBlur;
        } else if constexpr (std::is_same_v<T, RadialBlur>) {
            return FilterKind::RadialBlur;
        } else if constexpr (std::is_same_v<T, Sharpen>) {
            return FilterKind::Sharpen;
        } else if constexpr (std::is_same_v<T, Vignette>) {
            return FilterKind::Vignette;
        } else if constexpr (std::is_same_v<T, LightLeak>) {
            return FilterKind::LightLeak;
        } else if constexpr (std::is_same_v<T, Bloom>) {
            return FilterKind::Bloom;
        } else if constexpr (std::is_same_v<T, ChromaticAberration>) {
            return FilterKind::ChromaticAberration;
        } else if constexpr (std::is_same_v<T, Crt>) {
            return FilterKind::Crt;
        } else if constexpr (std::is_same_v<T, Glitch>) {
            return FilterKind::Glitch;
        } else if constexpr (std::is_same_v<T, Border>) {
            return FilterKind::Border;
        } else {
            return FilterKind::Text;
        }
    }, filter);
}

constexpr int STEP = 5;

constexpr FilterKind COLOR_KINDS[] = {
    FilterKind::RedGain, FilterKind::GreenGain, FilterKind::BlueGain,
    FilterKind::Saturation, FilterKind::Temperature, FilterKind::Tint,
    FilterKind::Hue, FilterKind::Grayscale, FilterKind::Sepia,
    FilterKind::Duotone, FilterKind::SplitTone, FilterKind::CrossProcess,
};

constexpr FilterKind TONE_KINDS[] = {
    FilterKind::Brightness, FilterKind::Contrast, FilterKind::Exposure,
    FilterKind::Gamma, FilterKind::Highlights, FilterKind::Shadows,
    FilterKind::SCurve, FilterKind::Fade,
};

constexpr FilterKind DETAIL_KINDS[] = {
    FilterKind::Noise, FilterKind::Blur, FilterKind::BoxBlur,
    FilterKind::MotionBlur, FilterKind::RadialBlur, FilterKind::Sharpen,
};

constexpr FilterKind EFFECT_KINDS[] = {
    FilterKind::Vignette, FilterKind::LightLeak, FilterKind::Bloom,
    FilterKind::ChromaticAberration, FilterKind::Crt, FilterKind::Glitch,
    FilterKind::Border, FilterKind::Text,
};

constexpr FilterCategory CATEGORIES[] = {
    {"Color", COLOR_KINDS,
     static_cast<int>(sizeof(COLOR_KINDS) / sizeof(COLOR_KINDS[0]))},
    {"Tone", TONE_KINDS,
     static_cast<int>(sizeof(TONE_KINDS) / sizeof(TONE_KINDS[0]))},
    {"Detail", DETAIL_KINDS,
     static_cast<int>(sizeof(DETAIL_KINDS) / sizeof(DETAIL_KINDS[0]))},
    {"Effects", EFFECT_KINDS,
     static_cast<int>(sizeof(EFFECT_KINDS) / sizeof(EFFECT_KINDS[0]))},
};

} // namespace

int filter_category_count()
{
    return static_cast<int>(sizeof(CATEGORIES) / sizeof(CATEGORIES[0]));
}

const FilterCategory& filter_category(int index)
{
    return CATEGORIES[std::clamp(index, 0, filter_category_count() - 1)];
}

const char* kind_name(FilterKind kind)
{
    switch (kind) {
        case FilterKind::RedGain: return "red gain";
        case FilterKind::GreenGain: return "green gain";
        case FilterKind::BlueGain: return "blue gain";
        case FilterKind::Brightness: return "brightness";
        case FilterKind::Contrast: return "contrast";
        case FilterKind::Saturation: return "saturation";
        case FilterKind::Temperature: return "temperature";
        case FilterKind::Hue: return "hue rotate";
        case FilterKind::Tint: return "tint";
        case FilterKind::Exposure: return "exposure";
        case FilterKind::Gamma: return "gamma";
        case FilterKind::Highlights: return "highlights";
        case FilterKind::Shadows: return "shadows";
        case FilterKind::SCurve: return "s-curve";
        case FilterKind::Fade: return "fade curve";
        case FilterKind::Grayscale: return "grayscale";
        case FilterKind::Sepia: return "sepia";
        case FilterKind::Duotone: return "duotone";
        case FilterKind::SplitTone: return "split tone";
        case FilterKind::CrossProcess: return "cross-proc";
        case FilterKind::Noise: return "noise";
        case FilterKind::Blur: return "blur";
        case FilterKind::BoxBlur: return "box blur";
        case FilterKind::MotionBlur: return "motion blur";
        case FilterKind::RadialBlur: return "radial blur";
        case FilterKind::Sharpen: return "sharpen";
        case FilterKind::Vignette: return "vignette";
        case FilterKind::LightLeak: return "light leak";
        case FilterKind::Bloom: return "bloom";
        case FilterKind::ChromaticAberration: return "chroma ab.";
        case FilterKind::Crt: return "crt";
        case FilterKind::Glitch: return "glitch";
        case FilterKind::Border: return "border";
        case FilterKind::Text: return "text";
    }
    return "unknown";
}

Filter make_filter(FilterKind kind)
{
    switch (kind) {
        case FilterKind::RedGain: return RedGain{};
        case FilterKind::GreenGain: return GreenGain{};
        case FilterKind::BlueGain: return BlueGain{};
        case FilterKind::Brightness: return Brightness{};
        case FilterKind::Contrast: return Contrast{};
        case FilterKind::Saturation: return Saturation{};
        case FilterKind::Temperature: return Temperature{};
        case FilterKind::Hue: return Hue{};
        case FilterKind::Tint: return Tint{};
        case FilterKind::Exposure: return Exposure{};
        case FilterKind::Gamma: return Gamma{};
        case FilterKind::Highlights: return Highlights{};
        case FilterKind::Shadows: return Shadows{};
        case FilterKind::SCurve: return SCurve{};
        case FilterKind::Fade: return Fade{};
        case FilterKind::Grayscale: return Grayscale{};
        case FilterKind::Sepia: return Sepia{};
        case FilterKind::Duotone: return Duotone{};
        case FilterKind::SplitTone: return SplitTone{};
        case FilterKind::CrossProcess: return CrossProcess{};
        case FilterKind::Noise: return Noise{};
        case FilterKind::Blur: return Blur{};
        case FilterKind::BoxBlur: return BoxBlur{};
        case FilterKind::MotionBlur: return MotionBlur{};
        case FilterKind::RadialBlur: return RadialBlur{};
        case FilterKind::Sharpen: return Sharpen{};
        case FilterKind::Vignette: return Vignette{};
        case FilterKind::LightLeak: return LightLeak{};
        case FilterKind::Bloom: return Bloom{};
        case FilterKind::ChromaticAberration: return ChromaticAberration{};
        case FilterKind::Crt: return Crt{};
        case FilterKind::Glitch: return Glitch{};
        case FilterKind::Border: return Border{};
        case FilterKind::Text: return Text{};
    }
    return Grayscale{};
}

const char* filter_name(const Filter& filter)
{
    return kind_name(kind_of(filter));
}

const char* filter_description(const Filter& filter)
{
    switch (kind_of(filter)) {
        case FilterKind::RedGain:
            return "Scales the red channel; 100% leaves it unchanged.";
        case FilterKind::GreenGain:
            return "Scales the green channel; 100% leaves it unchanged.";
        case FilterKind::BlueGain:
            return "Scales the blue channel; 100% leaves it unchanged.";
        case FilterKind::Brightness:
            return "Adds or subtracts light evenly across the image.";
        case FilterKind::Contrast:
            return "Stretches tones around mid-gray; 100% is unchanged.";
        case FilterKind::Saturation:
            return "Boosts or mutes color intensity (0% is grayscale).";
        case FilterKind::Temperature:
            return "Cool blue (negative) to warm amber (positive).";
        case FilterKind::Hue:
            return "Rotates hues around the color wheel.";
        case FilterKind::Tint:
            return "Shifts green (positive) vs magenta (negative).";
        case FilterKind::Exposure:
            return "Adjusts exposure in stops, from -2 to +2 EV.";
        case FilterKind::Gamma:
            return "Brightens or darkens midtones with a gamma curve.";
        case FilterKind::Highlights:
            return "Lifts (positive) or recovers (negative) highlights.";
        case FilterKind::Shadows:
            return "Lifts (positive) or deepens (negative) shadows.";
        case FilterKind::SCurve:
            return "Smooth S-curve for richer contrast.";
        case FilterKind::Fade:
            return "Lifts blacks and softens highlights for a faded look.";
        case FilterKind::Grayscale:
            return "Blends toward Rec.601 luminance (100% is B&W).";
        case FilterKind::Sepia:
            return "Blends toward a warm vintage sepia tone.";
        case FilterKind::Duotone:
            return "Maps luminance to a purple-to-cream gradient.";
        case FilterKind::SplitTone:
            return "Cools shadows while warming highlights.";
        case FilterKind::CrossProcess:
            return "Cross-processed curves: teal shadows, warm highlights.";
        case FilterKind::Noise:
            return "Adds deterministic monochrome film grain.";
        case FilterKind::Blur:
            return "Gaussian blur; higher values soften more.";
        case FilterKind::BoxBlur:
            return "Uniform box blur for a soft, blocky smear.";
        case FilterKind::MotionBlur:
            return "Horizontal directional blur.";
        case FilterKind::RadialBlur:
            return "Zoom blur radiating from the center.";
        case FilterKind::Sharpen:
            return "Unsharp-mask sharpening for local detail.";
        case FilterKind::Vignette:
            return "Darkens corners with a radial falloff.";
        case FilterKind::LightLeak:
            return "Warm orange leak screened in from the top right.";
        case FilterKind::Bloom:
            return "Glow softened from bright highlights.";
        case FilterKind::ChromaticAberration:
            return "Shifts red and blue channels radially.";
        case FilterKind::Crt:
            return "Scanlines and a soft vignette for a CRT look.";
        case FilterKind::Glitch:
            return "Deterministic horizontal band glitches.";
        case FilterKind::Border:
            return "Adds a frame; shade sets black to white, side picks an edge, radius rounds inner corners.";
        case FilterKind::Text:
            return "Draws ASCII text; vertical/horizontal position it, shade colors it, size scales it.";
    }
    return "";
}

int filter_min(const Filter& filter)
{
    return std::visit([](const auto& f) {
        return min_of<std::decay_t<decltype(f)>>();
    }, filter);
}

int filter_max(const Filter& filter)
{
    return std::visit([](const auto& f) {
        return max_of<std::decay_t<decltype(f)>>();
    }, filter);
}

int filter_step(const Filter&)
{
    return STEP;
}

int filter_value(const Filter& filter)
{
    return std::visit([](const auto& f) { return value_of(f); }, filter);
}

int filter_default(const Filter& filter)
{
    return filter_value(make_filter(kind_of(filter)));
}

const char* border_side_name(int side)
{
    switch (std::clamp(side, 0, 4)) {
        case 0: return "all";
        case 1: return "bottom";
        case 2: return "left";
        case 3: return "top";
        default: return "right";
    }
}

int filter_param_count(const Filter& filter)
{
    return std::visit([](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            return 4;
        } else if constexpr (std::is_same_v<T, Text>) {
            return 5;
        } else {
            return 1;
        }
    }, filter);
}

const char* filter_param_name(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            if (param == 0) {
                return "width";
            }
            if (param == 1) {
                return "shade";
            }
            if (param == 2) {
                return "side";
            }
            return "radius";
        } else if constexpr (std::is_same_v<T, Text>) {
            switch (param) {
                case 0: return "text";
                case 1: return "vertical";
                case 2: return "horizontal";
                case 3: return "shade";
                default: return "size";
            }
        } else {
            (void)param;
            return "";
        }
    }, filter);
}

int filter_param_min(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            (void)param;
            return 0;
        } else if constexpr (std::is_same_v<T, Text>) {
            return param == 4 ? 1 : 0;
        } else {
            (void)param;
            return min_of<T>();
        }
    }, filter);
}

int filter_param_max(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            if (param == 0) {
                return 20;
            }
            if (param == 2) {
                return 4;
            }
            return 100;
        } else if constexpr (std::is_same_v<T, Text>) {
            return param == 0 ? 0 : 100;
        } else {
            (void)param;
            return max_of<T>();
        }
    }, filter);
}

int filter_param_value(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            if (param == 0) {
                return f.width;
            }
            if (param == 1) {
                return f.shade;
            }
            if (param == 2) {
                return f.side;
            }
            return f.radius;
        } else if constexpr (std::is_same_v<T, Text>) {
            switch (param) {
                case 0: return 0;
                case 1: return f.vertical;
                case 2: return f.horizontal;
                case 3: return f.shade;
                default: return f.size;
            }
        } else {
            (void)param;
            return value_of(f);
        }
    }, filter);
}

int filter_param_default(const Filter& filter, int param)
{
    if (kind_of(filter) == FilterKind::Border) {
        if (param == 0) {
            return 5;
        }
        if (param == 1) {
            return 95;
        }
        if (param == 2) {
            return 0;
        }
        return 0;
    }
    if (kind_of(filter) == FilterKind::Text) {
        switch (param) {
            case 0: return 0;
            case 1: return 50;
            case 2: return 50;
            case 3: return 95;
            default: return 10;
        }
    }
    return filter_value(make_filter(kind_of(filter)));
}

void set_filter_param_value(Filter& filter, int param, int value)
{
    std::visit([param, value](auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Border>) {
            if (param == 0) {
                f.width = std::clamp(value, 0, 20);
            } else if (param == 1) {
                f.shade = std::clamp(value, 0, 100);
            } else if (param == 2) {
                f.side = std::clamp(value, 0, 4);
            } else {
                f.radius = std::clamp(value, 0, 100);
            }
        } else if constexpr (std::is_same_v<T, Text>) {
            switch (param) {
                case 1: f.vertical = std::clamp(value, 0, 100); break;
                case 2: f.horizontal = std::clamp(value, 0, 100); break;
                case 3: f.shade = std::clamp(value, 0, 100); break;
                case 4: f.size = std::clamp(value, 1, 100); break;
                default: break;
            }
        } else {
            (void)param;
            value_of(f) =
                std::clamp(value, min_of<T>(), max_of<T>());
        }
    }, filter);
}

void adjust_filter_param(Filter& filter, int param, int direction,
                         int step)
{
    if (filter_param_is_text(filter, param)) {
        return;
    }
    if (kind_of(filter) == FilterKind::Border && param == 2) {
        const int next =
            (filter_param_value(filter, param) + (direction < 0 ? -1 : 1) +
             5) %
            5;
        set_filter_param_value(filter, param, next);
        return;
    }
    const int next =
        filter_param_value(filter, param) + direction * step;
    set_filter_param_value(filter, param, next);
}

bool filter_param_is_text(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        return std::is_same_v<T, Text> && param == 0;
    }, filter);
}

std::string filter_param_text(const Filter& filter, int param)
{
    return std::visit([param](const auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Text>) {
            if (param == 0) {
                return f.text;
            }
        } else {
            (void)param;
        }
        return std::string();
    }, filter);
}

void set_filter_param_text(Filter& filter, int param,
                           const std::string& value)
{
    std::visit([param, &value](auto& f) {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Text>) {
            if (param == 0) {
                f.text = value;
            }
        } else {
            (void)param;
        }
    }, filter);
}

void set_filter_value(Filter& filter, int value)
{
    std::visit([value](auto& f) {
        using T = std::decay_t<decltype(f)>;
        value_of(f) = std::clamp(value, min_of<T>(), max_of<T>());
    }, filter);
}

void adjust_filter(Filter& filter, int direction, int step)
{
    std::visit([direction, step](auto& f) {
        using T = std::decay_t<decltype(f)>;
        int& value = value_of(f);
        value = std::clamp(value + direction * step, min_of<T>(), max_of<T>());
    }, filter);
}

} // namespace filters
