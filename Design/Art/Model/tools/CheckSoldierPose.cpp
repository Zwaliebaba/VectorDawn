// Standalone CPU regression tests for the authored rig, with no graphics device.
#include "../SoldierPose.h"

#include <cstdio>

namespace
{
using Pose = std::vector<cmo::Float4x4>;

void Check(bool _value)
{
  if (!_value)
  {
    throw std::runtime_error("Soldier pose regression");
  }
}

void CheckGait(const cmo::Mesh& _mesh, const wchar_t* _name, float _speed, float _contact, int _side, bool _mirrored)
{
  Game::SoldierPose sampler(_mesh);
  const auto* clip = cmo::FindClip(_mesh, _name);
  Check(clip && Game::IsLoop(_name));
  const auto socket = cmo::FindBone(_mesh, L"R_HandSocket");
  const auto hips = cmo::FindBone(_mesh, L"Hips");
  const auto head = cmo::FindBone(_mesh, L"Head");
  const auto left = cmo::FindBone(_mesh, L"L_Foot");
  const auto right = cmo::FindBone(_mesh, L"R_Foot");
  Check(socket >= 0 && hips >= 0 && head >= 0 && left >= 0 && right >= 0);
  const int frames = static_cast<int>(std::round(clip->end * 240.f));
  const float direction = _side == 0 ? 1.f : static_cast<float>(_side * (_mirrored ? -1 : 1));
  const int axis = _side == 0 ? 2 : 0;
  Pose base, local, globals, reference, ready;
  float slide = 0.f, floorError = 0.f;
  Game::SoldierLayers layers;
  layers.aiming = true;
  for (int tick = 0; tick <= frames; ++tick)
  {
    const float t = tick / 240.f;
    cmo::SamplePose(_mesh, clip, t, true, base);
    sampler.Sample(_name, t, layers, local);
    cmo::ComputeGlobals(_mesh, local, ready);
    Check(ready[socket].m[2][2] > .999f);
    for (const int interval : {24, 40})
    {
      Game::SoldierLayers active = layers;
      active.sinceShot = (tick % interval) / 240.f;
      active.sinceHit = ((tick + 7) % 24) / 240.f;
      sampler.Sample(_name, t, active, local);
      cmo::ComputeGlobals(_mesh, local, globals);
      for (const auto bone : {hips, left, right})
      {
        Check(std::memcmp(&local[bone], &base[bone], sizeof(cmo::Float4x4)) == 0);
      }
      Check(globals[socket].m[2][2] > .99f);
      if (tick % interval == 0)
      {
        Check(globals[socket].m[2][2] > .999f);
      }
    }
    const int step = tick % (frames / 2);
    const int boot = ((tick / (frames / 2)) % 2 == 0) == (_side >= 0) ? left : right;
    if (step == 0)
    {
      reference = globals;
    }
    if (step <= static_cast<int>(std::round(_contact * 240.f)))
    {
      for (int k = 0; k < 3; ++k)
      {
        const float world = globals[boot].m[3][k] + (axis == k ? direction * _speed * step / 240.f : 0.f);
        slide = std::max(slide, std::abs(world - reference[boot].m[3][k]));
      }
      floorError = std::max(floorError, std::abs(globals[boot].m[3][1] - .1f));
    }
  }
  std::printf("%ls mirrored=%d contact drift=%.3f mm, floor error=%.3f mm\n", _name, _mirrored, slide * 1000.f, floorError * 1000.f);
  Check(slide < .003f && floorError < .003f);
}

void CheckActions(const cmo::Mesh& _mesh)
{
  Game::SoldierPose sampler(_mesh);
  Game::SoldierLayers actions;
  actions.aiming = true;
  actions.sinceShot = .025f;
  actions.sinceHit = .04f;
  Pose a, b, g;
  sampler.Sample(L"Run", .1f, actions, a);
  actions.sinceHit = -1.f;
  sampler.Sample(L"Run", .1f, actions, b);
  const auto head = cmo::FindBone(_mesh, L"Head");
  Check(head >= 0 && std::abs(a[head].m[0][2] - b[head].m[0][2]) > .01f);
  const auto* shot = cmo::FindClip(_mesh, L"Shoot");
  const auto* hit = cmo::FindClip(_mesh, L"HitReaction");
  Check(shot && hit && shot->end <= .1f && hit->end <= .1f);
  actions.pitchRadians = .25f;
  actions.sinceShot = -1.f;
  sampler.Sample(L"Walk", .3f, actions, a);
  cmo::ComputeGlobals(_mesh, a, g);
  Check(g.at(cmo::FindBone(_mesh, L"R_HandSocket")).m[2][1] > .24f);
  for (const auto* fall : {Game::FallClip(0, -1), Game::FallClip(1, 0), Game::FallClip(-1, 0), Game::FallClip(0, 1)})
  {
    const auto* clip = cmo::FindClip(_mesh, fall);
    Check(clip && !Game::IsLoop(fall));
    actions.sinceHit = .02f;
    actions.sinceShot = .03f;
    sampler.Sample(fall, clip->end + 1.f, actions, a);
    cmo::SamplePose(_mesh, clip, clip->end, false, b);
    Check(std::memcmp(a.data(), b.data(), a.size() * sizeof(cmo::Float4x4)) == 0);
    cmo::ComputeGlobals(_mesh, a, g);
    const auto& position = g[head].m[3];
    std::printf("%ls head %.3f %.3f %.3f\n", fall, position[0], position[1], position[2]);
    Check(position[1] < .55f);
    if (clip->name == L"DeathRight")
      Check(position[0] > .8f);
    if (clip->name == L"DeathLeft")
      Check(position[0] < -.8f);
    if (clip->name == L"DeathForward")
      Check(position[2] > .8f);
    if (clip->name == L"Death")
      Check(position[2] < -.8f);
  }
}
} // namespace

int main(int _argc, char** _argv)
{
  const std::string dir = _argc > 1 ? _argv[1] : "..";
  auto model = cmo::Load(dir + "/soldier.cmo");
  auto& mesh = model.meshes.at(0);
  Check(mesh.clips.size() == 16 && mesh.bones.size() == 20);
  for (bool mirror : {false, true})
  {
    if (mirror)
    {
      cmo::ConvertHandedness(mesh, cmo::MirrorAxis::X);
    }
    CheckGait(mesh, L"Walk", 1.6f, .5f, 0, mirror);
    CheckGait(mesh, L"Run", 5.5f, .125f, 0, mirror);
    CheckGait(mesh, L"Sprint", 7.5f, .1f, 0, mirror);
    CheckGait(mesh, L"StrafeLeft", 5.5f, .1f, 1, mirror);
    CheckGait(mesh, L"StrafeRight", 5.5f, .1f, -1, mirror);
    CheckGait(mesh, L"RunBackward", -5.5f, .1f, 0, mirror);
  }
  Check(!Game::IsLoop(L"Jump") && cmo::FindClip(mesh, L"Jump"));
  CheckActions(mesh);
}
