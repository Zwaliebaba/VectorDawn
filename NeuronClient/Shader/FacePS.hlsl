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

cbuffer Object : register(b1)
{
  row_major float4x4 g_world;
};

struct PixelInput
{
  float4 clipPosition : SV_Position;
  float3 worldPosition : WORLDPOSITION;
  nointerpolation float2 turn : TURN; // the cosine and sine of a copy's turn around +Y; (1, 0) without one
  float3 tilePlace : TILEPLACE;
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

// The sky as SkyPS.hlsl has it, without its clouds, and below the horizon the ground.
float3 SkyToward(float3 _ray)
{
  float3 sky = lerp(g_fogColor, g_zenithColor, pow(saturate(_ray.y * 2.0f), 0.55f));
  return lerp(g_groundColor, sky, smoothstep(-0.08f, 0.04f, _ray.y));
}

// How a surface throws light back (ADR-103), a row for each Neuron::Surface: how strongly it shows the sun, how narrowly,
// and how much of the sky it shows at a grazing look.
struct Shine
{
  float sun;
  float power;
  float sky;
};

static const uint SURFACES = 6u;
static const Shine SHINE[SURFACES] = {
  {0.00f, 1.0f, 0.00f},  // Plain
  {0.05f, 10.0f, 0.06f}, // Rock
  {0.20f, 24.0f, 0.45f}, // Plate
  {0.14f, 16.0f, 0.22f}, // Paving
  {0.40f, 60.0f, 0.70f}, // Glass
  {0.45f, 60.0f, 0.80f}, // Water
};
// The part of its sky a surface shows when it is looked at straight on.
static const float STRAIGHT_ON = 0.08f;

float3 ShineOf(Shine _shine, float3 _normal, float3 _towardCamera, float _lit)
{
  float3 halfway = normalize(g_towardSun + _towardCamera);
  float highlight = _shine.sun * pow(saturate(dot(_normal, halfway)), _shine.power) * _lit;
  float grazing = 1.0f - saturate(dot(_normal, _towardCamera));
  float squared = grazing * grazing;
  float shown = _shine.sky * lerp(STRAIGHT_ON, 1.0f, squared * squared * grazing);
  return g_sunColor * highlight + SkyToward(reflect(-_towardCamera, _normal)) * shown;
}

// What printing leaves on a surface close by (ADR-104): two layers for each surface that has a tile, as
// Game::SurfaceTexture has them. The first holds a tone against the face's own color and a roughness, the second which way
// the surface leans. A byte of 128 is the middle of each, and changes nothing.
Texture2DArray<float2> g_tiles : register(t4);
SamplerState g_tileSampler : register(s1);

static const uint NO_TILE = 255u;
struct Tile
{
  uint surface; // its place among the tiles
  float meters; // that one covers
};
static const Tile TILE[SURFACES] = {
  {NO_TILE, 1.0f}, // Plain
  {2u, 8.0f},      // Rock
  {1u, 4.0f},      // Plate
  {0u, 4.0f},      // Paving
  {NO_TILE, 1.0f}, // Glass
  {NO_TILE, 1.0f}, // Water
};
static const float TONE_RANGE = 0.5f; // as Design/Art/Surface/tools/build.py has them
static const float LEAN_RANGE = 0.5f;
// Past the last of these a tile is not looked at. Its mean is the middle, so a face keeps its color there.
static const float TILE_FADES_FROM_METERS = 45.0f;
static const float TILE_ENDS_METERS = 75.0f;

struct Print
{
  float tone;  // times the color
  float rough; // from -1, smoother than the surface is, to 1
  float3 normal;
};

// The tile lies on a face from the side the face is turned to most, by where it is on the mesh, so that one face runs on
// into the next. The normal comes and goes in the mesh's own directions. `_across` and `_down` are how the place changes from pixel to pixel.
Print PrintAt(Tile _tile, float3 _place, float3 _across, float3 _down, float3 _normal, float _distanceMeters)
{
  Print print = {1.0f, 0.0f, _normal};
  float shown = 1.0f - smoothstep(TILE_FADES_FROM_METERS, TILE_ENDS_METERS, _distanceMeters);
  [branch] if (_tile.surface == NO_TILE || shown <= 0.0f)
  {
    return print;
  }
  float3 turned = abs(_normal);
  // The two directions of the mesh that the tile's own run along. On a wall the second is up, and layers lie level.
  float3 along = turned.x > max(turned.y, turned.z) ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f);
  float3 up = turned.y >= max(turned.x, turned.z) ? float3(0.0f, 0.0f, 1.0f) : float3(0.0f, 1.0f, 0.0f);
  float2x3 onto = float2x3(along, up) / _tile.meters;
  float2 spot = mul(onto, _place);
  float2 spotAcross = mul(onto, _across);
  float2 spotDown = mul(onto, _down);
  float2 toned = g_tiles.SampleGrad(g_tileSampler, float3(spot, _tile.surface * 2u), spotAcross, spotDown) * 255.0f;
  float2 leaned = g_tiles.SampleGrad(g_tileSampler, float3(spot, _tile.surface * 2u + 1u), spotAcross, spotDown) * 255.0f;
  toned = (toned - 128.0f) / 127.0f * shown;
  leaned = (leaned - 128.0f) / 127.0f * (LEAN_RANGE * shown);
  print.tone = 1.0f + toned.x * TONE_RANGE;
  print.rough = toned.y;
  print.normal = normalize(_normal + along * leaned.x + up * leaned.y);
  return print;
}

// A rougher place spreads the sun wider and weaker, and shows less of the sky.
Shine Roughened(Shine _shine, float _rough)
{
  float smoother = exp2(-_rough);
  _shine.sun *= smoother;
  _shine.power *= smoother;
  _shine.sky *= lerp(1.0f, smoother, 0.5f);
  return _shine;
}

// How much light reaches a face past the feet and bodies that stand close to it, as balls: all of it is one.
float OpenAt(float3 _place, float3 _normal)
{
  float covered = 0.0f;
  for (uint index = 0; index < g_shadeCount; ++index)
  {
    float3 way = g_shades[index].xyz - _place;
    float squared = max(dot(way, way), 0.0001f);
    float share = g_shades[index].w * g_shades[index].w / squared;
    covered += saturate(dot(_normal, way) / sqrt(squared)) * min(share, 1.0f);
  }
  return 1.0f - 0.75f * saturate(covered);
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

// A direction of the mesh as it is in the world. A copy of a mesh is turned around +Y (ADR-078), and its faces with it, as
// Neuron::TurnedInCopy does it.
float3 InWorld(float3 _made, float2 _turn)
{
  float3 turned = float3(_made.x * _turn.x + _made.z * _turn.y, _made.y, _made.z * _turn.x - _made.x * _turn.y);
  return mul(turned, (float3x3)g_world);
}

float4 main(PixelInput _input) : SV_Target
{
  Face face = g_faces[_input.triangleNumber];
  // Zero is a light of its own: a lamp, a glowing strip. Anything else counts down to what the face is made of (Neuron::PackColor).
  uint kind = face.color >> 24;
  float scene = kind == 0u ? 0.0f : 1.0f;
  Shine shine = SHINE[min(255u - kind, SURFACES - 1u)];
  float3 color = float3(face.color & 255, (face.color >> 8) & 255, (face.color >> 16) & 255) / 255.0f;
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
  float3 normal = InWorld(made, _input.turn);

  // Colors are authored as sRGB and lit in linear light. The render target encodes on write.
  float3 albedo = pow(abs(color), 2.2f);

  float3 toCamera = g_cameraPosition - _input.worldPosition;
  float distanceMeters = length(toCamera);
  Print print = PrintAt(TILE[min(255u - kind, SURFACES - 1u)], _input.tilePlace, ddx(_input.tilePlace), ddy(_input.tilePlace), made,
                        distanceMeters);
  float3 relief = InWorld(print.normal, _input.turn);
  albedo *= print.tone;
  shine = Roughened(shine, print.rough);

  // Shadows and lamps go by the face, and what falls on it by the relief.
  float reached = LitBySun(_input.worldPosition, normal, saturate(dot(normal, g_towardSun)));
  float facing = saturate(dot(relief, g_towardSun));
  float open = OpenAt(_input.worldPosition, normal);
  float3 ambient = lerp(g_groundColor, g_skyColor, relief.y * 0.5f + 0.5f) * open;
  // What stands close takes some of the sun's light as well, or a foot in the sun would seem to float.
  float3 light = ambient + g_sunColor * (facing * reached * lerp(1.0f, open, 0.4f)) + LampLight(_input.worldPosition, normal) +
                 LightOfFight(_input.worldPosition, relief);
  float3 lit = albedo * light + ShineOf(shine, relief, toCamera / max(distanceMeters, 0.0001f), reached) * open;
  lit = lerp(albedo, lit, scene);

  float fog = 1.0f - exp(-distanceMeters * g_fogPerMeter * lerp(LIGHT_FOG_SHARE, 1.0f, scene));
  // Toward the end of sight the fog closes, so that the farthest land goes into the sky and has no edge.
  float closing = g_fogEndMeters > 0.0f ? smoothstep(g_fogEndMeters * 0.5f, g_fogEndMeters, distanceMeters) : 0.0f;
  fog = lerp(fog, 1.0f, closing);
  // Alpha is how much of the color is a light's own, which is what the halo is made from (ADR-049).
  return float4(lerp(lit, g_fogColor, fog), (1.0f - scene) * (1.0f - fog));
}
