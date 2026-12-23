#include "pch.h"

#include "Arena.h"
#include "ArenaMesh.h"
#include "BodyKind.h"
#include "Box.h"
#include "Camera.h"
#include "ChaseCamera.h"
#include "CombatAudio.h"
#include "CombatEffects.h"
#include "DdsImage.h"
#include "DelayedTransport.h"
#include "EffectPipeline.h"
#include "FightTally.h"
#include "EffectTexture.h"
#include "FacePipeline.h"
#include "FlatPipeline.h"
#include "GameClient.h"
#include "GraphicsDevice.h"
#include "GroundFlight.h"
#include "GroundRelief.h"
#include "HaloPipeline.h"
#include "Hud.h"
#include "HudIcon.h"
#include "IndexedMesh.h"
#include "LightSpill.h"
#include "Mesh.h"
#include "Order.h"
#include "OrderGuide.h"
#include "OrderPanel.h"
#include "OverlayPipeline.h"
#include "QuicApi.h"
#include "QuicConnection.h"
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
#include "TiledGround.h"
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

// The ways F4 goes through to draw the ground (ADR-056): as one mesh, which is how the game is played, and
// in tiles whose versions may be this many pixels off on screen.
constexpr std::uint32_t GROUND_WAY_COUNT = 4;
constexpr std::array<float, GROUND_WAY_COUNT> GROUND_WAY_PIXELS{0.0f, 1.0f, 2.0f, 4.0f};

// The flight F7 starts (ADR-056): around the ground that is drawn in tiles, once in every way and along
// the same path, because what F4 counts is whatever was looked at while a way was on. Once around is 30
// seconds on every machine, slow enough to see the ground change its version.
constexpr Game::GroundFlightDesc GROUND_FLIGHT{.ways = GROUND_WAY_COUNT, .settleSeconds = 0.5f, .countedSeconds = 30.0f};
constexpr float GROUND_FLIGHT_PITCH_RADIANS = -0.2f;

// How long the GPU was at work on the frames of a run, and how large the last of them was.
struct GpuRecord
{
  Game::StepRecord shadows;
  Game::StepRecord picture;
  Game::StepRecord screen;
  std::uint32_t widthPixels = 0;
  std::uint32_t heightPixels = 0;
  // The frame as the player has it (ADR-023): from one frame's start to the next, and the part of that
  // the CPU was at work before it handed the frame over. The rest is waiting for the screen.
  Game::StepRecord frameInterval;
  Game::StepRecord cpuWork;
  std::string adapterName;
  Neuron::GraphicsDevice::VideoMemory videoMemory;
  // The experiment with the ground in tiles (ADR-056): the picture's time on the GPU and what was drawn of
  // the ground, for each way the ground was drawn in this run.
  struct GroundWay
  {
    Game::StepRecord picture;
    std::uint64_t frames = 0;
    std::uint64_t tiles = 0;
    std::uint64_t triangles = 0;
  };
  std::array<GroundWay, GROUND_WAY_COUNT> groundWays;
  // The same for the frames of the flights F7 started, which are not in the above.
  std::array<GroundWay, GROUND_WAY_COUNT> flightWays;
  // The meshes that stand still, as lists of vertices and with shared corners (ADR-068): what each takes
  // on the GPU, and the picture's time with F8 off and on, on the frames of the ground as one mesh.
  struct SharedMeshes
  {
    std::uint64_t listedBytes = 0;
    std::uint64_t sharedBytes = 0;
    std::uint32_t meshes = 0;
    std::uint32_t meshesShared = 0;
    std::uint32_t mixedFaces = 0;
    Game::StepRecord listedPicture;
    Game::StepRecord sharedPicture;
    std::uint64_t listedFrames = 0;
    std::uint64_t sharedFrames = 0;
  };
  SharedMeshes sharedMeshes;
  std::uint32_t tileCount = 0;
};

// A still mesh a second time, with its corners shared (ADR-068), when none of its triangles has corners
// that disagree; and what it would take either way.
struct SharedMesh
{
  std::optional<Neuron::FaceMesh> mesh;
  std::uint64_t listedBytes = 0;
  std::uint32_t mixedFaces = 0;
};

[[nodiscard]] SharedMesh MakeSharedMesh(Neuron::GraphicsDevice& _graphics, std::span<const Neuron::MeshVertex> _vertices)
{
  const Neuron::IndexedMesh indexed = Neuron::MakeIndexedMesh(_vertices);
  SharedMesh shared{.mesh = std::nullopt, .listedBytes = Neuron::ListedBytes(_vertices.size()), .mixedFaces = indexed.mixedFaces};
  if (indexed.mixedFaces == 0 && !indexed.faces.empty())
  {
    shared.mesh.emplace(_graphics, indexed);
  }
  return shared;
}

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
  out << "graphics, milliseconds of the GPU for each of " << _gpu.picture.Steps() << " frames at " << _gpu.widthPixels << " by "
      << _gpu.heightPixels << ":\n";
  out << "  the shadows of what moves: mean " << _gpu.shadows.MeanMilliseconds() << ", 99% within "
      << _gpu.shadows.QuantileMilliseconds(0.99) << '\n';
  out << "  the picture: mean " << _gpu.picture.MeanMilliseconds() << ", 99% within " << _gpu.picture.QuantileMilliseconds(0.99) << '\n';
  out << "  the halo and the HUD: mean " << _gpu.screen.MeanMilliseconds() << ", 99% within " << _gpu.screen.QuantileMilliseconds(0.99)
      << '\n';
  // What the player has of it. With the screen waited for, a frame cannot be shorter than the screen's own.
  out << "frames, milliseconds from one to the next: mean " << _gpu.frameInterval.MeanMilliseconds() << ", 99% within "
      << _gpu.frameInterval.QuantileMilliseconds(0.99) << ", longest " << _gpu.frameInterval.LongestMilliseconds() << '\n';
  out << "of that, the CPU at work before the frame was handed over: mean " << _gpu.cpuWork.MeanMilliseconds() << ", 99% within "
      << _gpu.cpuWork.QuantileMilliseconds(0.99) << ", longest " << _gpu.cpuWork.LongestMilliseconds() << '\n';
  out << "video memory at the end, megabytes: " << static_cast<double>(_gpu.videoMemory.usedBytes) / BYTES_PER_MEGABYTE << " in use of "
      << static_cast<double>(_gpu.videoMemory.budgetBytes) / BYTES_PER_MEGABYTE << " granted\n\n";
  if (_gpu.tileCount > 0)
  {
    const auto writeWays = [&](const std::array<GpuRecord::GroundWay, GROUND_WAY_COUNT>& _ways)
    {
      for (std::uint32_t way = 0; way < GROUND_WAY_COUNT; ++way)
      {
        const GpuRecord::GroundWay& record = _ways[way];
        if (record.frames == 0)
        {
          continue;
        }
        const double frames = static_cast<double>(record.frames);
        if (way == 0)
        {
          out << "  as one mesh with the far land: ";
        }
        else
        {
          out << "  in tiles within " << GROUND_WAY_PIXELS[way] << " pixels: a frame drew " << static_cast<double>(record.tiles) / frames
              << " tiles and " << static_cast<double>(record.triangles) / frames << " triangles of ground; ";
        }
        out << record.frames << " frames, mean " << record.picture.MeanMilliseconds() << ", 99% within "
            << record.picture.QuantileMilliseconds(0.99) << '\n';
      }
      out << '\n';
    };
    out << "the ground in tiles (F4), of " << _gpu.tileCount << " tiles, and the GPU's milliseconds for the picture:\n";
    writeWays(_gpu.groundWays);
    if (_gpu.flightWays[0].frames > 0)
    {
      out << "the same on a flight around the ground in tiles (F7), every way along the same path for " << GROUND_FLIGHT.countedSeconds
          << " seconds:\n";
      writeWays(_gpu.flightWays);
    }
  }
  if (const GpuRecord::SharedMeshes& shared = _gpu.sharedMeshes; shared.meshes > 0)
  {
    out << "meshes with shared corners (F8): " << shared.meshesShared << " of " << shared.meshes << " still meshes can be drawn so, "
        << shared.mixedFaces << " triangles have corners that disagree; " << static_cast<double>(shared.listedBytes) / BYTES_PER_MEGABYTE
        << " megabytes as lists, " << static_cast<double>(shared.sharedBytes) / BYTES_PER_MEGABYTE << " shared\n";
    if (shared.listedFrames > 0)
    {
      out << "  the picture as lists: " << shared.listedFrames << " frames, mean " << shared.listedPicture.MeanMilliseconds()
          << ", 99% within " << shared.listedPicture.QuantileMilliseconds(0.99) << '\n';
    }
    if (shared.sharedFrames > 0)
    {
      out << "  the picture with shared corners: " << shared.sharedFrames << " frames, mean " << shared.sharedPicture.MeanMilliseconds()
          << ", 99% within " << shared.sharedPicture.QuantileMilliseconds(0.99) << '\n';
    }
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
  Neuron::ShadowMaps shadows(graphics);
  Neuron::HaloPipeline halo(graphics);
  const Neuron::FacePipeline facePipeline(graphics);
  // The ground that is drawn is the one that is stood on: its facets when it has them (ADR-074), and its grid when not.
  const std::vector<Neuron::MeshVertex> groundVertices =
    arena.Facets().has_value() ? Game::MakeFacetVertices(*arena.Facets()) : Game::MakeGroundVertices(arena.Ground());
  const Neuron::Mesh ground(graphics, groundVertices);
  const SharedMesh groundShared = MakeSharedMesh(graphics, groundVertices);
  // The buildings, read from deployed Assets (ADR-030). A piece whose model is missing is drawn as the
  // blocks that stop a shot, so the fight is never against something unseen.
  const std::vector<Neuron::MeshVertex> siteVertices =
    Game::MakeSiteVertices(Game::SiteModels::Load(Game::FindSiteModelDirectory(ExecutableDirectory())), arena.Pieces());
  const Neuron::Mesh site(graphics, siteVertices);
  const SharedMesh siteShared = MakeSharedMesh(graphics, siteVertices);
  pipeline.SetGroundLight(graphics, Game::MakeGroundLight(siteVertices, arena));
  // The land that is only looked at, around the sculpted land whose edge it was built to (ADR-040).
  const std::vector<Neuron::MeshVertex> farLandVertices = Game::MakeFarLandVertices(Game::FindSiteModelDirectory(ExecutableDirectory()));
  const Neuron::Mesh farLand(graphics, farLandVertices);
  const SharedMesh farLandShared = MakeSharedMesh(graphics, farLandVertices);
  // The water of the sculpted land, in the bed that was cut for it (ADR-053).
  const std::vector<Neuron::MeshVertex> riverVertices = Game::MakeRiverVertices(Game::FindSiteModelDirectory(ExecutableDirectory()));
  const Neuron::Mesh river(graphics, riverVertices);
  const SharedMesh riverShared = MakeSharedMesh(graphics, riverVertices);
  // The land for 1,024 m around, in tiles (ADR-056). An experiment: F4 draws it in place of the ground and the far land.
  const std::optional<Game::TiledGround> tiledGround =
    Game::TiledGround::Load(graphics, Game::FindLandscapeDirectory(ExecutableDirectory()) / Game::WIDE_GROUND_FILE);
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
  PressedKey styleKey(VK_F11);
  PressedKey linkKey(VK_F2);
  PressedKey earsKey(VK_F3);
  // F5 makes the soldiers easier and F6 harder, one step of five at a time. The run report says where it was left.
  PressedKey easierKey(VK_F5);
  PressedKey harderKey(VK_F6);
  // F9 reads the ground from its files again and starts the session over, for sculpting: export, press, walk.
  // It ends this session, and its run report is written first.
  PressedKey reloadKey(VK_F9);
  // F4 goes through the ways to draw the ground (ADR-056).
  PressedKey groundKey(VK_F4);
  std::uint32_t groundWay = 0;
  // F7 starts a flight around the ground in tiles, once in every way (ADR-056), and ends one that is under
  // way. The game goes on meanwhile.
  PressedKey flightKey(VK_F7);
  // F8 draws the meshes that stand still with their corners shared (ADR-068), and back. The picture is meant to be the same.
  PressedKey sharedKey(VK_F8);
  bool drawsShared = false;
  std::optional<std::chrono::steady_clock::time_point> flightStart;
  RunEnd end = RunEnd::Quit;
  // E opens the terminal's panel from within reach of it, and closes it. While it is open the mouse moves
  // its pointer, a click takes the offer under it, and the soldier stands still: the fight does not pause.
  PressedKey useKey('E');
  PressedKey clickKey(VK_LBUTTON);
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
    if (window.IsKeyDown(VK_ESCAPE))
    {
      window.Close();
    }
    if (reloadKey.WasPressed(window))
    {
      end = RunEnd::Again;
      break;
    }
    if (groundKey.WasPressed(window) && tiledGround.has_value())
    {
      groundWay = (groundWay + 1) % GROUND_WAY_COUNT;
    }
    if (sharedKey.WasPressed(window))
    {
      drawsShared = !drawsShared;
    }
    if (flightKey.WasPressed(window) && tiledGround.has_value())
    {
      flightStart = flightStart.has_value() ? std::nullopt : std::optional(std::chrono::steady_clock::now());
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
    const bool usePressed = useKey.WasPressed(window);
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
    if (panel.IsOpen())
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
      if (panel.IsOpen())
      {
        // At the terminal the keys are the panel's: the soldier stands.
        input.move.forward = 0.0f;
        input.move.right = 0.0f;
      }
      // So are the buttons, and one that is still down when the panel closes stays the panel's until
      // it is let go: the click that takes an order is not also a burst.
      input.move.buttons = panel.ButtonsFor(input.move.buttons);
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
                                       .cast = cast.has_value() ? &*cast : nullptr});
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
    const Game::ChaseView view = Game::PlaceChaseCamera(arena, XMLoadFloat3(&ownFeet), controls.yawRadians, controls.pitchRadians, chase);
    Neuron::Camera camera;
    camera.positionMeters = view.eyeMeters;
    camera.yawRadians = view.yawRadians;
    camera.pitchRadians = view.pitchRadians;
    // On a flight the picture is taken from the flight's place and in its way, whatever the player does.
    const std::optional<Game::GroundFlightFrame> flight =
      flightStart.has_value() && tiledGround.has_value()
        ? Game::GroundFlightAt(GROUND_FLIGHT, std::chrono::duration<float>(now - *flightStart).count())
        : std::nullopt;
    if (flight.has_value())
    {
      const Game::GroundFlightEye eye = Game::GroundFlightEyeAt(tiledGround->Ground(), flight->around);
      camera.positionMeters = eye.positionMeters;
      camera.yawRadians = eye.yawRadians;
      camera.pitchRadians = GROUND_FLIGHT_PITCH_RADIANS;
    }
    else
    {
      flightStart.reset();
    }
    const std::uint32_t drawnWay = flight.has_value() ? flight->way : groundWay;

    graphics.Resize(window.WidthPixels(), window.HeightPixels());
    halo.Resize(graphics);
    const float aspect = static_cast<float>(graphics.WidthPixels()) / static_cast<float>(graphics.HeightPixels());
    XMStoreFloat4x4(&frame.viewProjection, Neuron::ViewProjection(camera, aspect));
    frame.cameraPositionMeters = camera.positionMeters;

    // Who is drawn, and in which pose. The shadow map and the picture draw the same bodies.
    boxes.clear();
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
      if (pack.has_value())
      {
        // The pack takes its runners out of everyone shown.
        pack->Advance(frameSeconds, others);
      }
    }

    ID3D12GraphicsCommandList* const commandList = graphics.BeginFrame();
    // What the sun does not reach (ADR-048). The land, the buildings and the sun never move, so their map is drawn once.
    if (!shadows.HasStill())
    {
      const std::array<Neuron::Bounds, 2> still{ground.Around(), site.Around()};
      shadows.BeginStill(commandList, Neuron::MakeStillShadowView(frame.towardSun, still));
      shadows.Draw(commandList, ground, IDENTITY);
      shadows.Draw(commandList, site, IDENTITY);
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
    }
    shadows.End(commandList);

    graphics.BeginPicture();
    pipeline.Begin(commandList, graphics.FrameIndex(), frame, shadows);
    // A still mesh is drawn as a list here, or with shared corners after everything the flat pipeline draws.
    std::array<const Neuron::FaceMesh*, 4> sharedToDraw{};
    std::size_t sharedCount = 0;
    const auto drawStill = [&](const Neuron::Mesh& _listed, const SharedMesh& _shared)
    {
      if (drawsShared && _shared.mesh.has_value())
      {
        sharedToDraw[sharedCount++] = &*_shared.mesh;
      }
      else
      {
        pipeline.Draw(commandList, _listed, IDENTITY);
      }
    };
    if (drawnWay == 0)
    {
      drawStill(ground, groundShared);
      drawStill(farLand, farLandShared);
    }
    drawStill(site, siteShared);
    drawStill(river, riverShared);
    for (const BoxedBody& box : boxes)
    {
      pipeline.Draw(commandList, *box.mesh, box.world);
    }
    if (sharedCount > 0)
    {
      // It binds a pipeline of its own in the flat pipeline's light.
      facePipeline.Begin(commandList, graphics.FrameIndex(), pipeline, shadows);
      for (std::size_t index = 0; index < sharedCount; ++index)
      {
        facePipeline.Draw(commandList, *sharedToDraw[index], IDENTITY);
      }
    }
    // A flight's frames are kept apart, and those right after a change are in neither record.
    GpuRecord::GroundWay uncounted;
    GpuRecord::GroundWay* kept = &gpu.groundWays[drawnWay];
    if (flight.has_value())
    {
      kept = flight->counted ? &gpu.flightWays[drawnWay] : &uncounted;
    }
    GpuRecord::GroundWay& groundRecord = *kept;
    ++groundRecord.frames;
    if (drawnWay != 0 && tiledGround.has_value())
    {
      // After everything the flat pipeline draws, because the tiles bind a pipeline of their own in its light.
      const Game::TiledGround::Drawn drawn =
        tiledGround->Draw(commandList, graphics.FrameIndex(), pipeline, shadows,
                          {.viewProjection = frame.viewProjection,
                           .cameraPositionMeters = camera.positionMeters,
                           .pixelsPerMeter = Game::PixelsPerMeterAtOneMeter(camera.verticalFovRadians, graphics.HeightPixels()),
                           .pixelsAllowed = GROUND_WAY_PIXELS[drawnWay]});
      groundRecord.tiles += drawn.tiles;
      groundRecord.triangles += drawn.triangles;
    }
    if (client.IsPlaying() && cast.has_value() && soldiers.has_value())
    {
      soldiers->Draw(commandList, graphics.FrameIndex(), frame, shadows, *cast, client.Own());
      if (pack.has_value() && runners.has_value())
      {
        // The runners share the soldiers' pipeline, which this frame has begun.
        runners->Draw(commandList, soldiers->Pipeline(), *pack);
      }
    }
    // Behind everything solid, and under the lights of the fight.
    sky.Draw(commandList, camera, aspect, skyDesc);
    if (client.IsPlaying())
    {
      // The lights of the fight go over everything solid and under the HUD.
      effects.Advance(frameSeconds, others, client.Own());
      // Each bolt of another soldier hums where it is drawn (ADR-029).
      audio.FollowBolts(effects.Bolts(), client.Own());
      audio.FollowBodies(others, client.Own());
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
    if (client.IsPlaying())
    {
      hud.Build(graphics.WidthPixels(), graphics.HeightPixels(), stepFraction, controls.yawRadians, hudVertices);
      // Over the HUD: what the order asks and where it is, and over that the terminal's panel when it is open.
      guide.Build(graphics.WidthPixels(), graphics.HeightPixels(), client.Board(), arena,
                  {.viewProjection = frame.viewProjection,
                   .ownFeet = ownFeet,
                   .yawRadians = controls.yawRadians,
                   .standing = client.FightStanding().soldiers,
                   .showsPrompt = atTerminal && !panel.IsOpen()},
                  hudVertices);
      panel.Build(graphics.WidthPixels(), graphics.HeightPixels(), client.Board(), arena, hudVertices);
      overlay.Draw(commandList, graphics.FrameIndex(), graphics.WidthPixels(), graphics.HeightPixels(), hudVertices);
    }
    // Only frames that were drawn are counted, and the first has no frame before it.
    if (std::exchange(hasDrawn, true))
    {
      gpu.frameInterval.Add(sinceLastFrame);
    }
    gpu.cpuWork.Add(std::chrono::steady_clock::now() - now);
    graphics.EndFrame();
    if (const std::optional<Neuron::GraphicsDevice::GpuTime> time = graphics.TakeGpuTime())
    {
      gpu.shadows.Add(time->beforePicture);
      gpu.picture.Add(time->picture);
      // The time is of a frame or two ago, which a press of F4 in between puts with the wrong way: a frame in thousands.
      groundRecord.picture.Add(time->picture);
      if (drawnWay == 0 && !flight.has_value())
      {
        GpuRecord::SharedMeshes& record = gpu.sharedMeshes;
        if (drawsShared)
        {
          record.sharedPicture.Add(time->picture);
          ++record.sharedFrames;
        }
        else
        {
          record.listedPicture.Add(time->picture);
          ++record.listedFrames;
        }
      }
      gpu.screen.Add(time->afterPicture);
    }
  }
  gpu.widthPixels = graphics.WidthPixels();
  gpu.heightPixels = graphics.HeightPixels();
  gpu.adapterName = graphics.AdapterName();
  gpu.tileCount = tiledGround.has_value() ? tiledGround->TileCount() : 0;
  gpu.videoMemory = graphics.VideoMemoryNow();
  for (const SharedMesh* shared : {&groundShared, &siteShared, &farLandShared, &riverShared})
  {
    ++gpu.sharedMeshes.meshes;
    gpu.sharedMeshes.listedBytes += shared->listedBytes;
    gpu.sharedMeshes.mixedFaces += shared->mixedFaces;
    if (shared->mesh.has_value())
    {
      ++gpu.sharedMeshes.meshesShared;
      gpu.sharedMeshes.sharedBytes += shared->mesh->Bytes();
    }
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
