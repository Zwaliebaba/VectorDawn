// The skinned pipeline's pixel stage (ADR-019): the flat pipeline's sun, sky, ground and fog, with the
// color of the part being drawn, a highlight where the sun reflects toward the camera, and a glow.
// The normal is the one the mesh was authored with, so a curved plate shades as a curve.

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
  float4 g_unused7; // where the flat pipeline has the light of the lamps
  FightLight g_fightLights[MOST_FIGHT_LIGHTS];
  float3 g_zenithColor;
  uint g_fightLightCount;
};

cbuffer Material : register(b2)
{
  float3 g_diffuse;
  float g_specularPower;
  float3 g_specular;
  float g_unused5;
  float3 g_emissive;
  float g_unused6;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  float3 worldNormal : NORMAL;
  float3 light : LIGHT; // linear, and there whatever shines on it
};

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

// The sky as SkyPS.hlsl has it, without its clouds, and below the horizon the ground.
float3 SkyToward(float3 _ray)
{
  float3 sky = lerp(g_fogColor, g_zenithColor, pow(saturate(_ray.y * 2.0f), 0.55f));
  return lerp(g_groundColor, sky, smoothstep(-0.08f, 0.04f, _ray.y));
}

// How much of the sky a body shows (ADR-103): in what shines, by how much it shines, and along every outline that is turned
// up a little, so that a body stands out from whatever is behind it.
static const float MIRRORED = 0.6f;
static const float RIM_STRENGTH = 0.55f;
static const float RIM_POWER = 3.0f;

float4 main(PixelInput _input) : SV_Target
{
  float3 normal = normalize(_input.worldNormal);
  float3 toCamera = g_cameraPosition - _input.worldPosition;
  float distanceMeters = length(toCamera);
  float3 towardCamera = toCamera / max(distanceMeters, 0.0001f);

  // Material colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(g_diffuse), 2.2f);
  float3 shine = pow(abs(g_specular), 2.2f);
  float3 glow = pow(abs(g_emissive), 2.2f) + _input.light;

  float facing = saturate(dot(normal, g_towardSun));
  float lit = LitBySun(_input.worldPosition, normal, facing);
  float sunlight = facing * lit;
  float3 ambient = lerp(g_groundColor, g_skyColor, normal.y * 0.5f + 0.5f);

  // The highlight is brightest where the normal is halfway between the sun and the camera, and a face
  // the sun does not reach has none.
  float3 halfway = g_towardSun + towardCamera;
  halfway = halfway / max(length(halfway), 0.0001f);
  float highlight = pow(abs(saturate(dot(normal, halfway))), max(g_specularPower, 1.0f)) * step(0.0001f, facing) * lit;

  float3 color = albedo * (ambient + g_sunColor * sunlight + LightOfFight(_input.worldPosition, normal)) + shine * g_sunColor * highlight + glow;

  float grazing = pow(saturate(1.0f - dot(normal, towardCamera)), RIM_POWER);
  float3 mirrored = SkyToward(reflect(-towardCamera, normal));
  color += mirrored * shine * (MIRRORED * lerp(0.35f, 1.0f, grazing));
  color += g_fogColor * (RIM_STRENGTH * grazing * saturate(normal.y * 0.6f + 0.4f));

  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter);
  // Toward the end of sight the fog closes, so that the farthest land goes into the sky and has no edge.
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  fog = lerp(fog, 1.0f, closing);
  // Alpha is how much of the color is a light's own, which is what the halo is made from (ADR-049).
  float brightest = max(max(color.r, color.g), max(color.b, 0.0001f));
  float own = saturate(max(max(glow.r, glow.g), glow.b) / brightest);
  return float4(lerp(color, g_fogColor, fog), own * (1.0f - fog));
}
