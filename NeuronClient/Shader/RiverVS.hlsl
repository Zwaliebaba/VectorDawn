// The river's vertex stage (ADR-106). Its surface is facets that know how the water runs through them. Here their
// corners rise and sink: rings that go out from where the great fall lands, and a chop that grows with the current.
// A corner works out its whole triangle, for the way the facet faces.
// The constant buffers are declared in both stages, because Shader/ holds no include files.

// Neuron::PointLight, field for field, and Neuron::MAX_POINT_LIGHTS.
struct FightLight
{
  float3 place;
  float reach;
  float3 color;
  float unused;
};

static const uint MOST_FIGHT_LIGHTS = 12;
static const uint MOST_SHADES = 12; // Neuron::MAX_GROUND_SHADES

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
  row_major float4x4 g_worldToStillShadow;
  row_major float4x4 g_worldToMovingShadow;
  float2 g_stillShadowTexel;
  float2 g_movingShadowTexel;
  float2 g_groundLightFirst;
  float g_groundLightPerMeter;
  uint g_groundLightBlocks;
  FightLight g_fightLights[MOST_FIGHT_LIGHTS];
  float3 g_zenithColor;
  uint g_fightLightCount;
  float4 g_shades[MOST_SHADES]; // Neuron::GroundShade: the middle of a ball, and its radius
  uint g_shadeCount;
};

// Neuron::RiverPipeline's constants, field for field.
cbuffer River : register(b1)
{
  float g_seconds;
  uint g_fallCount;
  float g_cliffTop; // how high the rock behind the falls reaches
  float g_unused4;
};

// Neuron::RiverCorner, field for field.
struct Corner
{
  float3 place; // at the height the water stands at
  float deep;   // how deep it looks, and nothing under the bank
  float2 flow;  // along X and Z, in meters a second
  float foam;   // how much of it there is
  float unused;
};

StructuredBuffer<Corner> g_corners : register(t2);
StructuredBuffer<uint> g_triangles : register(t3); // three numbers of corners each

// Neuron::Cascade, field for field: the falls that stand behind the pool. The first is the great one.
struct Fall
{
  float3 lip;
  float halfWidth;
  float2 along;
  float2 outward;
  float run;
  float foot;
  float pool;
  float hasPool;
  float scale;
};

StructuredBuffer<Fall> g_falls : register(t4);

struct VertexOutput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float3 normal : NORMAL;
  nointerpolation float pick : PICK; // by chance, from 0 to 1, for each facet
  float2 flow : FLOW;
  float deep : DEEP;
  float foam : FOAM;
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

// How far the water stands over or under its level at a place.
float Wave(Corner _corner)
{
  float2 place = _corner.place.xz;
  float rings = 0.0f;
  if (g_fallCount > 0u)
  {
    Fall fall = g_falls[0];
    float2 from = place - fall.lip.xz - fall.outward * fall.run;
    float away = length(float2(max(abs(dot(from, fall.along)) - fall.halfWidth, 0.0f), dot(from, fall.outward)));
    rings = (0.20f * exp(-away / 5.0f) + 0.035f * exp(-away / 22.0f)) * sin(away * 1.9f - g_seconds * 4.2f + 1.3f * Noise(place * 0.35f)) +
            0.012f * exp(-away / 40.0f) * sin(away * 4.1f - g_seconds * 6.4f);
  }
  float chop = Noise(place * 0.9f + float2(g_seconds * 0.9f, -g_seconds * 0.6f)) +
               Noise(place * 0.9f - float2(g_seconds * 0.7f, -g_seconds * 0.8f) + 31.0f) - 1.0f;
  // At the bank it is still, so that it does not leave the ground bare.
  return (rings + chop * (0.05f + 0.035f * min(length(_corner.flow), 4.0f))) * saturate(_corner.deep * 6.0f + 0.15f);
}

VertexOutput main(uint _vertex : SV_VertexID)
{
  uint first = _vertex / 3u * 3u;
  Corner corners[3];
  float3 places[3];
  for (uint index = 0u; index < 3u; ++index)
  {
    corners[index] = g_corners[g_triangles[first + index]];
    places[index] = corners[index].place;
    places[index].y += Wave(corners[index]);
  }
  float3 normal = normalize(cross(places[1] - places[0], places[2] - places[0]));
  uint own = _vertex % 3u;

  VertexOutput result;
  result.clipPosition = mul(float4(places[own], 1.0f), g_viewProjection);
  result.worldPosition = places[own];
  result.normal = normal.y < 0.0f ? -normal : normal;
  result.pick = Chance(int(_vertex / 3u), 17);
  result.flow = corners[own].flow;
  result.deep = corners[own].deep;
  result.foam = corners[own].foam;
  return result;
}
