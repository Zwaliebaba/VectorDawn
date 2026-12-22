// One step down of the halo (ADR-049): a source at half its size. Of the picture it takes only what is a
// light's own color, which is what the picture's alpha says.

cbuffer Halo : register(b0)
{
  float2 g_sourceTexel;
  uint g_sourceIsPicture;
};

Texture2D<float4> g_source : register(t0);
SamplerState g_smooth : register(s0);

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float2 spot : TEXCOORD;
};

float3 LightAt(float2 _spot)
{
  float4 seen = g_source.SampleLevel(g_smooth, _spot, 0.0f);
  return g_sourceIsPicture != 0 ? seen.rgb * seen.a : seen.rgb;
}

float4 main(PixelInput _input) : SV_Target
{
  // Between texels, so that four looks take in four by four of them, weighted one, three, three, one each way.
  // Fewer and a thin strip of light would flicker as it moves across the texels.
  float2 offset = g_sourceTexel * 0.75f;
  float3 light = LightAt(_input.spot + offset * float2(-1.0f, -1.0f)) + LightAt(_input.spot + offset * float2(1.0f, -1.0f)) +
                 LightAt(_input.spot + offset * float2(-1.0f, 1.0f)) + LightAt(_input.spot + offset * float2(1.0f, 1.0f));
  return float4(light * 0.25f, 1.0f);
}
