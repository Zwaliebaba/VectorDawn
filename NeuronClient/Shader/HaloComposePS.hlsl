// The picture on its way to the screen, with the halo of its lights added (ADR-049).

Texture2D<float4> g_picture : register(t0);
Texture2D<float4> g_halo : register(t1);
SamplerState g_smooth : register(s0);

// By eye, from pictures: a halo that is seen, and does not hide what stands before the light.
static const float HALO_STRENGTH = 0.4f;

// The pale core of a wide light (ADR-049): how strong a halo has to lie on a light for its core to begin,
// and to be whole. The middle of a strip has more halo the more pixels it is wide, up to about 4.1.
// Green is also the color of lines, and begins where a line is some 48 pixels wide, which is one of 12 cm
// at two and a half meters. Amber and cyan are never lines.
static const float2 CORE_HALO = float2(2.0f, 3.5f);
static const float2 CORE_HALO_GREEN = float2(3.65f, 4.15f);
// Green against the brightest channel, below which a light has no core. Red has 0.01 of it and violet 0.15,
// amber 0.5 and cyan 0.58.
static const float2 CORE_HUE = float2(0.25f, 0.4f);
// A core is its own color overexposed by this much, and then this much of the way to white.
static const float CORE_EXPOSURE = 1.5f;
static const float CORE_WHITE = 0.35f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float2 spot : TEXCOORD;
};

// How much of a pale core a pixel of the picture has, by its color and by the halo that lies on it.
float CoreOf(float4 _seen, float3 _halo)
{
  float brightest = max(max(_seen.r, _seen.g), max(_seen.b, 0.0001f));
  float dimmest = min(min(_seen.r, _seen.g), _seen.b);
  // White is a misprint's, which is weak and stays so.
  [branch] if (_seen.a <= 0.0f || dimmest >= brightest * 0.5f)
  {
    return 0.0f;
  }
  float2 needed = _seen.g >= brightest ? CORE_HALO_GREEN : CORE_HALO;
  float wide = smoothstep(needed.x, needed.y, max(max(_halo.r, _halo.g), _halo.b));
  return wide * smoothstep(CORE_HUE.x, CORE_HUE.y, _seen.g / brightest) * _seen.a;
}

float4 main(PixelInput _input) : SV_Target
{
  // One pixel of the picture for one of the screen, so there is nothing to blend.
  float4 seen = g_picture.Load(int3(_input.clipPosition.xy, 0));
  float3 halo = g_halo.SampleLevel(g_smooth, _input.spot, 0.0f).rgb;
  // The light itself keeps its color. More of the same on top of it would turn amber into yellow, and green too.
  float around = 1.0f - seen.a;
  float3 color = seen.rgb + halo * (HALO_STRENGTH * around);
  float core = CoreOf(seen, halo);
  [branch] if (core > 0.0f)
  {
    color = 1.0f - pow(1.0f - saturate(color), 1.0f + CORE_EXPOSURE * core);
    color = lerp(color, float3(1.0f, 1.0f, 1.0f), CORE_WHITE * core);
  }
  return float4(color, 1.0f);
}
