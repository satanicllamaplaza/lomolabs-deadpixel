#pragma once

#include <opencv2/core.hpp>
#include <string>
#include <vector>

#include "filter_stack.hpp"

// Owns the immutable source image and produces adjusted copies on demand.
// No terminal or UI code belongs here.
class ImageRenderer
{
public:
    bool load(const std::string& path, std::string& error);
    bool empty() const { return original_.empty(); }
    const std::string& source_path() const { return source_path_; }
    int width() const { return original_.cols; }
    int height() const { return original_.rows; }

    // Returns an adjusted BGR image. When max_width/max_height are > 0 the
    // source is downscaled first for fast live preview. Filters are applied
    // sequentially in stack order.
    cv::Mat render(const filters::FilterStack& stack,
                   int max_width = 0, int max_height = 0) const;

    bool save_png(const std::string& path,
                  const filters::FilterStack& stack) const;

    static bool encode_png(const cv::Mat& image, std::vector<unsigned char>& out);

private:
    cv::Mat original_; // BGR 8-bit, never modified after load
    std::string source_path_;
};
