// The sea's pixel stage (ADR-107): dark where it is deep and greener where it is not, with the sky and the sun in it, foam
// where a crest breaks, and lines of foam that run up to the shore.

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

// Neuron::SeaPipeline's constants, field for field.
cbuffer Sea : register(b1)
{
  float g_seconds;
  float g_seaHeight;     // of the still sea
  float g_cellMeters;    // the side of a cell nearest to the camera
  uint g_ringCells;      // how many cells a ring is wide
  float2 g_depthFirst;   // where the map of the depth starts, as X and Z
  float g_depthPerMeter; // how many of its places a meter has
  uint g_depthSide;      // and how many a side has
};

StructuredBuffer<float> g_depths : register(t2);

// How deep the still sea is at a place. Past the edge of the map it is as at its edge.
float DepthAt(float2 _place)
{
  float2 at = clamp((_place - g_depthFirst) * g_depthPerMeter, 0.0f, float(g_depthSide) - 1.001f);
  uint2 low = uint2(at);
  float2 within = at - float2(low);
  uint first = low.y * g_depthSide + low.x;
  return lerp(lerp(g_depths[first], g_depths[first + 1u], within.x),
              lerp(g_depths[first + g_depthSide], g_depths[first + g_depthSide + 1u], within.x), within.y);
}

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float3 normal : NORMAL;
  nointerpolation float pick : PICK;
  nointerpolation float gathered : GATHERED;
  nointerpolation float rise : RISE;
};

static const float3 FOAM = float3(0.93f, 0.965f, 0.98f); // as sRGB, and what follows in linear light
static const float3 SHALLOW = float3(0.055f, 0.21f, 0.235f);
static const float3 DEEP = float3(0.012f, 0.050f, 0.095f);
static const float3 THROUGH_CREST = float3(0.010f, 0.095f, 0.10f); // what comes through a crest, which is thin
// How much of each color a meter of water takes away, and from where to where in meters the bed goes out of sight.
static const float3 TAKEN_PER_METER = float3(0.95f, 0.34f, 0.28f);
static const float2 BED_GONE_METERS = float2(3.0f, 8.0f);
static const float WATER_BENDS = 1.33f;
static const float DEEP_METERS = 9.0f;
static const float HIGH_CREST_METERS = 2.6f;
static const float LEAN = 0.10f;           // how far a facet is turned by chance, for waves smaller than it
static const float BREAKS_AT = 0.50f;      // how far the water is pushed together where a crest breaks
static const float SHORE_FOAM_METERS = 3.6f; // how deep it is where the lines of foam start
static const float2 FOAM_SEEN_METERS = float2(900.0f, 2200.0f);
static const float SUN_GLINT_POWER = 520.0f;
static const float SUN_GLINT = 6.0f;
static const float GLITTER_PER_METER = 2.4f;    // how fine the ripples are that break the glint of the sun up near by
static const float GLITTER_LEAN = 0.36f;
static const float GLITTER_SEEN_METERS = 160.0f;

// The two shadow maps (ADR-048): of what never moves, and of the bodies near the camera. Nearer the sun is more.
Texture2D<float> g_stillShadow : register(t0);
Texture2D<float> g_movingShadow : register(t1);
SamplerComparisonState g_shadowSampler : register(s0);

// How far to step off a face before asking the map, in meters: along the normal by as much as the sun
// grazes the face, and toward the sun. A few texels of each map, or a lit face would shade itself.
static const float3 STILL_SHADOW_STEP = float3(0.14f, 0.02f, 0.05f);
static const float3 MOVING_SHADOW_STEP = float3(0.045f, 0.01f, 0.02f);

// How much of the sun reaches a place, as one map has it. Outside the map it all does.
float LitIn(Texture2D<float> _map, float4x4 _worldToMap, float2 _texel, float3 _step, float3 _place, float3 _normal, float _sunlight)
{
  float grazing = sqrt(saturate(1.0f - _sunlight * _sunlight));
  float3 place = _place + _normal * (_step.x * grazing + _step.y) + g_towardSun * _step.z;
  float3 seen = mul(float4(place, 1.0f), _worldToMap).xyz;
  // The shadows go out over the last part of the map instead of ending at a line.
  float inside = saturate((1.0f - max(abs(seen.x), abs(seen.y))) * 16.0f);
  [branch] if (inside <= 0.0f)
  {
    return 1.0f;
  }
  float2 spot = seen.xy * float2(0.5f, -0.5f) + 0.5f;
  // Four looks half a texel apart, each a blend of four texels, for an edge that is soft and not a staircase.
  float lit = _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(-0.5f, -0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(0.5f, -0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(-0.5f, 0.5f), seen.z) +
              _map.SampleCmpLevelZero(g_shadowSampler, spot + _texel * float2(0.5f, 0.5f), seen.z);
  return lerp(1.0f, lit * 0.25f, inside);
}

// How much of the sun reaches a place. A face that is turned away from it has none to lose.
float LitBySun(float3 _place, float3 _normal, float _sunlight)
{
  [branch] if (_sunlight <= 0.0f)
  {
    return 0.0f;
  }
  return min(LitIn(g_stillShadow, g_worldToStillShadow, g_stillShadowTexel, STILL_SHADOW_STEP, _place, _normal, _sunlight),
             LitIn(g_movingShadow, g_worldToMovingShadow, g_movingShadowTexel, MOVING_SHADOW_STEP, _place, _normal, _sunlight));
}

// The sky as SkyPS.hlsl has it, without its clouds, and below the horizon the ground.
float3 SkyToward(float3 _ray)
{
  float3 sky = lerp(g_fogColor, g_zenithColor, pow(saturate(_ray.y * 2.0f), 0.55f));
  return lerp(g_groundColor, sky, smoothstep(-0.08f, 0.04f, _ray.y));
}

// What bolts, flashes and hits throw on a face (ADR-102). The light goes out at its reach, and lies a little around an edge,
// so that ground it only grazes still shows it.
static const float FIGHT_LIGHT_WRAP = 0.25f;

float3 LightOfFight(float3 _place, float3 _normal)
{
  float3 light = float3(0.0f, 0.0f, 0.0f);
  for (uint index = 0; index < g_fightLightCount; ++index)
  {
    float3 way = g_fightLights[index].place - _place;
    float squared = dot(way, way);
    float left = 1.0f - squared / (g_fightLights[index].reach * g_fightLights[index].reach);
    [branch] if (left > 0.0f)
    {
      float facing = dot(_normal, way) / max(sqrt(squared), 0.0001f);
      light += g_fightLights[index].color * (left * left / (1.0f + squared) * saturate((facing + FIGHT_LIGHT_WRAP) / (1.0f + FIGHT_LIGHT_WRAP)));
    }
  }
  return light;
}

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

// What is drawn, and how much of each color of what lies behind it still comes through.
struct PixelOutput
{
  float4 color : SV_Target0;
  float4 through : SV_Target1;
};

PixelOutput main(PixelInput _input)
{
  float3 toCamera = g_cameraPosition - _input.worldPosition;
  float distanceMeters = length(toCamera);
  toCamera /= max(distanceMeters, 0.0001f);
  float2 place = _input.worldPosition.xz;
  float depth = DepthAt(place);
  float3 normal = normalize(_input.normal + float3(_input.pick - 0.5f, 0.0f, frac(_input.pick * 37.7f) - 0.5f) * LEAN);

  float facing = saturate(dot(normal, g_towardSun));
  float reached = LitBySun(_input.worldPosition, normal, facing);
  float3 fight = LightOfFight(_input.worldPosition, normal);
  float crest = saturate(_input.rise / HIGH_CREST_METERS);
  float3 body = lerp(SHALLOW, DEEP, saturate(depth / DEEP_METERS)) + THROUGH_CREST * (crest * crest);
  // The look goes down steeper in the water than in the air, so even a flat look goes through only so much of it.
  float facingCamera = saturate(dot(normal, toCamera));
  float downward = sqrt(1.0f - (1.0f - facingCamera * facingCamera) / (WATER_BENDS * WATER_BENDS));
  float3 through = exp(-TAKEN_PER_METER * (max(depth + _input.rise, 0.0f) / downward)) * (1.0f - smoothstep(BED_GONE_METERS.x, BED_GONE_METERS.y, depth));
  float3 color = body * (1.0f - through) * (g_skyColor * 1.1f + g_sunColor * (facing * reached * 1.1f) + fight) * (0.92f + 0.16f * _input.pick);

  float3 ray = reflect(-toCamera, normal);
  ray.y = abs(ray.y);
  float mirrored = 0.03f + 0.72f * pow(1.0f - facingCamera, 4.5f);
  color = lerp(color, SkyToward(ray), mirrored);
  // Near by a facet is larger than what glitters on real water, so small ripples break it up. They run with the waves.
  float2 ripples = place * GLITTER_PER_METER + float2(g_seconds * 1.7f, g_seconds * 0.6f);
  float2 lean = float2(Noise(ripples), Noise(ripples.yx + 57.0f)) - 0.5f;
  float3 rippled = normalize(normal + float3(lean.x, 0.0f, lean.y) * (GLITTER_LEAN * saturate(1.0f - distanceMeters / GLITTER_SEEN_METERS)));
  color += g_sunColor * (pow(saturate(dot(rippled, normalize(toCamera + g_towardSun))), SUN_GLINT_POWER) * SUN_GLINT * reached);

  // Far off, where a grain of foam is smaller than a pixel, there is none.
  float foamSeen = 1.0f - smoothstep(FOAM_SEEN_METERS.x, FOAM_SEEN_METERS.y, distanceMeters);
  float torn = Noise(place * 0.8f + g_seconds * 0.2f) * 0.6f + Noise(place * 2.3f) * 0.4f;
  float white = smoothstep(0.0f, 0.06f, _input.gathered - BREAKS_AT - 0.45f * torn);
  // Lines of foam run up to the shore, one after another, and the edge of the water is always white.
  float run = frac(depth * 0.55f + g_seconds * 0.16f + 0.35f * Noise(place * 0.05f) + 0.22f * Noise(place * 0.4f));
  float swash = smoothstep(0.62f, 0.92f, run) * (1.0f - smoothstep(0.96f, 1.0f, run)) * (1.0f - saturate(depth / SHORE_FOAM_METERS)) *
                (0.45f + 0.9f * Noise(place * 0.09f + 5.0f));
  white = max(white, smoothstep(0.0f, 0.05f, swash * 1.15f + saturate(0.55f - depth) * 1.3f - torn * 1.25f));
  float3 foamLit = pow(abs(FOAM), 2.2f) * (g_skyColor + g_sunColor * (facing * reached) + fight);
  white *= foamSeen * 0.92f;
  color = lerp(color, foamLit, white);
  through *= (1.0f - mirrored) * (1.0f - white);

  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  float seen = 1.0f - lerp(fog, 1.0f, closing);
  PixelOutput result;
  // What lies behind has its own fog already, so the water brings only that of the part it hides.
  result.color = float4(color * seen + g_fogColor * (1.0f - seen) * (1.0f - through), 0.0f); // none of it is a light of its own (ADR-049)
  result.through = float4(through, dot(through, float3(1.0f, 1.0f, 1.0f)) / 3.0f);
  return result;
}
