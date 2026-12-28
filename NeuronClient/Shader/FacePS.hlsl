// The face pipeline's pixel stage (ADR-068): the flat pipeline's light (FlatPS.hlsl, and the
// two are kept the same by hand), on a triangle whose color and normal come from a record of its own and
// not from its vertices. That is what lets the corners of a mesh be shared and its faces still be flat.

// Neuron::PointLight, field for field, and Neuron::MAX_POINT_LIGHTS.
struct FightLight
{
  float3 place;
  float reach;
  float3 color;
  float unused;
};

static const uint MOST_FIGHT_LIGHTS = 12;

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
  uint g_fightLightCount;
};

cbuffer Object : register(b1)
{
  row_major float4x4 g_world;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float2 turn : TURN; // the cosine and sine of a copy's turn around +Y; (1, 0) without one
  uint triangleNumber : SV_PrimitiveID; // within this draw
};

// Neuron::MeshFace, field for field: a color as the vertices of the flat pipeline carry it, and the normal
// as a point of a square, across in the low half and up in the high half, each from -32767 to 32767.
struct Face
{
  uint color;
  uint normal;
};

StructuredBuffer<Face> g_faces : register(t3);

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

// The light that lamps throw on the ground (ADR-049), from above, in blocks (Neuron::GroundLight): a number for each
// block, which is where its samples start and zero where it is dark, and then rows of samples along +X, as
// Neuron::PackGroundLight packs them.
StructuredBuffer<uint> g_groundLight : register(t2);

static const float BRIGHTEST_GROUND_LIGHT = 4.0f;

// Neuron::GROUND_LIGHT_BLOCK_STEPS. A block has a sample more along each side.
static const uint GROUND_LIGHT_BLOCK_STEPS = 32;

float3 GroundLightSample(uint _first, uint2 _sample)
{
  uint packed = g_groundLight[_first + _sample.y * (GROUND_LIGHT_BLOCK_STEPS + 1) + _sample.x];
  float3 root = float3(packed & 1023, (packed >> 10) & 1023, (packed >> 20) & 1023) / 1023.0f;
  return root * root * BRIGHTEST_GROUND_LIGHT;
}

// What the lamps add at a place, for a face that is turned up. Walls and undersides get none.
float3 LampLight(float3 _place, float3 _normal)
{
  float2 at = (_place.xz - g_groundLightFirst) * g_groundLightPerMeter;
  [branch] if (_normal.y <= 0.0f || any(at < 0.0f) || any(at >= float(g_groundLightBlocks * GROUND_LIGHT_BLOCK_STEPS)))
  {
    return float3(0.0f, 0.0f, 0.0f);
  }
  uint2 corner = uint2(at);
  float2 between = at - float2(corner);
  uint2 block = corner / GROUND_LIGHT_BLOCK_STEPS;
  uint first = g_groundLight[block.y * g_groundLightBlocks + block.x];
  [branch] if (first == 0)
  {
    return float3(0.0f, 0.0f, 0.0f);
  }
  corner -= block * GROUND_LIGHT_BLOCK_STEPS;
  float3 near = lerp(GroundLightSample(first, corner), GroundLightSample(first, corner + uint2(1, 0)), between.x);
  float3 far = lerp(GroundLightSample(first, corner + uint2(0, 1)), GroundLightSample(first, corner + uint2(1, 1)), between.x);
  return lerp(near, far, between.y) * _normal.y;
}

// A light is fogged as if it stood this much nearer, so that a far tower still shows who holds it (ADR-040).
static const float LIGHT_FOG_SHARE = 0.5f;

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

float4 main(PixelInput _input) : SV_Target
{
  Face face = g_faces[_input.triangleNumber];
  float4 color = float4(face.color & 255, (face.color >> 8) & 255, (face.color >> 16) & 255, face.color >> 24) / 255.0f;
  // The shifts carry the sign of each half. The square unfolds to an octahedron, as Neuron::UnpackNormal does it:
  // what is left of one is the part toward +Y, and where that is below zero the corners fold back down.
  float2 square = float2(int(face.normal << 16) >> 16, int(face.normal) >> 16) / 32767.0f;
  float height = 1.0f - abs(square.x) - abs(square.y);
  [flatten] if (height < 0.0f)
  {
    float2 side = float2(square.x >= 0.0f ? 1.0f : -1.0f, square.y >= 0.0f ? 1.0f : -1.0f);
    square = (1.0f - abs(square.yx)) * side;
  }
  float3 made = normalize(float3(square.x, height, square.y));
  // A copy of a mesh is turned around +Y (ADR-078), and its faces with it, as Neuron::TurnedInCopy does it.
  float3 turned = float3(made.x * _input.turn.x + made.z * _input.turn.y, made.y, made.z * _input.turn.x - made.x * _input.turn.y);
  float3 normal = mul(turned, (float3x3)g_world);

  // Colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(color.rgb), 2.2f);

  float facing = saturate(dot(normal, g_towardSun));
  float sunlight = facing * LitBySun(_input.worldPosition, normal, facing);
  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);
  // Alpha is how much of the color the scene lights. At zero the face is a light of its own: a lamp, a glowing strip.
  float3 lit = albedo * lerp(float3(1.0f, 1.0f, 1.0f), ambient + g_sunColor * sunlight + LampLight(_input.worldPosition, normal) + LightOfFight(_input.worldPosition, normal), color.a);

  float distanceMeters = length(_input.worldPosition - g_cameraPosition);
  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter * lerp(LIGHT_FOG_SHARE, 1.0f, color.a));
  // Toward the end of sight the fog closes, so that the farthest land goes into the sky and has no edge.
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  fog = lerp(fog, 1.0f, closing);
  // Alpha is how much of the color is a light's own, which is what the halo is made from (ADR-049).
  return float4(lerp(lit, g_fogColor, fog), (1.0f - color.a) * (1.0f - fog));
}
