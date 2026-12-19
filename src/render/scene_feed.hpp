#pragma once

// the scene feedback texture holds the picture in the original title-safe
// rectangle; panels sample the active picture, not the padding (logical pixels)
inline constexpr float scene_feed_width = 640.0f;
inline constexpr float scene_feed_height = 480.0f;
inline constexpr float scene_feed_rect[4] = {32.0f, 16.0f, 576.0f, 448.0f};
