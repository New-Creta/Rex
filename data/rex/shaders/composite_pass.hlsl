#include "defines.hlsl"

// This shader simply takes in a set of vertices without transforming them
// and samples a texture on top of them
// This is useful for copying a render target to the backbuffer
// but can be used for other features as well

struct VertexIn
{
  float2 LocalPos : POSITION; // The position of the vertex in local space
  float2 Uv : TEXCOORD0; // The UV of the vertex
};

struct VertexOut
{
  float4 PosH : SV_POSITION;
  float2 Uv : TEXCOORD0;
};

VertexOut VSMain(VertexIn vin)
{
  VertexOut vout;
  
  vout.PosH = float4(vin.LocalPos, 0.0f, 1.0f);
  vout.Uv = vin.Uv;

  return vout;
}

struct PS_INPUT
{
  float4 PosH : SV_POSITION;
  float2 Uv : TEXCOORD0;
};

// Layout must match CompositeMetaData in composite_pass.cpp
cbuffer CompositeMetaData : register(b0, RENDER_PASS_REGISTER_SPACE)
{
  float2 dst_rect_top_left; // in pixels of the destination
  float2 dst_rect_size;     // in pixels of the destination
};

// Must use point filtering, so the source's pixels stay sharp when upscaled
SamplerState default_sampler : register(s0, RENDER_PASS_REGISTER_SPACE);
Texture2D src_texture : register(t0, RENDER_PASS_REGISTER_SPACE);

float4 PSMain(PS_INPUT pin) : SV_Target
{
  // The quad covers the entire destination, the source only covers the dst rect
  float2 pixel_in_rect = pin.PosH.xy - dst_rect_top_left;
  if (any(pixel_in_rect < 0.0f) || any(pixel_in_rect >= dst_rect_size))
  {
    return float4(0.0f, 0.0f, 0.0f, 1.0f);
  }

  // SV_Position sits on the pixel's center, so with a whole number scale
  // every destination pixel lands inside exactly 1 source pixel
  float2 uv = pixel_in_rect / dst_rect_size;
  float4 texture_color = src_texture.Sample(default_sampler, uv);

  return float4(texture_color.rgb, 1.0f);
}


