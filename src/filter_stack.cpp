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
    if constexpr (std::is_same_v<Raw, Grayscale>) {
        return filter.strength;
    } else if constexpr (std::is_same_v<Raw, Noise>) {
        return filter.amount;
    } else {
        return filter.percent;
    }
}

template <typename T>
constexpr int max_of()
{
    return (std::is_same_v<T, Grayscale> || std::is_same_v<T, Noise>) ? 100
                                                                      : 200;
}

constexpr int STEP = 5;
} // namespace

const char* kind_name(FilterKind kind)
{
    switch (kind) {
        case FilterKind::RedGain: return "red gain";
        case FilterKind::GreenGain: return "green gain";
        case FilterKind::BlueGain: return "blue gain";
        case FilterKind::Grayscale: return "grayscale";
        case FilterKind::Noise: return "noise";
    }
    return "unknown";
}

Filter make_filter(FilterKind kind)
{
    switch (kind) {
        case FilterKind::RedGain: return RedGain{};
        case FilterKind::GreenGain: return GreenGain{};
        case FilterKind::BlueGain: return BlueGain{};
        case FilterKind::Grayscale: return Grayscale{};
        case FilterKind::Noise: return Noise{};
    }
    return Grayscale{};
}

const char* filter_name(const Filter& filter)
{
    return std::visit([](const auto& f) -> const char* {
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, RedGain>) {
            return "red gain";
        } else if constexpr (std::is_same_v<T, GreenGain>) {
            return "green gain";
        } else if constexpr (std::is_same_v<T, BlueGain>) {
            return "blue gain";
        } else if constexpr (std::is_same_v<T, Grayscale>) {
            return "grayscale";
        } else {
            return "noise";
        }
    }, filter);
}

int filter_min(const Filter&)
{
    return 0;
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

void adjust_filter(Filter& filter, int direction)
{
    std::visit([direction](auto& f) {
        using T = std::decay_t<decltype(f)>;
        int& value = value_of(f);
        value = std::clamp(value + direction * STEP, 0, max_of<T>());
    }, filter);
}

} // namespace filters
