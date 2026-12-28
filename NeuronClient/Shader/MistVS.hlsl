// The vertex stage of the mist at the foot of a fall (ADR-105): soft sheets that turn to the eye, are born where the
// water lands, and rise, grow and thin.
// The constant buffers are declared in both stages, because Shader/ holds no include files.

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

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float2 corner : CORNER; // from -1 to 1 both ways
  nointerpolation float seed : SEED;
  nointerpolation float strength : STRENGTH; // how much of it is there at this moment of its life
};

static const float TALLEST_METERS = 40.0f;   // a fall taller than this makes no more mist
static const float FAR_FALL_METERS = 60.0f;  // and one taller than this is a landmark, whose mist is seen from far
static const float SHARE_ON_ROCK = 0.35f;    // how high it rises over a ledge, beside over a pool

VertexOutput main(uint _vertex : SV_VertexID, uint _instance : SV_InstanceID)
{
  static const float2 CORNERS[6] = {float2(-1, 1), float2(1, 1), float2(-1, -1), float2(-1, -1), float2(1, 1), float2(1, -1)};
  float2 corner = CORNERS[_vertex];
  int sheet = int(_instance);
  float drop = g_lip.y - g_foot;
  float tall = min(drop, TALLEST_METERS) * (g_hasPool != 0.0f || drop > FAR_FALL_METERS ? 1.0f : SHARE_ON_ROCK);
  float turns = g_seconds / (7.0f + 4.0f * Chance(sheet, 1)) + Chance(sheet, 2);
  int turn = int(floor(turns));
  float share = frac(turns);
  float grown = sqrt(share);
  float radius = (1.6f + (0.10f + 0.10f * Chance(sheet, 3)) * tall * grown) * lerp(1.0f, g_scale, 0.5f);
  float along = (Chance(sheet, turn + 20) * 2.0f - 1.0f) * (g_halfWidth * 0.95f + 0.12f * tall * grown);
  float outward = g_run + (0.6f + 1.4f * Chance(sheet, turn + 21)) * g_scale + tall * 0.30f * share * (0.4f + Chance(sheet, 22));
  float standsOn = max(g_foot, g_hasPool != 0.0f ? g_pool : g_foot);
  float2 level = g_lip.xz + g_along * along + g_outward * outward;
  float3 middle = float3(level.x, standsOn + radius * 0.25f + tall * 0.42f * grown * Chance(sheet, turn + 23), level.y);

  float3 toEye = g_cameraPosition - middle;
  toEye /= max(length(toEye), 0.01f);
  float3 right = cross(float3(0.0f, 1.0f, 0.0f), toEye);
  right /= max(length(right), 0.01f);
  float3 up = cross(toEye, right);

  VertexOutput result;
  result.worldPosition = middle + (right * corner.x + up * corner.y) * radius;
  result.clipPosition = mul(float4(result.worldPosition, 1.0f), g_viewProjection);
  result.corner = corner;
  result.seed = Chance(sheet, turn);
  result.strength = smoothstep(0.0f, 0.12f, share) * (1.0f - share) * (1.0f - share);
  return result;
}
