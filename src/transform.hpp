#pragma once

namespace transforms
{

// Non-destructive geometry applied to the source before the filter stack.
// Crop coordinates are normalized (0..1) in the transformed image.
struct Transform
{
    int rotation = 0;      // clockwise degrees: 0, 90, 180, 270
    bool flip_h = false;
    bool flip_v = false;
    int straighten = 0;    // degrees, -45..45
    double crop_x = 0.0;
    double crop_y = 0.0;
    double crop_w = 1.0;
    double crop_h = 1.0;

    bool operator==(const Transform& other) const
    {
        return rotation == other.rotation && flip_h == other.flip_h &&
               flip_v == other.flip_v && straighten == other.straighten &&
               crop_x == other.crop_x && crop_y == other.crop_y &&
               crop_w == other.crop_w && crop_h == other.crop_h;
    }
    bool operator!=(const Transform& other) const
    {
        return !(*this == other);
    }
    bool is_identity() const
    {
        return rotation == 0 && !flip_h && !flip_v && straighten == 0 &&
               crop_x == 0.0 && crop_y == 0.0 && crop_w == 1.0 &&
               crop_h == 1.0;
    }
};

} // namespace transforms
