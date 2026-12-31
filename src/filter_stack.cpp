#include "filter_stack.hpp"

#include <algorithm>
#include <type_traits>

namespace filters
{
namespace
{
template <typename T>
int value_of(const T& filter)
{
    if constexpr (std::is_same_v<T, Grayscale>) {
        return filter.strength;
    } else if constexpr (std::is_same_v<T, Noise>) {
        return filter.amount;
    } else {
        return filter.percent;
    }
}

template <typename T>
int& value_ref(T& filter)
{
    if constexpr (std::is_same_v<T, Grayscale>) {
        return filter.strength;
    } else if constexpr (std::is_same_v<T, Noise>) {
        return filter.amount;
    } else {
        return filter.percent;
    }
}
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
        using T = std::decay_t<decltype(f)>;
        if constexpr (std::is_same_v<T, Grayscale> || std::is_same_v<T, Noise>) {
            return 100;
        } else {
            return 200;
        }
    }, filter);
}

int filter_step(const Filter&)
{
    return 5;
}

int filter_value(const Filter& filter)
{
    return std::visit([](const auto& f) { return value_of(f); }, filter);
}

void adjust_filter(Filter& filter, int direction)
{
    std::visit([direction](auto& f) {
        using T = std::decay_t<decltype(f)>;
        const int maximum =
            (std::is_same_v<T, Grayscale> || std::is_same_v<T, Noise>) ? 100 : 200;
        int& value = value_ref(f);
        value = std::clamp(value + direction * 5, 0, maximum);
    }, filter);
}

} // namespace filters
