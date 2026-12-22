// One step up of the halo (ADR-049): the wider light, a little weaker, for the blend to add to the narrower.

Texture2D<float4> g_source : register(t0);
SamplerState g_smooth : register(s0);

static const float WIDER_IS_WEAKER = 0.85f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float2 spot : TEXCOORD;
};

float4 main(PixelInput _input) : SV_Target
{
  return float4(g_source.SampleLevel(g_smooth, _input.spot, 0.0f).rgb * WIDER_IS_WEAKER, 1.0f);
}
