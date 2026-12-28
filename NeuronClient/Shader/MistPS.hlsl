// The pixel stage of the mist at the foot of a fall (ADR-105): soft at every edge, and drifting.
// It is water in the air and gives no light of its own: it takes the color of the sky and the sun, and with the sun
// behind the eye it holds a rainbow. The color is multiplied by the cover already, so that the bow adds light.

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

// Neuron::Cascade, the time and what is drawn of it, field for field.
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
  float g_scale;    // how large its pieces are; one for a fall about nine meters wide
  float g_seconds;
  uint g_columns; // of a sheet
  uint g_part;    // which of the pieces below this draw is
};

static const float THICKEST = 0.52f; // the cover of one sheet in its middle, at its thickest moment
static const float BOW_STRENGTH = 0.55f;
static const float SOFT_OVER_WATER_METERS = 1.2f;
// Nearer the eye than this it thins, so that nobody walks into a wall of it.
static const float THINS_AT_METERS = 9.0f;

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float2 corner : CORNER;
  nointerpolation float seed : SEED;
  nointerpolation float strength : STRENGTH;
};

// A number from 0 to 1 that looks drawn by chance, the same for the same cell.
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

float Band(float _degrees, float _middle, float _wide)
{
  float off = (_degrees - _middle) / _wide;
  return exp(-off * off);
}

// Drops throw the sun back at about 42 degrees around the point opposite it, red outermost, and again, weakly and
// the other way around, at about 51. Inside the first bow it is a little lighter.
float3 Rainbow(float3 _ray)
{
  float away = degrees(acos(clamp(dot(_ray, -g_towardSun), -1.0f, 1.0f)));
  float3 first = float3(Band(away, 42.6f, 0.75f) + 0.35f * Band(away, 39.9f, 0.5f), Band(away, 41.5f, 0.75f), Band(away, 40.4f, 0.8f));
  float3 second = float3(Band(away, 50.4f, 1.0f), Band(away, 51.8f, 1.0f), Band(away, 53.2f, 1.0f));
  return first + second * 0.22f + 0.10f * step(away, 40.4f);
}

float4 main(PixelInput _input) : SV_Target
{
  float soft = saturate(1.0f - dot(_input.corner, _input.corner));
  float2 at = _input.corner * 1.3f + _input.seed * 57.0f;
  float drift = Noise(at + g_seconds * 0.12f) * 0.65f + Noise(at * 2.3f + 11.0f - g_seconds * 0.17f) * 0.35f;
  float3 fromEye = _input.worldPosition - g_cameraPosition;
  float distanceMeters = max(length(fromEye), 0.01f);
  float standsOn = max(g_foot, g_hasPool != 0.0f ? g_pool : g_foot);
  float cover = THICKEST * soft * soft * saturate(drift * 1.9f - 0.3f) * _input.strength *
                saturate((_input.worldPosition.y - standsOn) / SOFT_OVER_WATER_METERS) * saturate((distanceMeters - 1.5f) / THINS_AT_METERS);

  float3 color = lerp(g_skyColor + g_sunColor * 0.50f, g_fogColor, 1.0f - exp(-distanceMeters * g_fogPerMeter));
  return float4((color + Rainbow(fromEye / distanceMeters) * BOW_STRENGTH) * cover, cover);
}
