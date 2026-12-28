// The pixel stage of the mist at the foot of a fall (ADR-100): thin, soft at every edge, drifting up.
// It is water in the air and gives no light of its own: it takes the color of the sky and the sun.

cbuffer Frame : register(b0)
{
  row_major float4x4 g_viewProjection;
  float3 g_cameraPosition;
  float g_fogPerMeter;
  float3 g_towardSun;
  float g_unused0;
  float3 g_sunColor;
  float g_unused1;
  float3 g_skyColor;
  float g_unused2;
  float3 g_groundColor;
  float g_unused3;
  float3 g_fogColor;
  float g_fogEndMeters;
};

// Neuron::Cascade and the time, field for field.
cbuffer Cascade : register(b1)
{
  float3 g_lip; // the middle of the line the water comes over
  float g_halfWidth;
  float2 g_along;   // along that line, as X and Z, of length one
  float2 g_outward; // across it, the way the water goes, of length one
  float g_run;      // how far out from the lip it lands
  float g_foot;     // and how high that is
  float g_pool;     // how high the water stands that it lands in
  float g_hasPool;  // zero when it lands on rock
  float g_scale;    // how large its pieces are; one for a fall a dozen meters wide
  float g_seconds;
};

static const float THICKEST = 0.20f; // the cover of one sheet in its middle
static const float RISES_METERS_PER_SECOND = 0.5f;
static const float SOFT_OVER_WATER_METERS = 0.6f;
// Nearer the eye than this it thins, so that nobody walks into a wall of it.
static const float THINS_AT_METERS = 6.0f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float2 corner : CORNER;
  nointerpolation float seed : SEED;
};

float Chance(int _x, int _y)
{
  uint hash = uint(_x) * 0x9E3779B9u + uint(_y) * 0x85EBCA6Bu + 0x27D4EB2Fu;
  hash ^= hash >> 16;
  hash *= 0x7FEB352Du;
  hash ^= hash >> 15;
  hash *= 0x846CA68Bu;
  hash ^= hash >> 16;
  return float(hash & 0xFFFFu) / 65535.0f;
}

float Noise(float2 _at)
{
  float2 cell = floor(_at);
  float2 within = _at - cell;
  within = within * within * (3.0f - 2.0f * within);
  int2 corner = int2(cell);
  return lerp(lerp(Chance(corner.x, corner.y), Chance(corner.x + 1, corner.y), within.x),
              lerp(Chance(corner.x, corner.y + 1), Chance(corner.x + 1, corner.y + 1), within.x), within.y);
}

float4 main(PixelInput _input) : SV_Target
{
  float soft = saturate(1.0f - dot(_input.corner, _input.corner));
  float2 at = float2(dot(_input.worldPosition.xz, g_along) + _input.seed * 50.0f,
                     _input.worldPosition.y - g_seconds * RISES_METERS_PER_SECOND * g_scale) *
              (0.55f / g_scale);
  float drift = Noise(at) * 0.65f + Noise(at * 2.3f + 11.0f) * 0.35f;
  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float standsOn = max(g_foot, g_hasPool != 0.0f ? g_pool : g_foot);
  float cover = THICKEST * soft * soft * saturate(drift * 1.8f - 0.25f) *
                saturate((_input.worldPosition.y - standsOn) / (SOFT_OVER_WATER_METERS * g_scale)) *
                saturate((distanceMeters - 1.0f) / THINS_AT_METERS);

  float3 color = g_skyColor * 0.75f + g_sunColor * 0.30f;
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  return float4(lerp(color, g_fogColor, fog), cover);
}
