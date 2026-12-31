#pragma once

#include <opencv2/core.hpp>
#include <string>
#include <vector>

#include "filter_stack.hpp"
#include "transform.hpp"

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

    // Returns an image after applying geometry transform then enabled filters
    // sequentially in stack order. When max_width/max_height are > 0 the
    // source is downscaled for fast live preview.
    cv::Mat render(const transforms::Transform& transform,
                   const filters::FilterStack& stack,
                   int max_width = 0, int max_height = 0) const;

    // quality (1..100) applies to lossy JPEG/WebP output and is ignored for
    // lossless formats.
    bool save_image(const std::string& path,
                    const transforms::Transform& transform,
                    const filters::FilterStack& stack,
                    int quality = 85) const;

    static bool encode_png(const cv::Mat& image, std::vector<unsigned char>& out);

private:
    cv::Mat original_; // BGR 8-bit, never modified after load
    std::string source_path_;
    mutable cv::Mat preview_base_;
    mutable int preview_cache_width_ = -1;
    mutable int preview_cache_height_ = -1;
    mutable cv::Mat preview_transformed_;
    mutable transforms::Transform preview_transform_;
    mutable bool preview_transform_valid_ = false;
};
