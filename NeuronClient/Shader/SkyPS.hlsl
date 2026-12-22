// The sky pipeline's pixel stage (ADR-047): deep blue above, pale at the horizon, and clouds lit from the
// side the sun is on. The clouds are noise on a flat layer overhead, so they need no texture and stand still.

cbuffer Sky : register(b0)
{
  float3 g_forward;
  float g_unused0;
  float3 g_right;
  float g_unused1;
  float3 g_up;
  float g_unused2;
  float3 g_towardSun;
  float g_unused3;
  float3 g_horizonColor;
  float g_unused4;
  float3 g_zenithColor;
  float g_unused5;
  float3 g_cloudLitColor;
  float g_unused6;
  float3 g_cloudShadeColor;
  float g_unused7;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 ray : RAY;
};

// The gradient reaches its deepest at this height of the ray, 0 at the horizon and 1 overhead.
static const float GRADIENT_TOP = 0.75f;
static const float GRADIENT_CURVE = 0.55f;
// The layer is bent toward the horizon by this much, so that clouds crowd there and do not shrink to nothing.
static const float LAYER_BEND = 0.12f;
static const float CLOUDS_PER_LAYER = 0.9f;
// Which part of the noise is overhead at the start. Picked for the clouds it puts over the hub.
static const float2 LAYER_START = float2(11.0f, 4.0f);
// Noise below the first is clear sky, and above the second a cloud's body.
static const float CLEAR_BELOW = 0.52f;
static const float BODY_ABOVE = 0.70f;
static const float CLOUD_COVER = 0.92f;
// How far toward the sun a cloud is felt for thickness, and how strongly the difference lights it.
static const float LIGHT_STEP = 0.22f;
static const float LIGHT_CONTRAST = 3.0f;
static const float LIGHT_MIDDLE = 0.62f;

// A number from 0 to 1 that looks drawn by chance for each whole point.
float Chance(float2 _point)
{
  float3 mixed = frac(float3(_point.xyx) * 0.1031f);
  mixed += dot(mixed, mixed.yzx + 33.33f);
  return frac((mixed.x + mixed.y) * mixed.z);
}

float Noise(float2 _point)
{
  float2 corner = floor(_point);
  float2 share = frac(_point);
  share = share * share * (3.0f - 2.0f * share);
  float low = lerp(Chance(corner), Chance(corner + float2(1.0f, 0.0f)), share.x);
  float high = lerp(Chance(corner + float2(0.0f, 1.0f)), Chance(corner + float2(1.0f, 1.0f)), share.x);
  return lerp(low, high, share.y);
}

// How thick the clouds are at a point of the layer: five sizes of noise, each half as strong as the last and turned from it.
float Thickness(float2 _point)
{
  float thickness = 0.0f;
  float strength = 0.5f;
  for (int size = 0; size < 5; ++size)
  {
    thickness += strength * Noise(_point);
    _point = float2(1.6f * _point.x + 1.2f * _point.y + 7.3f, 1.6f * _point.y - 1.2f * _point.x + 3.1f);
    strength *= 0.5f;
  }
  return thickness;
}

float4 main(PixelInput _input) : SV_Target
{
  float3 ray = normalize(_input.ray);
  float3 color = lerp(g_horizonColor, g_zenithColor, pow(saturate(ray.y / GRADIENT_TOP), GRADIENT_CURVE));

  // Below the horizon there are none, and the first few degrees above it are haze.
  float clear = smoothstep(0.02f, 0.12f, ray.y);
  if (clear > 0.0f)
  {
    float2 at = ray.xz * (CLOUDS_PER_LAYER / (ray.y + LAYER_BEND)) + LAYER_START;
    float thickness = Thickness(at);
    float cover = smoothstep(CLEAR_BELOW, BODY_ABOVE, thickness) * clear * CLOUD_COVER;
    if (cover > 0.0f)
    {
      // Thinner toward the sun than here is a side the sun reaches.
      float towardSun = Thickness(at + g_towardSun.xz * LIGHT_STEP);
      float lit = saturate(LIGHT_MIDDLE + (thickness - towardSun) * LIGHT_CONTRAST);
      color = lerp(color, lerp(g_cloudShadeColor, g_cloudLitColor, lit), cover);
    }
  }
  // No part of the sky is a light with a halo (ADR-049).
  return float4(color, 0.0f);
}
