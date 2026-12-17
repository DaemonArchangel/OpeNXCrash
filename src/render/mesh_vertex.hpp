#pragma once
#include <cstdint>

// a vertex as the game draws it: the original's 36-byte layout (FVF 0x152) with the colour as
// R G B A bytes
struct MeshVertex {
    float position[3];
    float normal[3];
    std::uint8_t colour[4];
    float uv[2];
};

static_assert(sizeof(MeshVertex) == 36);
