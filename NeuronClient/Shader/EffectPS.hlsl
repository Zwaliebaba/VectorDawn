// The effect pipeline's pixel stage (ADR-025, ADR-027): the light of the triangle and its cover, as much of
// both as the texture says there is at this point. The blend dims what is behind by the cover and adds the light.

// One channel, from none of the triangle's light to all of it. A layer for each texture.
Texture2DArray<float> g_layers : register(t0);
SamplerState g_smooth : register(s0);

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float4 light : COLOR;
  float3 texturePoint : TEXCOORD; // across, down, and the layer; a layer below zero is no texture
};

float4 main(PixelInput _input) : SV_Target
{
  // Sampled either way, so that the mip is chosen from whole neighborhoods of pixels and not inside a branch.
  float amount = g_layers.Sample(g_smooth, float3(_input.texturePoint.xy, max(_input.texturePoint.z, 0.0f)));
  amount = _input.texturePoint.z < 0.0f ? 1.0f : amount;
  // Already linear light. The render target encodes on write.
  return _input.light * amount;
}
