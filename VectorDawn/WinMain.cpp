#include "pch.h"

#include "Arena.h"
#include "ArenaMesh.h"
#include "BodyKind.h"
#include "BodyShade.h"
#include "Box.h"
#include "Camera.h"
#include "CascadePipeline.h"
#include "CaseHarness.h"
#include "CaseHarnessRenderer.h"
#include "ChaseCamera.h"
#include "CombatAudio.h"
#include "CombatEffects.h"
#include "DdsImage.h"
#include "DelayedTransport.h"
#include "EffectPipeline.h"
#include "FightTally.h"
#include "EffectTexture.h"
#include "FacePipeline.h"
#include "FallWater.h"
#include "FlatPipeline.h"
#include "GameClient.h"
#include "GraphicsDevice.h"
#include "GroundRelief.h"
#include "HaloPipeline.h"
#include "Hud.h"
#include "HudIcon.h"
#include "IndexedMesh.h"
#include "KickSpring.h"
#include "LeaveMenu.h"
#include "LightSpill.h"
#include "Mesh.h"
#include "Order.h"
#include "OrderGuide.h"
#include "OrderPanel.h"
#include "OverlayPipeline.h"
#include "QuicApi.h"
#include "QuicConnection.h"
#include "RiverPipeline.h"
#include "SeaPipeline.h"
#include "RunnerPack.h"
#include "RunnerRenderer.h"
#include "RunnerRig.h"
#include "ServerHost.h"
#include "ShadowMaps.h"
#include "ShadowView.h"
#include "SiteMesh.h"
#include "SkyPipeline.h"
#include "SoldierCast.h"
#include "SoldierRenderer.h"
#include "SoldierRig.h"
#include "SoldierShape.h"
#include "SoundDevice.h"
#include "SoundTable.h"
#include "SplashPicture.h"
#include "StepRecord.h"
#include "SurfaceTile.h"
#include "Tuning.h"
#include "Weapon.h"
#include "Window.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace DirectX;

namespace
{

// The light of the place, in linear light (ADR-047): a warm sun 33 degrees up, against shade that is lit
// blue by the sky. The fog ends in the color of the horizon.
constexpr XMFLOAT3 HORIZON_COLOR{0.25f, 0.5f, 0.88f};
constexpr XMFLOAT3 ZENITH_COLOR{0.028f, 0.14f, 0.46f};
constexpr XMFLOAT3 CLOUD_LIT_COLOR{1.0f, 0.96f, 0.92f};
constexpr XMFLOAT3 CLOUD_SHADE_COLOR{0.42f, 0.58f, 0.82f};
constexpr XMFLOAT3 SUN_COLOR{1.65f, 1.38f, 1.1f};
constexpr XMFLOAT3 SKY_LIGHT_COLOR{0.2f, 0.33f, 0.57f};
constexpr XMFLOAT3 GROUND_LIGHT_COLOR{0.13f, 0.13f, 0.16f};
// In the west and a little to the south. Walking out from the hub the player sees the lit side of the
// enemy's sites, and the ridges show a lit and a shaded side.
constexpr XMVECTORF32 TOWARD_SUN{{{-0.57f, 0.391f, -0.19f, 0.0f}}};
// The sculpted land has land around it that is only looked at (ADR-040): the capital stands two kilometers
// from the hub and has to show, so the fog is thin, about a seventh at 500 meters and under half at the capital.
constexpr float FOG_PER_METER = 0.0003f;

// A count of the mouse turns the view by this much. A setting, the day there are settings.
constexpr float LOOK_RADIANS_PER_COUNT = 0.0022f;
// A frame that took longer than this, under a debugger or a dragged window, does not make the client play a burst of ticks.
constexpr float LONGEST_FRAME_SECONDS = 0.1f;

// The network the game pretends to be on (Design/03-mvp.md, section 4): 50 milliseconds each way. F2 switches it off and on.
constexpr Neuron::LinkConditions PRETEND_LINK{.delayMilliseconds = 50};
constexpr std::uint32_t PRETEND_LINK_SEED = 20261221;

// Nothing that stands on the land and throws a shadow rises higher over it: the print hall is 34 meters high.
constexpr float TALLEST_ON_THE_LAND_METERS = 40.0f;

constexpr XMFLOAT4X4 IDENTITY{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

// The matrix that moves a mesh to a place without turning it.
[[nodiscard]] XMFLOAT4X4 MovedTo(const XMFLOAT3& _positionMeters) noexcept
{
  XMFLOAT4X4 world;
  XMStoreFloat4x4(&world, XMMatrixTranslationFromVector(XMLoadFloat3(&_positionMeters)));
  return world;
}

// One of two opposite keys as -1, 0 or 1.
[[nodiscard]] float Axis(const Neuron::Window& _window, std::uint32_t _positiveKey, std::uint32_t _negativeKey) noexcept
{
  return (_window.IsKeyDown(_positiveKey) ? 1.0f : 0.0f) - (_window.IsKeyDown(_negativeKey) ? 1.0f : 0.0f);
}

// A key that does something once for each press, however long it is held.
class PressedKey
{
public:
  explicit PressedKey(std::uint32_t _virtualKey) noexcept
    : m_virtualKey(_virtualKey)
  {
  }

  [[nodiscard]] bool WasPressed(const Neuron::Window& _window) noexcept
  {
    const bool isDown = _window.IsKeyDown(m_virtualKey);
    const bool pressed = isDown && !m_wasDown;
    m_wasDown = isDown;
    return pressed;
  }

private:
  std::uint32_t m_virtualKey;
  bool m_wasDown = false;
};

// Where the player looks and what is in hand. The view turns with every frame; the fight reads it once a tick.
struct PlayerControls
{
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
  Game::WeaponKind weapon = Game::WeaponKind::PulseRifle;
};

// Which way a session starts looking: from the middle of the hub at its print hall.
[[nodiscard]] float StartYawRadians(const Game::Arena& _arena) noexcept
{
  const auto hall = std::ranges::find(_arena.Pieces(), Game::SitePieceKind::PrintHall, &Game::SitePlacement::kind);
  if (hall == _arena.Pieces().end())
  {
    return 0.0f;
  }
  return std::atan2(hall->xMeters - _arena.Hub().xMeters, hall->zMeters - _arena.Hub().zMeters);
}

// The controls: the mouse to look, W A S D to move, Shift to sprint, Space to jump, Q to dash,
// the left button to fire, 1 and 2 for the pulse rifle and the autorifle, E for the terminal.
void TurnView(PlayerControls& _controls, const Neuron::Window& _window, const Neuron::Window::MouseDelta& _mouse) noexcept
{
  _controls.yawRadians += static_cast<float>(_mouse.xPixels) * LOOK_RADIANS_PER_COUNT;
  // Kept within one turn, so that the yaw stays as fine after an hour of turning one way as at the start.
  if (_controls.yawRadians >= XM_2PI)
  {
    _controls.yawRadians -= XM_2PI;
  }
  else if (_controls.yawRadians < 0.0f)
  {
    _controls.yawRadians += XM_2PI;
  }
  _controls.pitchRadians = std::clamp(_controls.pitchRadians - static_cast<float>(_mouse.yPixels) * LOOK_RADIANS_PER_COUNT,
                                      -Neuron::CAMERA_PITCH_LIMIT_RADIANS, Neuron::CAMERA_PITCH_LIMIT_RADIANS);
  if (_window.IsKeyDown('1'))
  {
    _controls.weapon = Game::WeaponKind::PulseRifle;
  }
  if (_window.IsKeyDown('2'))
  {
    _controls.weapon = Game::WeaponKind::Autorifle;
  }
}

[[nodiscard]] Game::MoveInput ReadMove(const PlayerControls& _controls, const Neuron::Window& _window) noexcept
{
  Game::MoveInput move{.forward = Axis(_window, 'W', 'S'),
                       .right = Axis(_window, 'D', 'A'),
                       .yawRadians = _controls.yawRadians,
                       .pitchRadians = _controls.pitchRadians};
  move.buttons = static_cast<std::uint8_t>(
    (_window.IsKeyDown(VK_SHIFT) ? Game::Button::SPRINT : 0) | (_window.IsKeyDown(VK_SPACE) ? Game::Button::JUMP : 0) |
    (_window.IsKeyDown('Q') ? Game::Button::DASH : 0) | (_window.IsKeyDown(VK_LBUTTON) ? Game::Button::FIRE : 0) |
    (_window.IsKeyDown('F') ? Game::Button::JET : 0) | (_window.IsKeyDown('R') ? Game::Button::OVERCHARGE : 0));
  return move;
}

// A soldier as two boxes, the ones shots are tested against, until the skinned soldier is drawn.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeSoldierVertices()
{
  const std::array<Game::Box, 2> boxes{Game::BodyAt({}), Game::HeadAt({})};
  return Game::MakeCoverVertices(boxes);
}

// A runner as the one box shots are tested against, for when its model is not found. Pale, as no side's
// color is (Design/04-first-outing.md, section 3), and white while it winds up a blow.
constexpr std::uint32_t RUNNER_COLOR = Neuron::PackColor(176, 182, 190);
constexpr std::uint32_t RUNNER_STRIKING_COLOR = Neuron::PackColor(255, 252, 240);
// How much taller the box stands by the time the blow lands: it rears up, so that the blow is seen coming.
constexpr float RUNNER_REAR_UP_SCALE = 0.8f;

[[nodiscard]] std::vector<Neuron::MeshVertex> MakeRunnerVertices(std::uint32_t _colorSrgb)
{
  const std::array<Game::Box, 1> boxes{Game::BodyOf(Game::BodyKind::Runner, XMVectorZero())};
  return Game::MakeBoxVertices(boxes, _colorSrgb);
}

// The matrix that stands a runner's box at its place, reared up by as much as its blow is wound up.
[[nodiscard]] XMFLOAT4X4 RunnerBoxWorld(const Game::SoldierView& _runner) noexcept
{
  XMFLOAT4X4 world;
  XMStoreFloat4x4(&world, XMMatrixMultiply(XMMatrixScaling(1.0f, 1.0f + RUNNER_REAR_UP_SCALE * _runner.windUp, 1.0f),
                                           XMMatrixTranslationFromVector(XMLoadFloat3(&_runner.feet))));
  return world;
}

// The directory the executable is in. A packaged launch starts in a working directory of the system's choosing,
// so deployed assets are looked for from here.
[[nodiscard]] std::filesystem::path ExecutableDirectory()
{
  std::array<wchar_t, 1024> path{};
  const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size())
  {
    return std::filesystem::current_path();
  }
  return std::filesystem::path(path.data()).parent_path();
}

// The file the player's money is kept in from one run to the next (ADR-042): in the folder Windows
// gives each user for what an application keeps on this machine, which a packaged application may
// write to as well. Where Windows names no such folder, nothing is kept.
[[nodiscard]] std::filesystem::path SavePath()
{
  std::array<wchar_t, 1024> folder{};
  const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder.data(), static_cast<DWORD>(folder.size()));
  if (length == 0 || length >= folder.size())
  {
    return {};
  }
  return std::filesystem::path(folder.data()) / "VectorDawn" / "VectorDawn.save";
}

// A body that has no model, as the box that is drawn for it.
struct BoxedBody
{
  const Neuron::Mesh* mesh = nullptr;
  XMFLOAT4X4 world{};
};

// How long frames took: the parts the GPU worked on and all of them together, and the frame as the player has it
// (ADR-023), which is from one frame's start to the next, and the part of that the CPU was at work before it handed
// the frame over. The rest is waiting for the screen.
struct FrameTimes
{
  Game::StepRecord shadows;
  Game::StepRecord picture;
  Game::StepRecord screen;
  Game::StepRecord wholeGpu;
  Game::StepRecord frameInterval;
  Game::StepRecord cpuWork;
};

// Where the camera was, for a run that is to be made again.
struct CameraPose
{
  XMFLOAT3 feet{};
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
};

// The minute that F8 starts: its frames and no others, so that two builds can be compared on the same stretch of the game.
struct MeasuredMinute
{
  FrameTimes times;
  CameraPose from;
  CameraPose to;
  std::uint64_t mostVideoMemoryBytes = 0; // asked for once a second
  std::chrono::steady_clock::time_point start;
  std::chrono::steady_clock::time_point nextMemoryLook;
  bool isOver = false; // false in a report: the session ended first
};
constexpr std::chrono::seconds MEASURED_DURATION{60};

// How long the frames of a run took, how large the last of them was, and what was drawn.
struct GpuRecord
{
  FrameTimes session;
  std::optional<MeasuredMinute> minute;
  std::uint32_t widthPixels = 0;
  std::uint32_t heightPixels = 0;
  std::string adapterName;
  Neuron::GraphicsDevice::VideoMemory videoMemory;
  // The meshes that stand still, which are drawn with shared corners (ADR-068): what they take on the GPU,
  // what they would take as lists of vertices, and how many of their triangles are not drawn as they were made.
  struct StillMeshes
  {
    std::uint64_t listedBytes = 0;
    std::uint64_t sharedBytes = 0;
    std::uint32_t meshes = 0;
    std::uint32_t triangles = 0;
    std::uint32_t mixedFaces = 0;
  };
  StillMeshes stillMeshes;
  // What grows (ADR-080), drawn in copies (ADR-078): how many models and copies, the triangles a frame
  // draws of them, and what the models and the copies take on the GPU.
  struct Plants
  {
    std::uint32_t models = 0;
    std::uint32_t copies = 0;
    std::uint64_t triangles = 0;
    std::uint64_t bytes = 0;
  };
  Plants plants;
  // The falls (ADR-105), the river (ADR-106) and the sea (ADR-107), which move in their shaders: how many falls, and triangles.
  struct RunningWater
  {
    std::uint32_t cascades = 0;
    std::uint64_t cascadeTriangles = 0;
    std::uint32_t riverTriangles = 0;
    std::uint32_t seaTriangles = 0;
  };
  RunningWater water;
  // How often the shadows of what stands still were drawn (ADR-092): once, and again each time the player has left them.
  std::uint32_t stillShadowDraws = 0;
};

// A mesh that stands still, with its corners shared (ADR-068), and what the run report says of it.
struct StillMesh
{
  Neuron::FaceMesh mesh;
  std::uint64_t listedBytes = 0;
  // Triangles whose corners disagree are drawn by what their first corner says (ADR-066).
  std::uint32_t mixedFaces = 0;
};

[[nodiscard]] StillMesh MakeStillMesh(Neuron::GraphicsDevice& _graphics, std::span<const Neuron::MeshVertex> _vertices)
{
  const Neuron::IndexedMesh indexed = Neuron::MakeIndexedMesh(_vertices);
  return {
    .mesh = Neuron::FaceMesh(_graphics, indexed), .listedBytes = Neuron::ListedBytes(_vertices.size()), .mixedFaces = indexed.mixedFaces};
}

// One kind of plant (ADR-080): its model, and where its copies stand (ADR-078).
struct PlantMesh
{
  Neuron::FaceMesh model;
  Neuron::FaceCopies copies;
  bool shadowed = true; // the far woods throw no shadow: where the still map reaches them they are too far off to show one (ADR-088)
};

// A model whose copies are elsewhere or fewer from one frame to the next, as the field of the jump gates (ADR-094).
struct MovingPiece
{
  Neuron::FaceMesh model;
  Neuron::MovingCopies copies;
};

// Which build this is: a time measured in Debug says nothing about Release.
#if defined(_DEBUG)
constexpr std::string_view BUILD_CONFIGURATION = "Debug";
#else
constexpr std::string_view BUILD_CONFIGURATION = "Release";
#endif
#if defined(_M_ARM64)
constexpr std::string_view BUILD_PLATFORM = "ARM64";
#else
constexpr std::string_view BUILD_PLATFORM = "x64";
#endif
constexpr double BYTES_PER_MEGABYTE = 1024.0 * 1024.0;

// One line of the report. A quantile is rounded up to a tenth of a millisecond.
void WriteTimes(std::ostream& _out, std::string_view _what, const Game::StepRecord& _record)
{
  _out << _what << ": mean " << _record.MeanMilliseconds() << ", half within " << _record.QuantileMilliseconds(0.5) << ", 99% within "
       << _record.QuantileMilliseconds(0.99) << ", longest " << _record.LongestMilliseconds() << '\n';
}

void WriteFrameTimes(std::ostream& _out, const FrameTimes& _times)
{
  WriteTimes(_out, "  the shadows", _times.shadows);
  WriteTimes(_out, "  the picture", _times.picture);
  WriteTimes(_out, "  the halo and the HUD", _times.screen);
  WriteTimes(_out, "  all of the GPU's work", _times.wholeGpu);
  // What the player has of it. With the screen waited for, a frame cannot be shorter than the screen's own.
  WriteTimes(_out, "frames, milliseconds from one to the next", _times.frameInterval);
  WriteTimes(_out, "of that, the CPU at work before the frame was handed over", _times.cpuWork);
}

void WritePose(std::ostream& _out, std::string_view _when, const CameraPose& _pose)
{
  _out << _when << " at (" << _pose.feet.x << ", " << _pose.feet.y << ", " << _pose.feet.z << "), turned " << _pose.yawRadians
       << " and pitched " << _pose.pitchRadians << " radians\n";
}

// What a run leaves behind for tuning: how the server kept its pace, how often the prediction was put
// right, and how far the fight got (ADR-023). Written where the system keeps temporary files, because a
// packaged application may not write beside itself. A report that cannot be written is not worth a fault.
void WriteRunReport(const Game::ServerHost::Pace& _pace, const Game::GameClient& _client, std::uint64_t _clientTicks,
                    const Game::ChaseRig& _rig, const Game::FightTally& _tally, std::uint8_t _difficulty, const GpuRecord& _gpu,
                    std::span<const std::string> _soundProblems)
{
  std::error_code failed;
  const std::filesystem::path directory = std::filesystem::temp_directory_path(failed);
  if (failed)
  {
    return;
  }
  std::ofstream out(directory / "VectorDawn-last-run.txt", std::ios::trunc);
  if (!out)
  {
    return;
  }
  // When the run ended, and the soldiers it was fought against: together they say which build this was.
  out << "Vector:Dawn, the last run, ended "
      << std::format("{:%Y-%m-%d %H:%M} UTC", std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now())) << '\n';
  out << "the build: " << BUILD_CONFIGURATION << " for " << BUILD_PLATFORM << ", drawn by " << _gpu.adapterName << "\n\n";
  const Game::SoldierAiTuning soldier = Game::SoldierTuningFor(_difficulty);
  out << "difficulty as it was left: " << static_cast<int>(_difficulty) << " of " << static_cast<int>(Game::HARDEST_DIFFICULTY)
      << " (F5 easier, F6 harder)\n";
  out << "the soldiers at that difficulty: react after " << static_cast<int>(soldier.reactionTicks) << " ticks, stray up to "
      << soldier.aimErrorRadians << " radians, fire for " << static_cast<int>(soldier.burstTicks) << " ticks and rest for about "
      << static_cast<int>(soldier.restTicks) << ", move every " << soldier.repositionTicks << " ticks, have " << soldier.strength
      << " of the player's shield and plating\n";
  const Game::RunnerAiTuning runner = Game::RunnerTuningFor(_difficulty);
  out << "the runners at that difficulty: run at " << runner.runMetersPerSecond << " meters a second, wind a blow up for "
      << static_cast<int>(runner.windUpTicks) << " ticks and rest for " << static_cast<int>(runner.restTicks) << " after it, have "
      << runner.strength << " of " << Game::RUNNER_PLATING_POINTS << " points of plating\n";
  out << "bolts fly at " << Game::PULSE_RIFLE.boltMetersPerSecond << " meters a second\n\n";
  _pace.stepTime.Write(out);
  out << "how late a step started, milliseconds: mean " << _pace.lateness.MeanMilliseconds() << ", 99% within "
      << _pace.lateness.QuantileMilliseconds(0.99) << ", longest " << _pace.lateness.LongestMilliseconds() << "\n\n";
  // What a frame costs the GPU, of the 16.7 milliseconds that 60 frames a second leave it (ADR-048).
  out << "graphics, milliseconds of the GPU for each of " << _gpu.session.picture.Steps() << " frames at " << _gpu.widthPixels << " by "
      << _gpu.heightPixels << ", with " << Neuron::GraphicsDevice::PICTURE_SAMPLING.Count
      << " samples to a pixel, and the shadows of what stands still drawn in " << _gpu.stillShadowDraws << " of them:\n";
  WriteFrameTimes(out, _gpu.session);
  out << "video memory at the end, megabytes: " << static_cast<double>(_gpu.videoMemory.usedBytes) / BYTES_PER_MEGABYTE << " in use of "
      << static_cast<double>(_gpu.videoMemory.budgetBytes) / BYTES_PER_MEGABYTE << " granted\n\n";
  if (_gpu.minute.has_value())
  {
    const MeasuredMinute& minute = *_gpu.minute;
    out << "the measured minute (F8), " << (minute.isOver ? "whole" : "cut short") << ", " << minute.times.frameInterval.Steps()
        << " frames, milliseconds of the GPU:\n";
    WriteFrameTimes(out, minute.times);
    out << "video memory in that minute, megabytes: " << static_cast<double>(minute.mostVideoMemoryBytes) / BYTES_PER_MEGABYTE
        << " at the most, looked at once a second\n";
    WritePose(out, "it began", minute.from);
    WritePose(out, "it ended", minute.to);
    out << '\n';
  }
  if (const GpuRecord::StillMeshes& still = _gpu.stillMeshes; still.meshes > 0)
  {
    out << "still meshes, drawn with shared corners: " << still.meshes << " of " << still.triangles << " triangles, "
        << static_cast<double>(still.sharedBytes) / BYTES_PER_MEGABYTE << " megabytes ("
        << static_cast<double>(still.listedBytes) / BYTES_PER_MEGABYTE << " as lists); " << still.mixedFaces
        << " triangles have corners that disagree and are drawn by their first\n";
    out << "plants, drawn in copies: " << _gpu.plants.copies << " of " << _gpu.plants.models << " models, " << _gpu.plants.triangles
        << " triangles a frame, " << static_cast<double>(_gpu.plants.bytes) / BYTES_PER_MEGABYTE << " megabytes\n";
    out << "the water, which moves in its shaders: " << _gpu.water.cascades << " falls of " << _gpu.water.cascadeTriangles
        << " triangles, a river of " << _gpu.water.riverTriangles << " and a sea of " << _gpu.water.seaTriangles << "\n";
    out << '\n';
  }
  out << "client ticks: " << _clientTicks << '\n';
  out << "snapshots that corrected the prediction: " << _client.Corrections() << '\n';
  const Game::OrderBoard& board = _client.Board();
  out << "orders brought home: " << board.completed << ", failed: " << board.failed << '\n';
  out << "money: " << board.money << ", the last order paid " << board.lastPay << '\n';
  out << "pressing on: offered " << board.pressOffers << ", taken " << board.pressesTaken << '\n';
  out << "modules: overcharge " << (Game::Owns(board.modules, Game::ModuleKind::Overcharge) ? "owned" : "not owned") << ", jump jet "
      << (Game::Owns(board.modules, Game::ModuleKind::JumpJet) ? "owned" : "not owned") << '\n';
  out << "trips through the gate left: " << static_cast<int>(board.gateTrips) << '\n';
  out << "times the player fell: " << _client.FightStanding().playerDeaths << '\n';
  out << "the player's shots: " << _tally.playerShots << " fired, " << _tally.playerHits << " landed, " << _tally.playerKills
      << " soldiers and runners felled\n";
  out << "of those, bolts: " << _tally.playerBoltShots << " fired, " << _tally.playerBoltHits
      << " landed; slugs: " << _tally.playerShots - _tally.playerBoltShots << " fired, " << _tally.playerHits - _tally.playerBoltHits
      << " landed\n";
  out << "the soldiers' shots: " << _tally.enemyShots << " fired, " << _tally.enemyHits << " landed on the player\n";
  out << "the runners' blows: " << _tally.enemyBlows << " struck, " << _tally.enemyBlowsLanded << " landed on the player\n";
  out << "camera as it was left, meters: height " << _rig.pivotHeightMeters << ", to the right " << _rig.shoulderMeters << ", behind "
      << _rig.distanceMeters << '\n';
  // What was wrong with sounds.json and the files it names (ADR-038). Each such sound was made in code instead.
  out << "\nsounds: " << (_soundProblems.empty() ? "the table and every file it names were read" : "not everything was read") << '\n';
  for (const std::string& problem : _soundProblems)
  {
    out << "  " << problem << '\n';
  }
}

// The land the game is played on (ADR-033). There is no other, so without it there is no game, and the
// player is told which file is at fault.
[[nodiscard]] Game::Arena LoadLand()
{
  const std::filesystem::path directory = Game::FindLandscapeDirectory(ExecutableDirectory());
  if (directory.empty())
  {
    throw std::runtime_error("The land was not found. Assets\\Landscape\\Landscape.ground should be in the folder of the game.");
  }
  std::optional<Game::Arena> land = Game::LoadLandscapeArena(directory);
  if (!land.has_value())
  {
    throw std::runtime_error("The land in Assets\\Landscape cannot be used. Either Landscape.ground is damaged, or Landscape.places is "
                             "missing or does not name a hub and at least one pad.");
  }
  return std::move(*land);
}

// How a session ended: with the game, or with the wish for another session.
enum class RunEnd : std::uint8_t
{
  Quit,
  Again
};

// One session from the window to the run report.
[[nodiscard]] RunEnd Run()
{
  // The server and the client are each handed a copy of what is drawn here.
  const Game::Arena arena = LoadLand();

  Neuron::Window window({.title = L"Vector:Dawn"});
  // What the window shows until the first frame is presented over it (ADR-032). Without the picture it is empty until then.
  Neuron::SplashPicture splash;
  if (Neuron::LoadSplash(ExecutableDirectory() / "Assets" / "SplashScreen.scale-200.png", window.WidthPixels(), window.HeightPixels(),
                         splash))
  {
    Neuron::DrawSplash(window.Handle(), splash);
  }
  Neuron::GraphicsDevice graphics(window.Handle(), window.WidthPixels(), window.HeightPixels());
  Neuron::FlatPipeline pipeline(graphics);
  const Neuron::SkyPipeline sky(graphics);
  const Neuron::CascadePipeline cascadePipeline(graphics);
  Neuron::ShadowMaps shadows(graphics);
  Neuron::HaloPipeline halo(graphics);
  // What printing leaves on rock, plate and paving, read from deployed Assets (ADR-104). Without the files the faces are plain.
  const Neuron::FacePipeline facePipeline(graphics, shadows, Game::LoadSurfaceTiles(Game::FindSurfaceTileDirectory(ExecutableDirectory())));
  // The ground that is drawn is the one that is stood on: its facets when it has them (ADR-074), and its grid when not.
  const std::vector<Neuron::MeshVertex> groundVertices =
    arena.Facets().has_value() ? Game::MakeFacetVertices(*arena.Facets()) : Game::MakeGroundVertices(arena.Ground());
  const StillMesh ground = MakeStillMesh(graphics, groundVertices);
  // The buildings, read from deployed Assets (ADR-030). A piece whose model is missing is drawn as the
  // blocks that stop a shot, so the fight is never against something unseen.
  const Game::SiteModels siteModels = Game::SiteModels::Load(Game::FindSiteModelDirectory(ExecutableDirectory()));
  const std::vector<Neuron::MeshVertex> siteVertices = Game::MakeSiteVertices(siteModels, arena.Pieces());
  // The cases are not among what stands still: a Recover order takes one from where it lies (ADR-097). Their lamps
  // light the ground where they lay all the same.
  const bool hasCaseModel = siteModels.Find(Game::SitePieceKind::Case) != nullptr && Game::MostCaseCopies(arena) > 0;
  const StillMesh site =
    MakeStillMesh(graphics, hasCaseModel ? Game::MakeSiteVertices(siteModels, Game::StillPiecesOf(arena.Pieces())) : siteVertices);
  pipeline.SetGroundLight(graphics, Game::MakeGroundLight(siteVertices, arena));
  std::optional<MovingPiece> cases;
  if (hasCaseModel)
  {
    cases.emplace(MovingPiece{
      .model = Neuron::FaceMesh(graphics, Neuron::MakeIndexedMesh(Game::MakeLoosePieceVertices(siteModels, Game::SitePieceKind::Case))),
      .copies = Neuron::MovingCopies(graphics, static_cast<std::uint32_t>(Game::MostCaseCopies(arena)))});
  }
  // The field in the jump gates (ADR-094): the hub's comes and goes with the trips the player has.
  // And the cores in the generators that run (ADR-096).
  const auto makeLoosePiece = [&](Game::SitePieceKind _kind) -> std::optional<MovingPiece>
  {
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeLoosePieceVertices(siteModels, _kind);
    if (vertices.empty() || !Game::HasGate(arena))
    {
      return std::nullopt;
    }
    return MovingPiece{.model = Neuron::FaceMesh(graphics, Neuron::MakeIndexedMesh(vertices)),
                       .copies = Neuron::MovingCopies(graphics, static_cast<std::uint32_t>(Game::MostLooseCopies(arena)))};
  };
  std::optional<MovingPiece> jumpField = makeLoosePiece(Game::SitePieceKind::JumpField);
  std::optional<MovingPiece> generatorCore = makeLoosePiece(Game::SitePieceKind::GeneratorCore);
  // The land that is only looked at, around the sculpted land whose edge it was built to (ADR-040).
  const std::vector<Neuron::MeshVertex> farLandVertices = Game::MakeFarLandVertices(Game::FindSiteModelDirectory(ExecutableDirectory()));
  const StillMesh farLand = MakeStillMesh(graphics, farLandVertices);
  // The rock the near fall comes down between (ADR-105). What stops people and shots of it is in the land's pack.
  const std::vector<Neuron::MeshVertex> fallRockVertices = Game::MakeFallRockVertices(Game::FindSiteModelDirectory(ExecutableDirectory()));
  const StillMesh fallRock = MakeStillMesh(graphics, fallRockVertices);
  // What grows on the land (ADR-080): a model for each kind that stands anywhere, drawn once for each place.
  // A kind whose model is missing is not drawn, and its trunks stop shots all the same.
  std::vector<PlantMesh> plants;
  plants.reserve(Game::PLANT_KIND_COUNT);
  for (std::size_t number = 0; number < Game::PLANT_KIND_COUNT; ++number)
  {
    const auto kind = static_cast<Game::PlantKind>(number);
    const std::vector<Neuron::MeshCopy> copies = Game::MakePlantCopies(arena.Plants(), kind);
    const std::vector<Neuron::MeshVertex> vertices = copies.empty()
                                                       ? std::vector<Neuron::MeshVertex>{}
                                                       : Game::MakePlantVertices(Game::FindSiteModelDirectory(ExecutableDirectory()), kind);
    if (vertices.empty())
    {
      continue;
    }
    Neuron::FaceMesh model(graphics, Neuron::MakeIndexedMesh(vertices));
    plants.push_back({.model = std::move(model), .copies = Neuron::FaceCopies(graphics, copies), .shadowed = !Game::IsFarTree(kind)});
  }
  // Where the camera was when the shadows of all of these were drawn last (ADR-092).
  XMFLOAT3 stillShadowMiddle{};
  // The sea (ADR-107): its waves are made in its shaders, and calmed by how deep the pack says it is.
  const Game::SeaDepths& seaDepths = arena.SeaDepthMap();
  const Neuron::SeaPipeline seaPipeline(graphics,
                                        {.firstXMeters = seaDepths.firstXMeters,
                                         .firstZMeters = seaDepths.firstZMeters,
                                         .stepMeters = seaDepths.stepMeters,
                                         .side = seaDepths.side,
                                         .depthMeters = seaDepths.depthMeters},
                                        arena.SeaMeters().value_or(0.0f));
  // The falling water is made in its shaders from a line and a landing (ADR-105).
  const std::vector<Neuron::Cascade> cascades = Game::CascadesOf(arena.Falls(), arena.River());
  // The river (ADR-106): its facets and how the water runs through them are the pack's, and the falls are seen in it.
  const Neuron::RiverPipeline riverPipeline(graphics, Game::MakeRiverCorners(arena.RiverSurface()), arena.RiverSurface().triangles,
                                            Game::CascadesAtTheRiver(cascades, arena.River()));
  const Neuron::Mesh soldier(graphics, MakeSoldierVertices());
  const Neuron::Mesh runner(graphics, MakeRunnerVertices(RUNNER_COLOR));
  const Neuron::Mesh runnerStriking(graphics, MakeRunnerVertices(RUNNER_STRIKING_COLOR));

  // The skinned soldier, read from deployed Assets (ADR-019). Without the models, the fight is drawn with
  // the boxes instead of not at all.
  Game::SoldierRig rig;
  std::optional<Game::SoldierCast> cast;
  std::optional<Game::SoldierRenderer> soldiers;
  if (Game::SoldierRig::Load(Game::FindSoldierModelDirectory(ExecutableDirectory()), rig))
  {
    cast.emplace(rig);
    soldiers.emplace(graphics, rig);
  }
  // The case of a Recover order and the harness on the carrier's back (ADR-108). They hang from a bone, so they are drawn with
  // the soldiers' pipeline. Without the soldier the case floats before the carrier, as it did.
  std::optional<Game::CaseHarness> caseHarness;
  std::optional<Game::CaseHarnessRenderer> caseHarnessRenderer;
  if (soldiers.has_value() && cases.has_value())
  {
    caseHarness.emplace(rig);
    caseHarnessRenderer.emplace(graphics, rig, *siteModels.Find(Game::SitePieceKind::Case));
  }
  // The runner's model lies beside the soldier's and is drawn with the soldiers' pipeline (ADR-036).
  // Without either, a runner is drawn as its box.
  Game::RunnerRig runnerRig;
  std::optional<Game::RunnerPack> pack;
  std::optional<Game::RunnerRenderer> runners;
  if (soldiers.has_value() && Game::RunnerRig::Load(Game::FindSoldierModelDirectory(ExecutableDirectory()), runnerRig))
  {
    pack.emplace(runnerRig);
    runners.emplace(graphics, runnerRig);
  }

  // What tells the player how the fight stands: sounds, and a HUD (ADR-021, ADR-051). The sounds
  // are the files that sounds.json names, read from deployed Assets (ADR-038); one that is missing is made in code.
  Neuron::SoundDevice sound;
  std::vector<std::string> soundProblems;
  const std::filesystem::path soundDirectory = Game::FindSoundDirectory(ExecutableDirectory());
  Game::CombatAudio audio(sound, arena, Game::LoadSoundTable(soundDirectory, soundProblems), soundDirectory);
  soundProblems.insert(soundProblems.end(), audio.Problems().begin(), audio.Problems().end());
  // The icons of the HUD, read from deployed Assets (ADR-050).
  const std::vector<Neuron::DdsImage> hudIcons = Game::LoadHudIcons(Game::FindHudIconDirectory(ExecutableDirectory()));
  // The ground from above, which is what the minimap shows (ADR-051).
  const std::vector<Neuron::DdsImage> relief{Game::MakeGroundRelief(arena.Ground())};
  Neuron::OverlayPipeline overlay(graphics, hudIcons, relief);
  Game::Hud hud(!hudIcons.empty());
  std::vector<Neuron::OverlayVertex> hudVertices;
  // What is said about orders, and the panel of the hub's terminal (ADR-037). Both say nothing on ground without a hub.
  Game::OrderGuide guide(!hudIcons.empty());
  Game::OrderPanel panel;
  // The menu that Escape opens over all of it (ADR-087).
  Game::LeaveMenu menu;
  // The textures of the fight's lights, read from deployed Assets (ADR-027). Without them the lights are
  // drawn as the plain shapes they were before there were textures.
  const std::vector<Neuron::DdsImage> effectTextures = Game::LoadEffectTextures(Game::FindEffectTextureDirectory(ExecutableDirectory()));
  Neuron::EffectPipeline effectPipeline(graphics, effectTextures);
  Game::CombatEffects effects(arena);
  std::vector<Neuron::EffectVertex> effectVertices;

  // The server, on its own thread, and the one way to it: QUIC on localhost, behind the pretended network (ADR-017).
  // Declared in the order they must outlive each other.
  const Neuron::QuicApi quic;
  if (!quic.IsOpen())
  {
    throw std::runtime_error("MsQuic could not be opened.");
  }
  const std::unique_ptr<Game::ServerHost> server = Game::ServerHost::Start(quic, arena, 0, SavePath());
  if (server == nullptr)
  {
    throw std::runtime_error("The server could not be started.");
  }
  // The server's certificate is one it made for itself a moment ago, so there is nothing to check it against (ADR-011).
  const std::unique_ptr<Neuron::QuicConnection> connection =
    Neuron::QuicConnection::Connect(quic, "localhost", server->Port(), Neuron::ServerTrust::DevelopmentSkipValidation);
  if (connection == nullptr)
  {
    throw std::runtime_error("The connection to the server could not be started.");
  }
  Neuron::DelayedTransport link(*connection, PRETEND_LINK_SEED);
  link.SetConditions(PRETEND_LINK);
  Game::GameClient client(arena);
  client.Attach(link);

  Neuron::FlatPipeline::FrameDesc frame;
  XMStoreFloat3(&frame.towardSun, XMVector3Normalize(TOWARD_SUN));
  frame.sunColor = SUN_COLOR;
  frame.skyColor = SKY_LIGHT_COLOR;
  frame.groundColor = GROUND_LIGHT_COLOR;
  frame.fogColor = HORIZON_COLOR;
  frame.zenithColor = ZENITH_COLOR;
  frame.fogPerMeter = FOG_PER_METER;
  // And it closes at the end of sight, so that the sea goes into the sky and has no edge.
  frame.fogEndMeters = Neuron::Camera{}.farMeters;
  const Neuron::SkyPipeline::SkyDesc skyDesc{.horizonColor = HORIZON_COLOR,
                                             .zenithColor = ZENITH_COLOR,
                                             .cloudLitColor = CLOUD_LIT_COLOR,
                                             .cloudShadeColor = CLOUD_SHADE_COLOR,
                                             .towardSun = frame.towardSun};

  window.SetMouseGrab(true);
  PlayerControls controls{.yawRadians = StartYawRadians(arena)};
  // The camera's place, for setting by eye: the arrow keys raise and lower it and move it across,
  // Page Up and Page Down move it away and closer, and Home puts it back. The run report says where it was left.
  Game::ChaseRig chase;
  Game::KickSpring cameraKick(Game::CAMERA_KICK_PEAK_SECONDS, Game::MOST_CAMERA_KICK_METERS);
  PressedKey styleKey(VK_F11);
  PressedKey linkKey(VK_F2);
  PressedKey earsKey(VK_F3);
  // F5 makes the soldiers easier and F6 harder, one step of five at a time. The run report says where it was left.
  PressedKey easierKey(VK_F5);
  PressedKey harderKey(VK_F6);
  // F9 reads the ground from its files again and starts the session over, for sculpting: export, press, walk.
  // It ends this session, and its run report is written first.
  PressedKey reloadKey(VK_F9);
  // F8 starts the measured minute of the run report (ADR-023), and starts it over. Windows' own sound says that it has
  // begun and that it is over. The picture is the same with it and without.
  PressedKey measureKey(VK_F8);
  RunEnd end = RunEnd::Quit;
  // E opens the terminal's panel from within reach of it, and closes it. While it is open the mouse moves
  // its pointer, a click takes the offer under it, and the soldier stands still: the fight does not pause.
  PressedKey useKey('E');
  PressedKey clickKey(VK_LBUTTON);
  // Escape goes one step back: it closes the terminal's panel, and otherwise opens the menu and closes it.
  PressedKey escapeKey(VK_ESCAPE);
  std::vector<Game::SoldierView> others;
  std::vector<Game::SoldierView> upright; // those of `others` that are drawn as soldiers
  std::vector<BoxedBody> boxes;           // and those that have no model

  const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point lastFrame = start;
  float secondsSinceTick = 0.0f;
  std::uint64_t clientTicks = 0;
  Game::FightTally tally;
  GpuRecord gpu;
  bool hasDrawn = false;
  while (window.PumpMessages())
  {
    if (escapeKey.WasPressed(window))
    {
      if (panel.IsOpen())
      {
        panel.Close();
      }
      else if (menu.IsOpen())
      {
        menu.Close();
      }
      else
      {
        menu.Open(window.WidthPixels(), window.HeightPixels());
      }
    }
    if (reloadKey.WasPressed(window))
    {
      end = RunEnd::Again;
      break;
    }
    // F11 goes between borderless and a framed window.
    if (styleKey.WasPressed(window))
    {
      window.SetStyle(window.CurrentStyle() == Neuron::Window::Style::Borderless ? Neuron::Window::Style::Framed
                                                                                 : Neuron::Window::Style::Borderless);
    }
    // F2 takes the pretended network away and puts it back, to feel the difference.
    if (linkKey.WasPressed(window))
    {
      link.SetConditions(link.Conditions().delayMilliseconds == 0 ? PRETEND_LINK : Neuron::LinkConditions{});
    }
    // F3 goes between sound made for headphones and plain left and right, to hear what the first one adds.
    if (earsKey.WasPressed(window))
    {
      sound.SetHeadRelated(!sound.IsHeadRelated());
    }
    if (easierKey.WasPressed(window) && server->Difficulty() > Game::EASIEST_DIFFICULTY)
    {
      server->SetDifficulty(static_cast<std::uint8_t>(server->Difficulty() - 1));
    }
    if (harderKey.WasPressed(window))
    {
      server->SetDifficulty(static_cast<std::uint8_t>(server->Difficulty() + 1));
    }
    if (!connection->IsOpen())
    {
      throw std::runtime_error("The connection to the server was lost.");
    }

    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const std::chrono::nanoseconds sinceLastFrame = now - lastFrame;
    const float frameSeconds = std::min(std::chrono::duration<float>(sinceLastFrame).count(), LONGEST_FRAME_SECONDS);
    secondsSinceTick += frameSeconds;
    lastFrame = now;
    link.Advance(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count()));
    const Neuron::Window::MouseDelta mouse = window.TakeMouseDelta();
    const bool atTerminal =
      client.IsPlaying() && Game::IsAlive(client.OwnVitals()) && Game::IsAtTerminal(arena, XMLoadFloat3(&client.OwnMotion().feet));
    const bool usePressed = useKey.WasPressed(window) && !menu.IsOpen();
    const bool clicked = clickKey.WasPressed(window);
    if (panel.IsOpen() && (usePressed || !atTerminal))
    {
      panel.Close();
    }
    else if (!panel.IsOpen() && usePressed && atTerminal)
    {
      panel.Open(window.WidthPixels(), window.HeightPixels());
    }
    else if (usePressed && !atTerminal && client.Board().hasFurther)
    {
      // In the field the same key presses on (ADR-058). The server decides, and the board that comes back says so.
      client.PressOn();
    }
    else if (usePressed && !atTerminal && client.IsPlaying() && Game::IsCarryingCase(client.Board()))
    {
      // And it puts the case of a Recover order down, or lifts it where it lies (ADR-097). The server decides here too.
      client.HandleCase(false);
    }
    else if (usePressed && !atTerminal && client.IsPlaying() && Game::IsAlive(client.OwnVitals()) &&
             Game::IsAtCase(client.Board(), XMLoadFloat3(&client.OwnMotion().feet)))
    {
      client.HandleCase(true);
    }
    if (menu.IsOpen())
    {
      menu.Pointer().Move(static_cast<float>(mouse.xPixels), static_cast<float>(mouse.yPixels), window.WidthPixels(),
                          window.HeightPixels());
      if (const std::optional<Game::LeaveChoice> choice = menu.Pointed(window.WidthPixels(), window.HeightPixels());
          clicked && choice.has_value())
      {
        if (*choice == Game::LeaveChoice::Quit)
        {
          window.Close();
        }
        else
        {
          menu.Close();
        }
      }
    }
    else if (panel.IsOpen())
    {
      panel.MovePointer(static_cast<float>(mouse.xPixels), static_cast<float>(mouse.yPixels), window.WidthPixels(), window.HeightPixels());
      if (clicked)
      {
        if (const std::optional<std::size_t> offer = panel.Pointed(window.WidthPixels(), window.HeightPixels(), client.Board()))
        {
          // The server decides. When it gives the order the board that comes back says so, and the way out is marked.
          client.TakeOrder(*offer);
          panel.Close();
        }
        else if (const std::optional<Game::ModuleKind> module =
                   panel.PointedModule(window.WidthPixels(), window.HeightPixels(), client.Board()))
        {
          // Likewise, and the panel stays open: the board that comes back shows the module owned.
          client.BuyModule(*module);
        }
      }
    }
    else
    {
      TurnView(controls, window, mouse);
    }
    chase = window.IsKeyDown(VK_HOME) ? Game::ChaseRig{}
                                      : Game::Adjusted(chase, Axis(window, VK_UP, VK_DOWN), Axis(window, VK_RIGHT, VK_LEFT),
                                                       Axis(window, VK_PRIOR, VK_NEXT), frameSeconds);
    if (client.IsPlaying())
    {
      // The ears are the soldier's, turned the way the camera looks (ADR-026).
      const Game::MotionState& own = client.OwnMotion();
      audio.Update(Game::ListenerAt(XMLoadFloat3(&own.feet), XMLoadFloat3(&own.velocity), controls.yawRadians, controls.pitchRadians),
                   frameSeconds);
    }

    // The fight runs at its own pace, thirty ticks a second, however fast the frames come.
    while (secondsSinceTick >= Game::TICK_SECONDS)
    {
      secondsSinceTick -= Game::TICK_SECONDS;
      Game::PlayerInput input{.move = ReadMove(controls, window), .weapon = controls.weapon};
      if (panel.IsOpen() || menu.IsOpen())
      {
        // At the terminal the keys are the panel's, and with the menu open the menu's: the soldier stands.
        input.move.forward = 0.0f;
        input.move.right = 0.0f;
      }
      // So are the buttons, and one that is still down when the panel closes stays the panel's until
      // it is let go: the click that takes an order is not also a burst.
      input.move.buttons = menu.Pointer().ButtonsFor(panel.ButtonsFor(input.move.buttons));
      if (client.IsPlaying())
      {
        // The shot goes to what the crosshair is on, as the player sees it at this tick.
        const XMVECTOR feet = XMLoadFloat3(&client.OwnMotion().feet);
        client.Others(0.0f, others);
        const Game::ChaseView view = Game::PlaceChaseCamera(arena, feet, controls.yawRadians, controls.pitchRadians, chase);
        const Game::CrosshairAim aim = Game::AimThroughCrosshair(arena, view, feet, others);
        hud.SetAimBlocked(aim.shotBlocked);
        input.aimYawOffsetRadians = aim.yawOffsetRadians;
        input.aimPitchOffsetRadians = aim.pitchOffsetRadians;
      }
      client.Step(input);
      ++clientTicks;
      if (client.IsPlaying())
      {
        // Each event is there for this one step, so it is heard and shown here or never.
        audio.Play(client.Events(), client.Own());
        // What the order has set going: the case, and a generator that is being shut off (ADR-109).
        audio.FollowDanger(client.Board(), client.Own(), Game::IsAlive(client.OwnVitals()), Game::TICK_SECONDS);
        tally.Count(client.Events(), client.Own());
        hud.Step(client.OwnVitals(), client.Events(), client.Own(), input.weapon);
        hud.FollowTarget(client.NewestOthers());
        hud.SetModules(client.OwnMotion().energyPoints, client.Board().modules);
        guide.Step(client.Board());
        if (cast.has_value())
        {
          cast->Play(client.Events());
        }
        if (pack.has_value())
        {
          pack->Play(client.Events());
        }
        // What the server reports is old by the trip there and back, and the player's own soldier is not.
        effects.Play(client.Events(), {.own = client.Own(),
                                       .leadSeconds = static_cast<float>(client.LeadTicks()) * Game::TICK_SECONDS,
                                       .cast = cast.has_value() ? &*cast : nullptr,
                                       .ownAhead = client.FiredAhead(),
                                       .others = others});
        for (const Game::CombatEvent& event : client.Events())
        {
          if (event.kind == Game::CombatEventKind::Fired && event.source == client.Own())
          {
            cameraKick.Kick(Game::CameraKickMeters(event.weapon));
          }
        }
      }
    }

    if (window.IsMinimized())
    {
      // Nothing to draw into. The fight goes on, so the loop does not sleep for long.
      Sleep(10);
      continue;
    }

    // Between two ticks everything is drawn part of the way from the last to the next.
    const float stepFraction = secondsSinceTick / Game::TICK_SECONDS;
    XMFLOAT3 ownFeet;
    XMStoreFloat3(&ownFeet, client.OwnFeet(stepFraction));
    const CameraPose pose{.feet = ownFeet, .yawRadians = controls.yawRadians, .pitchRadians = controls.pitchRadians};
    if (measureKey.WasPressed(window) && client.IsPlaying())
    {
      gpu.minute.emplace(MeasuredMinute{.from = pose, .to = pose, .start = now, .nextMemoryLook = now});
      MessageBeep(MB_OK);
    }
    else if (gpu.minute.has_value() && !gpu.minute->isOver)
    {
      gpu.minute->to = pose;
      if (now - gpu.minute->start >= MEASURED_DURATION)
      {
        gpu.minute->isOver = true;
        MessageBeep(MB_OK);
      }
    }
    MeasuredMinute* const minute = gpu.minute.has_value() && !gpu.minute->isOver ? &*gpu.minute : nullptr;
    if (minute != nullptr && now >= minute->nextMemoryLook)
    {
      minute->mostVideoMemoryBytes = std::max(minute->mostVideoMemoryBytes, graphics.VideoMemoryNow().usedBytes);
      minute->nextMemoryLook = now + std::chrono::seconds(1);
    }
    const Game::ChaseView view = Game::PlaceChaseCamera(arena, XMLoadFloat3(&ownFeet), controls.yawRadians, controls.pitchRadians, chase);
    Neuron::Camera camera;
    // A shot of the player's kicks what is drawn. What the crosshair is on is worked out from the camera at rest.
    cameraKick.Advance(frameSeconds);
    XMStoreFloat3(&camera.positionMeters, Game::KickedEye(view, cameraKick.Offset()));
    camera.yawRadians = view.yawRadians;
    camera.pitchRadians = view.pitchRadians;

    graphics.Resize(window.WidthPixels(), window.HeightPixels());
    halo.Resize(graphics);
    const float aspect = static_cast<float>(graphics.WidthPixels()) / static_cast<float>(graphics.HeightPixels());
    XMStoreFloat4x4(&frame.viewProjection, Neuron::ViewProjection(camera, aspect));
    frame.cameraPositionMeters = camera.positionMeters;

    // Who is drawn, and in which pose. The shadow map and the picture draw the same bodies.
    boxes.clear();
    frame.lightCount = 0;
    frame.shadeCount = 0;
    if (client.IsPlaying())
    {
      // Everyone to draw: the others as the client shows them, and the player's own soldier as predicted.
      client.Others(stepFraction, others);
      others.push_back({.id = client.Own(),
                        .feet = ownFeet,
                        .yawRadians = controls.yawRadians,
                        .pitchRadians = controls.pitchRadians,
                        .shieldPoints = client.OwnVitals().shieldPoints,
                        .platingPoints = client.OwnVitals().platingPoints,
                        .weapon = controls.weapon,
                        .dashing = client.OwnMotion().dashTicksLeft > 0});
      upright.clear();
      for (const Game::SoldierView& other : others)
      {
        // Without its model a body is a box, and a fallen one is gone. Zero plating is how a snapshot says a body has fallen.
        const bool stands = other.platingPoints > 0.0f;
        if (other.kind == Game::BodyKind::Soldier)
        {
          upright.push_back(other);
          if (stands && !cast.has_value())
          {
            boxes.push_back({.mesh = &soldier, .world = MovedTo(other.feet)});
          }
        }
        else if (stands && !pack.has_value())
        {
          boxes.push_back({.mesh = other.windUp > 0.0f ? &runnerStriking : &runner, .world = RunnerBoxWorld(other)});
        }
      }
      if (cast.has_value())
      {
        // The cast reads the gait from how far the feet moved, so it gets the feet as drawn and the frame's real time.
        cast->Advance(frameSeconds, upright);
      }
      if (caseHarness.has_value())
      {
        const Game::SoldierCast::Member* const own = cast->Find(client.Own());
        caseHarness->Update(own != nullptr ? XMLoadFloat4x4(&own->modelToWorld) : XMMatrixIdentity(), frameSeconds, client.Board(), arena,
                            own != nullptr ? &own->animator : nullptr);
      }
      if (pack.has_value())
      {
        // The pack takes its runners out of everyone shown.
        pack->Advance(frameSeconds, others);
      }
      effects.Advance(frameSeconds, others, client.Own());
      // Each bolt of another soldier hums where it is drawn (ADR-029).
      audio.FollowBolts(effects.Bolts(), client.Own());
      audio.FollowBodies(others, client.Own());
      // What they throw on the ground and on who stands near (ADR-102) is part of the light of the whole frame.
      frame.lightCount = static_cast<std::uint32_t>(effects.Lights(frame.lights, XMLoadFloat3(&frame.cameraPositionMeters)));
      frame.shadeCount = static_cast<std::uint32_t>(Game::ShadesOf(others, XMLoadFloat3(&frame.cameraPositionMeters), frame.shades));
    }

    ID3D12GraphicsCommandList* const commandList = graphics.BeginFrame();
    // What the sun does not reach (ADR-048). The land, the buildings and the sun never move, so their map stands until
    // the camera has left the middle of it (ADR-092): sites a kilometer apart in one map would be shaded in texels of 30 cm.
    if (!shadows.HasStill() || Neuron::HasLeftStillShadow(stillShadowMiddle, camera.positionMeters))
    {
      stillShadowMiddle = camera.positionMeters;
      ++gpu.stillShadowDraws;
      shadows.BeginStill(commandList,
                         Neuron::MakeStillShadowView(frame.towardSun, stillShadowMiddle,
                                                     {Neuron::ShadowMaps::STILL_WIDTH_TEXELS, Neuron::ShadowMaps::STILL_HEIGHT_TEXELS},
                                                     groundVertices, TALLEST_ON_THE_LAND_METERS));
      shadows.Draw(commandList, ground.mesh, IDENTITY);
      shadows.Draw(commandList, site.mesh, IDENTITY);
      shadows.Draw(commandList, fallRock.mesh, IDENTITY);
      for (const PlantMesh& plant : plants)
      {
        if (plant.shadowed)
        {
          shadows.Draw(commandList, plant.model, plant.copies);
        }
      }
      shadows.End(commandList);
    }
    shadows.BeginMoving(commandList, graphics.FrameIndex(),
                        Neuron::MakeMovingShadowView(frame.towardSun, camera, Neuron::ShadowMaps::MOVING_SIZE_TEXELS));
    for (const BoxedBody& box : boxes)
    {
      shadows.Draw(commandList, *box.mesh, box.world);
    }
    if (client.IsPlaying() && cast.has_value() && soldiers.has_value())
    {
      soldiers->DrawShadows(commandList, shadows, *cast);
      if (pack.has_value() && runners.has_value())
      {
        runners->DrawShadows(commandList, shadows, *pack);
      }
      if (caseHarnessRenderer.has_value())
      {
        caseHarnessRenderer->DrawShadows(commandList, shadows, *caseHarness);
      }
    }
    shadows.End(commandList);

    graphics.BeginPicture();
    pipeline.Begin(commandList, graphics.FrameIndex(), frame, shadows);
    for (const BoxedBody& box : boxes)
    {
      pipeline.Draw(commandList, *box.mesh, box.world);
    }
    // What stands still is drawn with shared corners (ADR-068), after everything the flat pipeline draws:
    // the face pipeline binds a pipeline of its own in the flat pipeline's light.
    facePipeline.Begin(commandList, graphics.FrameIndex(), pipeline);
    for (const StillMesh* still : {&ground, &farLand, &site, &fallRock})
    {
      facePipeline.Draw(commandList, still->mesh, IDENTITY);
    }
    for (const PlantMesh& plant : plants)
    {
      facePipeline.Draw(commandList, plant.model, plant.copies);
    }
    if (jumpField.has_value())
    {
      jumpField->copies.Set(graphics.FrameIndex(), Game::MakeJumpFieldCopies(arena, client.Board()));
      facePipeline.Draw(commandList, jumpField->model, jumpField->copies);
    }
    if (generatorCore.has_value())
    {
      const double seconds = std::chrono::duration<double>(now - start).count();
      generatorCore->copies.Set(graphics.FrameIndex(), Game::MakeGeneratorCoreCopies(arena, client.Board(), seconds));
      facePipeline.Draw(commandList, generatorCore->model, generatorCore->copies);
    }
    if (cases.has_value())
    {
      const bool harnessHasIt = caseHarness.has_value() && client.IsPlaying() && caseHarness->IsShown();
      cases->copies.Set(graphics.FrameIndex(), harnessHasIt ? Game::MakeOtherCaseCopies(arena, client.Board())
                                                            : Game::MakeCaseCopies(arena, client.Board(), ownFeet, controls.yawRadians));
      facePipeline.Draw(commandList, cases->model, cases->copies);
    }
    if (client.IsPlaying() && cast.has_value() && soldiers.has_value())
    {
      soldiers->Draw(commandList, graphics.FrameIndex(), frame, shadows, *cast, client.Own());
      if (pack.has_value() && runners.has_value())
      {
        // The runners share the soldiers' pipeline, which this frame has begun.
        runners->Draw(commandList, soldiers->Pipeline(), *pack);
      }
      if (caseHarnessRenderer.has_value())
      {
        caseHarnessRenderer->Draw(commandList, soldiers->Pipeline(), *caseHarness);
      }
    }
    // Behind everything solid, and under the lights of the fight.
    sky.Draw(commandList, camera, aspect, skyDesc);
    // Water lets what is behind it through (ADR-110), so all of that is drawn first.
    // How the sea, the river and the falls move is a matter of the time alone.
    const double waterSeconds = std::chrono::duration<double>(now - start).count();
    seaPipeline.Draw(commandList, pipeline.FrameConstantsOnGpu(graphics.FrameIndex()), shadows, waterSeconds);
    riverPipeline.Draw(commandList, pipeline.FrameConstantsOnGpu(graphics.FrameIndex()), shadows, waterSeconds);
    cascadePipeline.DrawWater(commandList, pipeline.FrameConstantsOnGpu(graphics.FrameIndex()), cascades, waterSeconds);
    cascadePipeline.DrawMist(commandList, pipeline.FrameConstantsOnGpu(graphics.FrameIndex()), cascades, waterSeconds);
    if (client.IsPlaying())
    {
      // The lights of the fight go over everything solid and under the HUD.
      if (effectTextures.empty())
      {
        effects.Build(effectVertices);
      }
      else
      {
        effects.Build(effectVertices, XMLoadFloat3(&frame.cameraPositionMeters));
      }
      effectPipeline.Draw(commandList, graphics.FrameIndex(), frame, effectVertices);
    }
    graphics.EndPicture();
    halo.Build(commandList);
    graphics.BeginScreen();
    halo.Compose(commandList);
    hudVertices.clear();
    if (client.IsPlaying())
    {
      hud.Build(graphics.WidthPixels(), graphics.HeightPixels(), stepFraction, controls.yawRadians, hudVertices);
      // Over the HUD: what the order asks and where it is, and over that the terminal's panel when it is open.
      guide.Build(graphics.WidthPixels(), graphics.HeightPixels(), client.Board(), arena,
                  {.viewProjection = frame.viewProjection,
                   .ownFeet = ownFeet,
                   .yawRadians = controls.yawRadians,
                   .standing = client.FightStanding().soldiers,
                   .showsPrompt = atTerminal && !panel.IsOpen() && !menu.IsOpen()},
                  hudVertices);
      panel.Build(graphics.WidthPixels(), graphics.HeightPixels(), client.Board(), arena, hudVertices);
    }
    // Over everything, and also before the server has answered: there is always a way out.
    menu.Build(graphics.WidthPixels(), graphics.HeightPixels(), hudVertices);
    overlay.Draw(commandList, graphics.FrameIndex(), graphics.WidthPixels(), graphics.HeightPixels(), hudVertices);
    // Only frames that were drawn are counted, and the first has no frame before it.
    const bool hasFrameBefore = std::exchange(hasDrawn, true);
    const std::chrono::nanoseconds cpuWork = std::chrono::steady_clock::now() - now;
    graphics.EndFrame();
    const std::optional<Neuron::GraphicsDevice::GpuTime> time = graphics.TakeGpuTime();
    for (FrameTimes* times : {&gpu.session, minute != nullptr ? &minute->times : nullptr})
    {
      if (times == nullptr)
      {
        continue;
      }
      // The frame that starts the minute ends an interval from before it.
      if (hasFrameBefore && (minute == nullptr || times != &minute->times || now != minute->start))
      {
        times->frameInterval.Add(sinceLastFrame);
      }
      times->cpuWork.Add(cpuWork);
      if (time.has_value())
      {
        times->shadows.Add(time->beforePicture);
        times->picture.Add(time->picture);
        times->screen.Add(time->afterPicture);
        times->wholeGpu.Add(time->beforePicture + time->picture + time->afterPicture);
      }
    }
  }
  gpu.widthPixels = graphics.WidthPixels();
  gpu.heightPixels = graphics.HeightPixels();
  gpu.adapterName = graphics.AdapterName();
  gpu.videoMemory = graphics.VideoMemoryNow();
  for (const StillMesh* still : {&ground, &site, &farLand, &fallRock})
  {
    ++gpu.stillMeshes.meshes;
    gpu.stillMeshes.triangles += still->mesh.TriangleCount();
    gpu.stillMeshes.listedBytes += still->listedBytes;
    gpu.stillMeshes.sharedBytes += still->mesh.Bytes();
    gpu.stillMeshes.mixedFaces += still->mixedFaces;
  }
  for (const Neuron::Cascade& cascade : cascades)
  {
    ++gpu.water.cascades;
    gpu.water.cascadeTriangles += Neuron::TrianglesOf(Neuron::PiecesOf(cascade));
  }
  gpu.water.riverTriangles = riverPipeline.TriangleCount();
  gpu.water.seaTriangles = seaPipeline.TriangleCount();
  for (const PlantMesh& plant : plants)
  {
    ++gpu.plants.models;
    gpu.plants.copies += plant.copies.Count();
    gpu.plants.triangles += std::uint64_t{plant.model.TriangleCount()} * plant.copies.Count();
    gpu.plants.bytes += plant.model.Bytes() + plant.copies.Bytes();
  }

  WriteRunReport(server->PaceSoFar(), client, clientTicks, chase, tally, server->Difficulty(), gpu, soundProblems);
  // What this session put on the GPU is let go when it returns, and the last frame may still be drawing with it.
  graphics.WaitForGpu();
  return end;
}

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int)
{
  try
  {
    while (Run() == RunEnd::Again)
    {
      // A window that is closed says so to the whole thread. The next session's window must not hear it.
      MSG message{};
      while (PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE) != FALSE)
      {
      }
    }
    return 0;
  }
  catch (const std::exception& fault)
  {
    MessageBoxA(nullptr, fault.what(), "Vector:Dawn", MB_OK | MB_ICONERROR);
    return 1;
  }
}
