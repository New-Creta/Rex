#include "defines.hlsl"

// Upscales the source texture onto the destination, keeping its aspect ratio
// The source texture is sampled into the destination quad (the quad this shader runs on)
// started at "dst_rect_top_left", spanning "dst_rect_size".
// Any pixels of the destination quad that outside of this destination rect
// are coloured black, all others are sampled from the source texture

struct VertexIn
{
  float2 LocalPos : POSITION; // The position of the vertex in local space
};

struct VertexOut
{
  float4 PosH : SV_POSITION;
};

VertexOut VSMain(VertexIn vin)
{
  VertexOut vout;

  vout.PosH = float4(vin.LocalPos, 0.0f, 1.0f);

  return vout;
}

struct PixelIn
{
  float4 PixelPos : SV_POSITION;
};

// Every constant buffer takes up 256 bytes anyway
// so we store precalculated values as well, letting the shader multiply instead of divide
// Layout must match UpscaleMetaData in upscale_pass.cpp
cbuffer UpscaleMetaData : register(b0, RENDER_PASS_REGISTER_SPACE)
{
  float2 dst_rect_top_left;        // in pixels of the destination
  float2 dst_rect_size;            // in pixels of the destination
  float2 src_pixels_per_dst_pixel; // src_size / dst_rect_size, so 1 / scale. eg. 0.2 when every source pixel covers 5x5 destination pixels
};

// There is no sampler on purpose, the source is read with Load instead of Sample
// A sampler's filtering is decided by whoever binds it, so this shader would rely on the engine binding a point sampler
// Binding a linear sampler would blur the source's pixels together without any error
// Load reads exactly 1 texel at an integer coordinate, without any filtering
// so nearest neighbour sampling is guaranteed by the shader itself
// This also matches the other shaders emulating the Game Boy, which don't use samplers either
Texture2D src_texture : register(t0, RENDER_PASS_REGISTER_SPACE);

float4 PSMain(PixelIn pin) : SV_Target
{
  // The quad covers the entire destination, the source only covers the dst rect
  float2 pixel_in_rect = pin.PixelPos.xy - dst_rect_top_left;
  if (any(pixel_in_rect < 0.0f) || any(pixel_in_rect >= dst_rect_size))
  {
    return float4(0.0f, 0.0f, 0.0f, 1.0f);
  }

  // Find the source pixel this destination pixel falls in
  // SV_Position sits on the pixel's center, so with a whole number scale
  // every destination pixel lands inside exactly 1 source pixel, never on the edge between 2
  // eg. with a scale of 5, destination pixels 0.5 until 4.5 map to 0.1 until 0.9, so they all read source pixel 0
  // Converting to uint rounds down, which is what turns the position into nearest neighbour sampling
  // The bounds check above guarantees the result is always inside the source
  uint2 src_pixel = uint2(pixel_in_rect * src_pixels_per_dst_pixel);

  // The 3rd component is the mip level, the source only has 1
  float4 texture_color = src_texture.Load(int3(src_pixel, 0));

  return float4(texture_color.rgb, 1.0f);
}
