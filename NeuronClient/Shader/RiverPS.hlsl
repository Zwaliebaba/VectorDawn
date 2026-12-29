// The river's pixel stage (ADR-106): clear over the bed at the banks and dark where it is deep, with the sky, the cliff
// and the falls in it as in a mirror, and foam that the current carries.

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

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float3 normal : NORMAL;
  nointerpolation float pick : PICK;
  float2 flow : FLOW;
  float deep : DEEP;
  float foam : FOAM;
};

// The foam is carried along for this long and then starts over, twice, half a turn apart, each unseen as it does.
static const float TURN_SECONDS = 1.6f;
static const float GRAIN_PER_METER = 2.6f; // how fine the foam is
static const float BROAD_PER_METER = 0.45f;

static const float3 FOAM = float3(0.93f, 0.965f, 0.98f); // as sRGB, and what follows in linear light
static const float3 SHALLOW = float3(0.10f, 0.25f, 0.25f);
static const float3 DEEP = float3(0.010f, 0.115f, 0.155f);
static const float3 MIRRORED_ROCK = float3(0.07f, 0.0665f, 0.0665f);
static const float3 MIRRORED_FALL = float3(0.80f, 0.92f, 1.0f);
// How much of each color a meter of water takes away. Red goes first, which is why water is green over a pale bed.
static const float3 TAKEN_PER_METER = float3(1.5f, 0.42f, 0.36f);
static const float WATER_BENDS = 1.33f;
static const float CLIFF_HALF_WIDTH_METERS = 40.0f;
static const float SUN_GLINT_POWER = 260.0f;
static const float SUN_GLINT = 5.0f;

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

// Where a look meets the upright plane of a fall, the water falls about this far out: a share of where it lands.
static const float FALL_PLANE_SHARE = 0.6f;

// What the water shows of its surroundings: the sky, and before it the cliff and the falls as upright planes.
float3 Mirrored(float3 _place, float3 _ray)
{
  float3 shown = SkyToward(_ray);
  if (g_fallCount == 0u)
  {
    return shown;
  }
  Fall great = g_falls[0];
  float toward = -dot(_ray.xz, great.outward);
  [branch] if (toward < 0.02f)
  {
    return shown;
  }
  float meters = dot(_place.xz - great.lip.xz, great.outward) / toward;
  float3 hit = _place + _ray * meters;
  if (meters > 0.0f && hit.y < g_cliffTop && abs(dot(hit.xz - great.lip.xz, great.along)) < CLIFF_HALF_WIDTH_METERS)
  {
    shown = MIRRORED_ROCK;
  }
  for (uint index = 0u; index < g_fallCount; ++index)
  {
    Fall fall = g_falls[index];
    float2 plane = fall.lip.xz + fall.outward * (fall.run * FALL_PLANE_SHARE);
    float away = dot(_place.xz - plane, fall.outward) / toward;
    float3 seen = _place + _ray * away;
    float across = dot(seen.xz - plane, fall.along);
    if (away > 0.0f && seen.y < fall.lip.y && seen.y > fall.foot - 1.0f)
    {
      float strands = 0.75f + 0.4f * Noise(float2(across * 1.3f, seen.y * 0.3f + g_seconds * 3.0f));
      shown = lerp(shown, MIRRORED_FALL * strands, 1.0f - smoothstep(0.75f, 1.05f, abs(across) / fall.halfWidth));
    }
  }
  return shown;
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
  float3 normal = _input.normal;

  // The foam lies in the world and is pulled along by the flow. Its grain is drawn out along the current by looking at
  // it a few times on the way, and not by turning it: turned from pixel to pixel it would shear.
  float2 place = _input.worldPosition.xz;
  float speed = length(_input.flow);
  float2 way = _input.flow / max(speed, 0.01f);
  float2 pulled = float2(frac(g_seconds / TURN_SECONDS), frac(g_seconds / TURN_SECONDS + 0.5f));
  float second = abs(pulled.x * 2.0f - 1.0f); // how much of the second turn is seen
  float2 firstPlace = place - _input.flow * ((pulled.x - 0.5f) * TURN_SECONDS);
  float2 secondPlace = place - _input.flow * ((pulled.y - 0.5f) * TURN_SECONDS);
  float2 grains = float2(0.0f, 0.0f);
  for (int look = -2; look <= 2; ++look)
  {
    float2 off = way * (float(look) * (0.16f + 0.10f * min(speed, 3.0f)));
    grains += float2(Noise((firstPlace + off) * GRAIN_PER_METER), Noise((secondPlace + off) * GRAIN_PER_METER + 40.0f));
  }
  // Far off, where a grain is smaller than a pixel, it turns even instead of glittering.
  float2 span = fwidth(place);
  float clear = saturate(1.6f - 1.2f * max(span.x, span.y) * GRAIN_PER_METER);
  float streak = lerp(0.5f, saturate((lerp(grains.x, grains.y, second) / 5.0f - 0.5f) * 2.3f + 0.5f), clear);
  float broad = lerp(Noise(firstPlace * BROAD_PER_METER), Noise(secondPlace * BROAD_PER_METER + 9.0f), second);
  float foam = _input.foam + (broad - 0.5f) * 0.35f + (_input.pick - 0.5f) * 0.10f - (0.16f + streak * 0.72f);
  float white = max(smoothstep(0.0f, 0.05f, foam) * 0.96f, smoothstep(-0.17f, -0.07f, foam) * 0.28f);

  float facing = saturate(dot(normal, g_towardSun));
  float reached = LitBySun(_input.worldPosition, normal, facing);
  float3 fight = LightOfFight(_input.worldPosition, normal);
  float facingCamera = saturate(dot(normal, toCamera));
  float3 body = lerp(SHALLOW, DEEP, smoothstep(0.02f, 0.5f, _input.deep)) * (0.92f + 0.16f * _input.pick);
  // The look goes down steeper in the water than in the air, so even a flat look goes through only so much of it.
  float downward = sqrt(1.0f - (1.0f - facingCamera * facingCamera) / (WATER_BENDS * WATER_BENDS));
  float3 through = exp(-TAKEN_PER_METER * (max(_input.deep, 0.0f) / downward));
  float3 color = body * (1.0f - through) * (g_skyColor * 0.9f + g_sunColor * (facing * reached) + fight);

  float3 ray = reflect(-toCamera, normal);
  ray.y = abs(ray.y);
  float grazing = 1.0f - facingCamera;
  float squared = grazing * grazing;
  float mirrored = 0.04f + 0.80f * squared * squared;
  color = lerp(color, Mirrored(_input.worldPosition, ray), mirrored);
  color += g_sunColor * (pow(saturate(dot(normal, normalize(toCamera + g_towardSun))), SUN_GLINT_POWER) * SUN_GLINT * reached);

  float3 foamLit = pow(abs(FOAM), 2.2f) * (g_skyColor * 0.95f + g_sunColor * (facing * reached * 0.95f) + fight) * (0.86f + 0.28f * _input.pick);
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
