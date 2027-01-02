#include "renderer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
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

void apply_channel_gain(cv::Mat& image, int channel, double gain)
{
    if (std::abs(gain - 1.0) < 1e-9) {
        return;
    }
    cv::Mat channels[3];
    cv::split(image, channels);
    channels[channel].convertTo(channels[channel], channels[channel].type(),
                                gain);
    cv::merge(channels, 3, image);
}

void apply_rgb_gains(cv::Mat& image, double blue, double green, double red)
{
    if (std::abs(blue - 1.0) < 1e-9 && std::abs(green - 1.0) < 1e-9 &&
        std::abs(red - 1.0) < 1e-9) {
        return;
    }
    cv::Mat channels[3];
    cv::split(image, channels);
    channels[0].convertTo(channels[0], channels[0].type(), blue);
    channels[1].convertTo(channels[1], channels[1].type(), green);
    channels[2].convertTo(channels[2], channels[2].type(), red);
    cv::merge(channels, 3, image);
}

void apply_brightness(cv::Mat& image, int amount)
{
    if (amount == 0) {
        return;
    }
    const double offset = (amount / 100.0) * 255.0;
    image.convertTo(image, -1, 1.0, offset);
}

void apply_contrast(cv::Mat& image, int percent)
{
    if (percent == 100) {
        return;
    }
    const double alpha = percent / 100.0;
    const double beta = 128.0 * (1.0 - alpha);
    image.convertTo(image, -1, alpha, beta);
}

void apply_exposure(cv::Mat& image, int amount)
{
    if (amount == 0) {
        return;
    }
    const double gain = std::pow(2.0, amount / 50.0);
    image.convertTo(image, -1, gain, 0.0);
}

void apply_gamma(cv::Mat& image, int percent)
{
    if (percent == 100) {
        return;
    }
    const double gamma = std::clamp(percent, 20, 300) / 100.0;
    cv::Mat lut(1, 256, CV_8UC1);
    uchar* data = lut.ptr<uchar>();
    for (int i = 0; i < 256; i++) {
        const double x = i / 255.0;
        data[i] = cv::saturate_cast<uchar>(
            std::pow(x, 1.0 / gamma) * 255.0 + 0.5);
    }
    cv::LUT(image, lut, image);
}

void apply_saturation(cv::Mat& image, int percent)
{
    if (percent == 100) {
        return;
    }
    cv::Mat hsv;
    cv::cvtColor(image, hsv, cv::COLOR_BGR2HSV);
    std::vector<cv::Mat> channels;
    cv::split(hsv, channels);
    channels[1].convertTo(channels[1], channels[1].type(), percent / 100.0);
    cv::merge(channels, hsv);
    cv::cvtColor(hsv, image, cv::COLOR_HSV2BGR);
}

void apply_hue(cv::Mat& image, int degrees)
{
    const int shift = degrees / 2; // OpenCV hue is 0..179 for 0..360 degrees
    if (shift == 0) {
        return;
    }
    cv::Mat hsv;
    cv::cvtColor(image, hsv, cv::COLOR_BGR2HSV);
    std::vector<cv::Mat> channels;
    cv::split(hsv, channels);
    for (int y = 0; y < channels[0].rows; y++) {
        uchar* row = channels[0].ptr<uchar>(y);
        for (int x = 0; x < channels[0].cols; x++) {
            int value = row[x] + shift;
            value %= 180;
            if (value < 0) {
                value += 180;
            }
            row[x] = static_cast<uchar>(value);
        }
    }
    cv::merge(channels, hsv);
    cv::cvtColor(hsv, image, cv::COLOR_HSV2BGR);
}

void apply_temperature(cv::Mat& image, int amount)
{
    if (amount == 0) {
        return;
    }
    const double shift = (amount / 100.0) * 0.30;
    apply_rgb_gains(image, 1.0 - shift, 1.0, 1.0 + shift);
}

void apply_tint(cv::Mat& image, int amount)
{
    if (amount == 0) {
        return;
    }
    const double shift = amount / 100.0;
    apply_rgb_gains(image, 1.0 - 0.15 * shift, 1.0 + 0.25 * shift,
                    1.0 - 0.15 * shift);
}

void apply_tonal_range(cv::Mat& image, int amount, bool highlights)
{
    if (amount == 0) {
        return;
    }
    const double strength = (amount / 100.0) * 70.0;
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            cv::Vec3b& p = row[x];
            const double lum =
                (0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2]) / 255.0;
            const double weight =
                highlights ? lum * lum : (1.0 - lum) * (1.0 - lum);
            const double delta = strength * weight;
            for (int c = 0; c < 3; c++) {
                p[c] = cv::saturate_cast<uchar>(p[c] + delta);
            }
        }
    }
}

void apply_scurve(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    cv::Mat lut(1, 256, CV_8UC1);
    uchar* data = lut.ptr<uchar>();
    for (int i = 0; i < 256; i++) {
        const double x = i / 255.0;
        const double smooth = x * x * (3.0 - 2.0 * x);
        const double out = x * (1.0 - amount) + smooth * amount;
        data[i] = cv::saturate_cast<uchar>(out * 255.0 + 0.5);
    }
    cv::LUT(image, lut, image);
}

void apply_fade(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    cv::Mat lut(1, 256, CV_8UC1);
    uchar* data = lut.ptr<uchar>();
    for (int i = 0; i < 256; i++) {
        const double x = i / 255.0;
        const double curved = x * 0.85 + 0.12;
        const double out = x * (1.0 - amount) + curved * amount;
        data[i] = cv::saturate_cast<uchar>(out * 255.0 + 0.5);
    }
    cv::LUT(image, lut, image);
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

void apply_sepia(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    const cv::Matx33f kernel(0.131f, 0.534f, 0.272f,
                             0.168f, 0.686f, 0.349f,
                             0.189f, 0.769f, 0.393f);
    cv::Mat sepia_image;
    cv::transform(image, sepia_image, kernel);
    cv::addWeighted(image, 1.0 - amount, sepia_image, amount, 0.0, image);
}

void apply_duotone(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    const cv::Vec3d dark(70.0, 30.0, 45.0);
    const cv::Vec3d bright(235.0, 240.0, 215.0);
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            cv::Vec3b& p = row[x];
            const double t =
                (0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2]) / 255.0;
            for (int c = 0; c < 3; c++) {
                const double target = dark[c] * (1.0 - t) + bright[c] * t;
                p[c] = cv::saturate_cast<uchar>(p[c] * (1.0 - amount) +
                                                target * amount);
            }
        }
    }
}

void apply_split_tone(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            cv::Vec3b& p = row[x];
            const double t =
                (0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2]) / 255.0;
            const double shadow = (1.0 - t) * amount;
            const double highlight = t * amount;
            const double blue = 40.0 * shadow - 15.0 * highlight;
            const double green = 10.0 * highlight;
            const double red = -20.0 * shadow + 35.0 * highlight;
            p[0] = cv::saturate_cast<uchar>(p[0] + blue);
            p[1] = cv::saturate_cast<uchar>(p[1] + green);
            p[2] = cv::saturate_cast<uchar>(p[2] + red);
        }
    }
}

void apply_cross_process(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    cv::Mat luts[3];
    for (int c = 0; c < 3; c++) {
        luts[c].create(1, 256, CV_8UC1);
        uchar* data = luts[c].ptr<uchar>();
        for (int i = 0; i < 256; i++) {
            const double x = i / 255.0;
            double target = x;
            if (c == 0) {
                target = 0.08 + 0.85 * std::pow(x, 1.35); // blue
            } else if (c == 1) {
                target = std::pow(x, 1.10); // green
            } else {
                target = std::pow(x, 0.80); // red
            }
            const double out = x * (1.0 - amount) + target * amount;
            data[i] = cv::saturate_cast<uchar>(out * 255.0 + 0.5);
        }
    }
    cv::Mat channels[3];
    cv::split(image, channels);
    for (int c = 0; c < 3; c++) {
        cv::LUT(channels[c], luts[c], channels[c]);
    }
    cv::merge(channels, 3, image);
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

void apply_blur(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double scale = std::max(image.cols, image.rows);
    const double sigma = std::max(0.1, (clamped / 100.0) * 0.01 * scale);
    cv::GaussianBlur(image, image, cv::Size(0, 0), sigma);
}

void apply_box_blur(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double scale = std::max(image.cols, image.rows);
    int size = 3 + (int)((clamped / 100.0) * 0.02 * scale);
    if (size % 2 == 0) {
        size++;
    }
    size = std::max(3, size);
    cv::blur(image, image, cv::Size(size, size));
}

void apply_motion_blur(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double scale = std::max(image.cols, image.rows);
    int length = 3 + (int)((clamped / 100.0) * 0.04 * scale);
    if (length % 2 == 0) {
        length++;
    }
    length = std::max(3, length);
    cv::Mat kernel(1, length, CV_32F, cv::Scalar(1.0f / length));
    cv::filter2D(image, image, -1, kernel, cv::Point(-1, -1), 0.0,
                 cv::BORDER_REPLICATE);
}

void apply_radial_blur(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double strength = (clamped / 100.0) * 0.12;
    const int samples = 5;
    const cv::Mat source = image.clone();
    const double cx = (image.cols - 1) * 0.5;
    const double cy = (image.rows - 1) * 0.5;
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            const double dx = x - cx;
            const double dy = y - cy;
            double sum[3] = {0.0, 0.0, 0.0};
            for (int i = 0; i < samples; i++) {
                const double t = (double)i / (samples - 1);
                const double factor = 1.0 - strength * t;
                const int sx = std::clamp(
                    (int)std::lround(cx + dx * factor), 0, image.cols - 1);
                const int sy = std::clamp(
                    (int)std::lround(cy + dy * factor), 0, image.rows - 1);
                const cv::Vec3b p = source.at<cv::Vec3b>(sy, sx);
                sum[0] += p[0];
                sum[1] += p[1];
                sum[2] += p[2];
            }
            for (int c = 0; c < 3; c++) {
                row[x][c] = cv::saturate_cast<uchar>(sum[c] / samples);
            }
        }
    }
}

void apply_sharpen(cv::Mat& image, int amount)
{
    const int clamped = std::clamp(amount, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double scale = std::max(image.cols, image.rows);
    const double sigma = std::max(0.5, 0.002 * scale);
    cv::Mat blurred;
    cv::GaussianBlur(image, blurred, cv::Size(0, 0), sigma);
    const double weight = (clamped / 100.0) * 1.5;
    cv::addWeighted(image, 1.0 + weight, blurred, -weight, 0.0, image);
}

void apply_vignette(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    const double cx = (image.cols - 1) * 0.5;
    const double cy = (image.rows - 1) * 0.5;
    const double max_r2 = cx * cx + cy * cy;
    if (max_r2 <= 0.0) {
        return;
    }
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        const double dy = y - cy;
        for (int x = 0; x < image.cols; x++) {
            const double dx = x - cx;
            const double factor =
                1.0 - amount * ((dx * dx + dy * dy) / max_r2);
            for (int c = 0; c < 3; c++) {
                row[x][c] =
                    cv::saturate_cast<unsigned char>(row[x][c] * factor);
            }
        }
    }
}

void apply_light_leak(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    const double lx = 0.82;
    const double ly = 0.12;
    const double radius = 0.85;
    const double leak_b = 70.0;
    const double leak_g = 145.0;
    const double leak_r = 255.0;
    for (int y = 0; y < image.rows; y++) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        const double v = image.rows > 1 ? (double)y / (image.rows - 1) : 0.0;
        for (int x = 0; x < image.cols; x++) {
            const double u =
                image.cols > 1 ? (double)x / (image.cols - 1) : 0.0;
            const double dist =
                std::sqrt((u - lx) * (u - lx) + (v - ly) * (v - ly));
            double t = std::max(0.0, 1.0 - dist / radius);
            t = t * t * amount;
            const double lb = leak_b * t;
            const double lg = leak_g * t;
            const double lr = leak_r * t;
            const double ch[3] = {lb, lg, lr};
            for (int c = 0; c < 3; c++) {
                const double original = row[x][c];
                const double screened =
                    255.0 - (255.0 - original) * (255.0 - ch[c]) / 255.0;
                row[x][c] = cv::saturate_cast<uchar>(screened);
            }
        }
    }
}

void apply_bloom(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    cv::Mat gray;
    cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    cv::Mat mask;
    cv::threshold(gray, mask, 180, 255, cv::THRESH_BINARY);
    if (cv::countNonZero(mask) == 0) {
        return;
    }
    cv::Mat bright;
    image.copyTo(bright, mask);
    const double scale = std::max(image.cols, image.rows);
    const double sigma = std::max(1.0, 0.01 * scale);
    cv::GaussianBlur(bright, bright, cv::Size(0, 0), sigma);
    const double weight = (clamped / 100.0) * 0.8;
    cv::Mat result;
    cv::addWeighted(image, 1.0, bright, weight, 0.0, result);
    image = result;
}

void apply_chromatic_aberration(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double shift = (clamped / 100.0) * 0.03;
    cv::Mat channels[3];
    cv::split(image, channels);
    const cv::Point2f center((image.cols - 1) * 0.5f,
                             (image.rows - 1) * 0.5f);
    const cv::Mat red_matrix =
        cv::getRotationMatrix2D(center, 0.0, 1.0 + shift);
    const cv::Mat blue_matrix =
        cv::getRotationMatrix2D(center, 0.0, 1.0 - shift);
    cv::Mat warped_red;
    cv::Mat warped_blue;
    cv::warpAffine(channels[2], warped_red, red_matrix, image.size(),
                   cv::INTER_LINEAR, cv::BORDER_REPLICATE);
    cv::warpAffine(channels[0], warped_blue, blue_matrix, image.size(),
                   cv::INTER_LINEAR, cv::BORDER_REPLICATE);
    channels[2] = warped_red;
    channels[0] = warped_blue;
    cv::merge(channels, 3, image);
}

void apply_crt(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const double amount = clamped / 100.0;
    const double odd_factor = 1.0 - 0.45 * amount;
    for (int y = 1; y < image.rows; y += 2) {
        cv::Vec3b* row = image.ptr<cv::Vec3b>(y);
        for (int x = 0; x < image.cols; x++) {
            for (int c = 0; c < 3; c++) {
                row[x][c] =
                    cv::saturate_cast<uchar>(row[x][c] * odd_factor);
            }
        }
    }
    apply_vignette(image, (int)std::lround(clamped * 0.35));
}

void apply_glitch(cv::Mat& image, int strength)
{
    const int clamped = std::clamp(strength, 0, 100);
    if (clamped <= 0) {
        return;
    }
    const int bands = 28;
    for (int band = 0; band < bands; band++) {
        const int y0 = band * image.rows / bands;
        const int y1 = (band + 1) * image.rows / bands;
        if (y1 <= y0) {
            continue;
        }
        const double selector = pixel_noise(band, 777);
        if (selector < 0.55) {
            continue;
        }
        const double raw = (pixel_noise(band, 999) - 0.5) * 2.0;
        const int shift = (int)std::lround(raw * 0.06 * image.cols *
                                           (clamped / 100.0));
        if (shift == 0) {
            continue;
        }
        cv::Mat band_mat = image.rowRange(y0, y1);
        const cv::Mat matrix = (cv::Mat_<double>(2, 3) << 1, 0, shift, 0, 1,
                                0);
        cv::Mat shifted;
        cv::warpAffine(band_mat, shifted, matrix, band_mat.size(),
                       cv::INTER_NEAREST, cv::BORDER_REPLICATE);
        shifted.copyTo(band_mat);
    }
}

void apply_text(cv::Mat& image, const filters::Text& text)
{
    if (text.text.empty()) {
        return;
    }
    const int font = cv::FONT_HERSHEY_SIMPLEX;
    const double target_height =
        std::max(1.0, image.rows *
                          (std::clamp(text.size, 1, 100) / 100.0));
    int baseline = 0;
    const cv::Size reference =
        cv::getTextSize(text.text, font, 1.0, 1, &baseline);
    double scale =
        target_height / std::max(1, reference.height);
    scale = std::max(0.05, scale);
    const int thickness =
        std::max(1, (int)std::lround(scale * 1.5));
    const cv::Size box =
        cv::getTextSize(text.text, font, scale, thickness, &baseline);
    const double center_x =
        std::clamp(text.horizontal, 0, 100) / 100.0 * image.cols;
    const double center_y =
        std::clamp(text.vertical, 0, 100) / 100.0 * image.rows;
    const int x = (int)std::lround(center_x - box.width * 0.5);
    const int y = (int)std::lround(center_y + box.height * 0.5);
    const int gray = (int)std::lround(
        std::clamp(text.shade, 0, 100) * 255.0 / 100.0);
    cv::putText(image, text.text, cv::Point(x, y), font, scale,
                cv::Scalar(gray, gray, gray), thickness, cv::LINE_AA);
}

void fill_inner_corner(cv::Mat& image, int rect_x, int rect_y, int rect_w,
                       int rect_h, int radius, bool right, bool bottom,
                       uchar shade)
{
    if (radius <= 0) {
        return;
    }
    const int origin_x = right ? rect_x + rect_w - 1 : rect_x;
    const int origin_y = bottom ? rect_y + rect_h - 1 : rect_y;
    const int step_x = right ? -1 : 1;
    const int step_y = bottom ? -1 : 1;
    const double radius_sq = (double)radius * radius;
    const cv::Vec3b fill(shade, shade, shade);
    for (int iy = 0; iy < radius; ++iy) {
        const int py = origin_y + step_y * iy;
        if (py < 0 || py >= image.rows) {
            continue;
        }
        cv::Vec3b* row = image.ptr<cv::Vec3b>(py);
        const double dy = radius - (iy + 0.5);
        for (int ix = 0; ix < radius; ++ix) {
            const int px = origin_x + step_x * ix;
            if (px < 0 || px >= image.cols) {
                continue;
            }
            const double dx = radius - (ix + 0.5);
            if (dx * dx + dy * dy > radius_sq) {
                row[px] = fill;
            }
        }
    }
}

void apply_border(cv::Mat& image, int width, int shade, int side, int radius)
{
    const int clamped = std::clamp(width, 0, 20);
    const int radius_percent = std::clamp(radius, 0, 100);
    const int original_cols = image.cols;
    const int original_rows = image.rows;
    const int shorter = std::min(original_cols, original_rows);
    const int border = (int)std::lround(shorter * (clamped / 100.0));
    int radius_px =
        (int)std::lround(shorter * 0.5 * (radius_percent / 100.0));
    if (border <= 0 && radius_px <= 0) {
        return;
    }
    radius_px =
        std::min(radius_px, std::min(original_cols, original_rows) / 2);
    const int gray = (int)std::lround(
        std::clamp(shade, 0, 100) * 255.0 / 100.0);
    const cv::Scalar fill(gray, gray, gray);

    int offset_x = 0;
    int offset_y = 0;
    if (border > 0) {
        if (side <= 0) {
            cv::Mat framed;
            cv::copyMakeBorder(image, framed, border, border, border, border,
                               cv::BORDER_CONSTANT, fill);
            image = framed;
            offset_x = border;
            offset_y = border;
        } else {
            const int extra_x = (side == 2 || side == 4) ? border : 0;
            const int extra_y = (side == 1 || side == 3) ? border : 0;
            cv::Mat framed(original_rows + extra_y, original_cols + extra_x,
                           image.type(), fill);
            offset_x = side == 2 ? border : 0;
            offset_y = side == 3 ? border : 0;
            image.copyTo(framed(cv::Rect(offset_x, offset_y, original_cols,
                                         original_rows)));
            image = framed;
        }
    }
    if (radius_px <= 0) {
        return;
    }

    bool top_left = false;
    bool top_right = false;
    bool bottom_left = false;
    bool bottom_right = false;
    switch (side) {
        case 0:
            top_left = top_right = bottom_left = bottom_right = true;
            break;
        case 1:
            bottom_left = bottom_right = true;
            break;
        case 2:
            top_left = bottom_left = true;
            break;
        case 3:
            top_left = top_right = true;
            break;
        case 4:
            top_right = bottom_right = true;
            break;
        default:
            break;
    }
    const uchar shade_byte = static_cast<uchar>(std::clamp(gray, 0, 255));
    if (top_left) {
        fill_inner_corner(image, offset_x, offset_y, original_cols,
                          original_rows, radius_px, false, false, shade_byte);
    }
    if (top_right) {
        fill_inner_corner(image, offset_x, offset_y, original_cols,
                          original_rows, radius_px, true, false, shade_byte);
    }
    if (bottom_left) {
        fill_inner_corner(image, offset_x, offset_y, original_cols,
                          original_rows, radius_px, false, true, shade_byte);
    }
    if (bottom_right) {
        fill_inner_corner(image, offset_x, offset_y, original_cols,
                          original_rows, radius_px, true, true, shade_byte);
    }
}

cv::Mat apply_transform(const cv::Mat& source,
                        const transforms::Transform& transform)
{
    if (transform.is_identity()) {
        return source.clone();
    }
    cv::Mat working = source.clone();

    if (transform.straighten != 0) {
        const cv::Point2f center(working.cols * 0.5f, working.rows * 0.5f);
        cv::Mat rotation =
            cv::getRotationMatrix2D(center, -transform.straighten, 1.0);
        const double abs_cos = std::abs(rotation.at<double>(0, 0));
        const double abs_sin = std::abs(rotation.at<double>(0, 1));
        const int new_w = (int)std::lround(working.rows * abs_sin +
                                           working.cols * abs_cos);
        const int new_h = (int)std::lround(working.rows * abs_cos +
                                           working.cols * abs_sin);
        rotation.at<double>(0, 2) += new_w * 0.5 - center.x;
        rotation.at<double>(1, 2) += new_h * 0.5 - center.y;
        cv::Mat straightened;
        cv::warpAffine(working, straightened, rotation,
                       cv::Size(std::max(1, new_w), std::max(1, new_h)),
                       cv::INTER_LINEAR, cv::BORDER_REPLICATE);
        working = straightened;
    }

    int rotation_degrees = ((transform.rotation % 360) + 360) % 360;
    if (rotation_degrees == 90) {
        cv::Mat rotated;
        cv::rotate(working, rotated, cv::ROTATE_90_CLOCKWISE);
        working = rotated;
    } else if (rotation_degrees == 180) {
        cv::Mat rotated;
        cv::rotate(working, rotated, cv::ROTATE_180);
        working = rotated;
    } else if (rotation_degrees == 270) {
        cv::Mat rotated;
        cv::rotate(working, rotated, cv::ROTATE_90_COUNTERCLOCKWISE);
        working = rotated;
    }

    if (transform.flip_h) {
        cv::flip(working, working, 1);
    }
    if (transform.flip_v) {
        cv::flip(working, working, 0);
    }

    const double crop_x = std::clamp(transform.crop_x, 0.0, 1.0);
    const double crop_y = std::clamp(transform.crop_y, 0.0, 1.0);
    const double crop_w = std::clamp(transform.crop_w, 0.0, 1.0);
    const double crop_h = std::clamp(transform.crop_h, 0.0, 1.0);
    if (!(crop_x == 0.0 && crop_y == 0.0 && crop_w == 1.0 &&
          crop_h == 1.0)) {
        const int x = std::clamp(
            (int)std::lround(crop_x * working.cols), 0, working.cols - 1);
        const int y = std::clamp(
            (int)std::lround(crop_y * working.rows), 0, working.rows - 1);
        const int w = std::clamp(
            (int)std::lround(crop_w * working.cols), 1, working.cols - x);
        const int h = std::clamp(
            (int)std::lround(crop_h * working.rows), 1, working.rows - y);
        working = working(cv::Rect(x, y, w, h)).clone();
    }
    return working;
}
} // namespace

bool ImageRenderer::load(const std::string& path, std::string& error)
{
    cv::Mat loaded = cv::imread(path, cv::IMREAD_COLOR);
    if (loaded.empty()) {
        error = "Could not load image: " + path;
        return false;
    }
    original_ = loaded;
    source_path_ = path;
    preview_base_.release();
    preview_transformed_.release();
    preview_cache_width_ = -1;
    preview_cache_height_ = -1;
    preview_transform_valid_ = false;
    return true;
}

cv::Mat ImageRenderer::render(const transforms::Transform& transform,
                              const filters::FilterStack& stack,
                              int max_width, int max_height) const
{
    if (original_.empty()) {
        return {};
    }

    cv::Mat working;
    if (max_width > 0 && max_height > 0) {
        if (preview_cache_width_ != max_width ||
            preview_cache_height_ != max_height ||
            preview_base_.empty()) {
            const double scale =
                std::min((double)max_width / original_.cols,
                         (double)max_height / original_.rows);
            if (scale < 1.0) {
                const int width = std::max(1, (int)(original_.cols * scale));
                const int height = std::max(1, (int)(original_.rows * scale));
                cv::resize(original_, preview_base_, cv::Size(width, height),
                           0, 0, cv::INTER_AREA);
            } else {
                preview_base_ = original_.clone();
            }
            preview_cache_width_ = max_width;
            preview_cache_height_ = max_height;
            preview_transform_valid_ = false;
        }
        if (!preview_transform_valid_ ||
            preview_transform_ != transform) {
            preview_transformed_ = apply_transform(preview_base_, transform);
            preview_transform_ = transform;
            preview_transform_valid_ = true;
        }
        working = preview_transformed_.clone();
    } else {
        working = apply_transform(original_, transform);
    }

    // Apply enabled stack items in order; OpenCV stores BGR (0=blue, 1=green,
    // 2=red).
    for (const filters::FilterEntry& item : stack) {
        if (!item.enabled) {
            continue;
        }
        std::visit([&working](const auto& f) {
            using T = std::decay_t<decltype(f)>;
            if constexpr (std::is_same_v<T, filters::RedGain>) {
                apply_channel_gain(working, 2, f.percent / 100.0);
            } else if constexpr (std::is_same_v<T, filters::GreenGain>) {
                apply_channel_gain(working, 1, f.percent / 100.0);
            } else if constexpr (std::is_same_v<T, filters::BlueGain>) {
                apply_channel_gain(working, 0, f.percent / 100.0);
            } else if constexpr (std::is_same_v<T, filters::Brightness>) {
                apply_brightness(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Contrast>) {
                apply_contrast(working, f.percent);
            } else if constexpr (std::is_same_v<T, filters::Saturation>) {
                apply_saturation(working, f.percent);
            } else if constexpr (std::is_same_v<T, filters::Temperature>) {
                apply_temperature(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Hue>) {
                apply_hue(working, f.degrees);
            } else if constexpr (std::is_same_v<T, filters::Tint>) {
                apply_tint(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Exposure>) {
                apply_exposure(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Gamma>) {
                apply_gamma(working, f.percent);
            } else if constexpr (std::is_same_v<T, filters::Highlights>) {
                apply_tonal_range(working, f.amount, true);
            } else if constexpr (std::is_same_v<T, filters::Shadows>) {
                apply_tonal_range(working, f.amount, false);
            } else if constexpr (std::is_same_v<T, filters::SCurve>) {
                apply_scurve(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Fade>) {
                apply_fade(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Grayscale>) {
                apply_grayscale(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Sepia>) {
                apply_sepia(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Duotone>) {
                apply_duotone(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::SplitTone>) {
                apply_split_tone(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::CrossProcess>) {
                apply_cross_process(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Noise>) {
                apply_noise(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Blur>) {
                apply_blur(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::BoxBlur>) {
                apply_box_blur(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::MotionBlur>) {
                apply_motion_blur(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::RadialBlur>) {
                apply_radial_blur(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Sharpen>) {
                apply_sharpen(working, f.amount);
            } else if constexpr (std::is_same_v<T, filters::Vignette>) {
                apply_vignette(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::LightLeak>) {
                apply_light_leak(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Bloom>) {
                apply_bloom(working, f.strength);
            } else if constexpr (std::is_same_v<T,
                                                 filters::ChromaticAberration>) {
                apply_chromatic_aberration(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Crt>) {
                apply_crt(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Glitch>) {
                apply_glitch(working, f.strength);
            } else if constexpr (std::is_same_v<T, filters::Border>) {
                apply_border(working, f.width, f.shade, f.side, f.radius);
            } else {
                apply_text(working, f);
            }
        }, item.filter);
    }

    return working;
}

bool ImageRenderer::save_image(const std::string& path,
                               const transforms::Transform& transform,
                               const filters::FilterStack& stack,
                               int quality) const
{
    const cv::Mat image = render(transform, stack);
    if (image.empty()) {
        return false;
    }
    std::vector<int> params;
    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        for (char& c : extension) {
            c = static_cast<char>(std::tolower((unsigned char)c));
        }
    }
    const int clamped_quality = std::clamp(quality, 1, 100);
    if (extension == ".jpg" || extension == ".jpeg") {
        params = {cv::IMWRITE_JPEG_QUALITY, clamped_quality};
    } else if (extension == ".webp") {
        params = {cv::IMWRITE_WEBP_QUALITY, clamped_quality};
    }
    return cv::imwrite(path, image, params);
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
