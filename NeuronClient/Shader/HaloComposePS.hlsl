// The picture on its way to the screen, with the halo of its lights added (ADR-049).

Texture2D<float4> g_picture : register(t0);
Texture2D<float4> g_halo : register(t1);
SamplerState g_smooth : register(s0);

// By eye, from pictures: a halo that is seen, and does not hide what stands before the light.
static const float HALO_STRENGTH = 0.4f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float2 spot : TEXCOORD;
};

float4 main(PixelInput _input) : SV_Target
{
  // One pixel of the picture for one of the screen, so there is nothing to blend.
  float4 seen = g_picture.Load(int3(_input.clipPosition.xy, 0));
  // The light itself keeps its color. More of the same on top of it would turn amber into yellow, and green too.
  float around = 1.0f - seen.a;
  return float4(seen.rgb + g_halo.SampleLevel(g_smooth, _input.spot, 0.0f).rgb * (HALO_STRENGTH * around), 1.0f);
}
