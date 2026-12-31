#include "renderer.hpp"

#include <algorithm>
#include <type_traits>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace
{
double pixel_noise(int x, int y)
{
    unsigned int h = (unsigned int)x * 374761393u +
                     (unsigned int)y * 668265263u +
                     0x9e3779b9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (double)(h & 0xffffu) / 65535.0; // 0..1, deterministic per pixel
}

void apply_channel_gain(cv::Mat& image, int channel, int percent)
{
    if (percent == 100) {
        return;
    }
    cv::Mat channels[3];
    cv::split(image, channels);
    channels[channel].convertTo(channels[channel], channels[channel].type(),
                                percent / 100.0);
    cv::merge(channels, 3, image);
}

void apply_grayscale(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    cv::Mat gray;
    cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    cv::Mat gray_bgr;
    cv::cvtColor(gray, gray_bgr, cv::COLOR_GRAY2BGR);
    cv::addWeighted(image, 1.0 - amount, gray_bgr, amount, 0.0, image);
}

void apply_noise(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double strength = (clamped / 100.0) * 64.0;
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            const double delta =
                (pixel_noise(x, y) - 0.5) * 2.0 * strength;
            for (int c = 0; c < 3; c++) {
                row[x][c] =
                    cv::saturate_cast<unsigned char>(row[x][c] + delta);
            }
        }
    }
}
} // namespace

bool ImageRenderer::load(const std::string& path, std::string& error)
{
    cv::Mat loaded = cv::imread(path, cv::IMREAD_COLOR);
    if (loaded.empty()) {
        error = "Could not load image: " + path;
        original_.release();
        source_path_.clear();
        return false;
    }
    original_ = loaded;
    source_path_ = path;
    return true;
}

cv::Mat ImageRenderer::render(const filters::FilterStack& stack,
                              int max_width, int max_height) const
{
    if (original_.empty()) {
        return {};
    }

    cv::Mat working;
    if (max_width > 0 && max_height > 0) {
        const double scale = std::min((double)max_width / original_.cols,
                                      (double)max_height / original_.rows);
        if (scale < 1.0) {
            const int width = std::max(1, (int)(original_.cols * scale));
            const int height = std::max(1, (int)(original_.rows * scale));
            cv::resize(original_, working, cv::Size(width, height), 0, 0,
                       cv::INTER_AREA);
        } else {
            working = original_.clone();
        }
    } else {
        working = original_.clone();
    }

    // Apply the stack in order; OpenCV stores BGR (0=blue, 1=green, 2=red).
    for (const filters::Filter& item : stack) {
        std::visit([&working](const auto& f) {
            using T = std::decay_t<decltype(f)>;
            if constexpr (std::is_same_v<T, filters::RedGain>) {
                apply_channel_gain(working, 2, f.percent);
            } else if constexpr (std::is_same_v<T, filters::GreenGain>) {
                apply_channel_gain(working, 1, f.percent);
            } else if constexpr (std::is_same_v<T, filters::BlueGain>) {
                apply_channel_gain(working, 0, f.percent);
            } else if constexpr (std::is_same_v<T, filters::Grayscale>) {
                apply_grayscale(working, f.strength);
            } else {
                apply_noise(working, f.amount);
            }
        }, item);
    }

    return working;
}

bool ImageRenderer::save_png(const std::string& path,
                             const filters::FilterStack& stack) const
{
    const cv::Mat image = render(stack);
    if (image.empty()) {
        return false;
    }
    return cv::imwrite(path, image);
}

bool ImageRenderer::encode_png(const cv::Mat& image,
                               std::vector<unsigned char>& out)
{
    out.clear();
    if (image.empty()) {
        return false;
    }
    return cv::imencode(".png", image, out);
}
