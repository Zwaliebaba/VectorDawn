// The overlay pipeline's pixel stage (ADR-022, ADR-050): the vertex color, as much of it as the icon says there is here.

// One channel, from none of the triangle's color to all of it. A layer for each icon.
Texture2DArray<float> g_icons : register(t0);
SamplerState g_smooth : register(s0);

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float4 color : COLOR;
  float3 iconPoint : TEXCOORD; // across, down, and the layer; a layer below zero is no icon
};

float4 main(PixelInput _input) : SV_Target
{
  // Sampled either way, so that the mip is chosen from whole neighborhoods of pixels and not inside a branch.
  float amount = g_icons.Sample(g_smooth, float3(_input.iconPoint.xy, max(_input.iconPoint.z, 0.0f)));
  amount = _input.iconPoint.z < 0.0f ? 1.0f : amount;
  // Vertex colors are authored as sRGB and blended in linear light. The render target encodes on write.
  // How opaque a color is was never encoded, and only that is scaled by the icon.
  return float4(pow(abs(_input.color.rgb), 2.2f), _input.color.a * amount);
}
