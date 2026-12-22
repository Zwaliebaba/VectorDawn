#include "pch.h"

#include "Hud.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId FOE = 9;
constexpr std::uint32_t WIDTH_PIXELS = 1920;
constexpr std::uint32_t HEIGHT_PIXELS = 1080;
constexpr std::uint32_t COLOR_WITHOUT_ALPHA = 0x00FFFFFFU;

[[nodiscard]] Game::CombatEvent EventOf(Game::CombatEventKind _kind, Game::SoldierId _source, Game::SoldierId _target, bool _toHead = false)
{
  return {.kind = _kind, .source = _source, .target = _target, .toHead = _toHead};
}

// A hit whose shot travels toward (`_x`, `_z`).
[[nodiscard]] Game::CombatEvent HitToward(Game::SoldierId _source, Game::SoldierId _target, float _x, float _z, bool _onShield)
{
  return {.kind = Game::CombatEventKind::Hit, .source = _source, .target = _target, .direction = {_x, 0.0f, _z}, .onShield = _onShield};
}

[[nodiscard]] Game::Vitals VitalsOf(float _shieldPoints, float _platingPoints)
{
  return {.shieldPoints = _shieldPoints, .platingPoints = _platingPoints};
}

// One step of a HUD whose player is whole, with these events.
void StepWith(Game::Hud& _hud, const std::vector<Game::CombatEvent>& _events)
{
  _hud.Step(Game::Vitals{}, _events, PLAYER, Game::WeaponKind::PulseRifle);
}

[[nodiscard]] std::vector<Neuron::OverlayVertex> Built(const Game::Hud& _hud, float _stepFraction = 0.0f,
                                                       std::uint32_t _widthPixels = WIDTH_PIXELS,
                                                       std::uint32_t _heightPixels = HEIGHT_PIXELS)
{
  std::vector<Neuron::OverlayVertex> vertices;
  _hud.Build(_widthPixels, _heightPixels, _stepFraction, 0.0f, vertices);
  return vertices;
}

// The box around every vertex of one color, whatever its alpha. `count` is zero when there is none.
struct Extent
{
  std::size_t count = 0;
  float left = 0.0f;
  float top = 0.0f;
  float right = 0.0f;
  float bottom = 0.0f;
  std::uint32_t alpha = 0;
};

[[nodiscard]] Extent ExtentOf(const std::vector<Neuron::OverlayVertex>& _vertices, std::uint32_t _color)
{
  Extent extent;
  for (const Neuron::OverlayVertex& vertex : _vertices)
  {
    if ((vertex.colorSrgb & COLOR_WITHOUT_ALPHA) != (_color & COLOR_WITHOUT_ALPHA))
    {
      continue;
    }
    if (extent.count == 0)
    {
      extent = {.count = 0, .left = vertex.xPixels, .top = vertex.yPixels, .right = vertex.xPixels, .bottom = vertex.yPixels};
    }
    ++extent.count;
    extent.left = std::min(extent.left, vertex.xPixels);
    extent.top = std::min(extent.top, vertex.yPixels);
    extent.right = std::max(extent.right, vertex.xPixels);
    extent.bottom = std::max(extent.bottom, vertex.yPixels);
    extent.alpha = vertex.colorSrgb >> 24U;
  }
  return extent;
}

// The same of the vertices around the crosshair only, where the bars of the target and the wedges are.
[[nodiscard]] Extent NearCrosshair(const std::vector<Neuron::OverlayVertex>& _vertices, std::uint32_t _color)
{
  std::vector<Neuron::OverlayVertex> around;
  std::ranges::copy_if(_vertices, std::back_inserter(around), [](const Neuron::OverlayVertex& _vertex)
                       { return std::hypot(_vertex.xPixels - 960.0f, _vertex.yPixels - 540.0f) < 200.0f; });
  return ExtentOf(around, _color);
}

[[nodiscard]] std::size_t IconCount(const std::vector<Neuron::OverlayVertex>& _vertices, Game::HudIcon _icon)
{
  return static_cast<std::size_t>(std::ranges::count(_vertices, Game::LayerOf(_icon), &Neuron::OverlayVertex::iconLayer)) / 6;
}

// How opaque an icon is that is there once.
[[nodiscard]] std::uint32_t IconAlpha(const std::vector<Neuron::OverlayVertex>& _vertices, Game::HudIcon _icon)
{
  const auto found = std::ranges::find(_vertices, Game::LayerOf(_icon), &Neuron::OverlayVertex::iconLayer);
  return found != _vertices.end() ? found->colorSrgb >> 24U : 0;
}

} // namespace

TEST_CLASS(HudTests)
{
public:
  TEST_METHOD(TheColorsTellThePartsApart)
  {
    // The other tests find a part of the HUD by its color, and so could a later reader of a frame.
    const std::uint32_t colors[] = {Game::HUD_CROSSHAIR_BLOCKED_COLOR,
                                    Game::HUD_OUTLINE_COLOR,
                                    Game::HUD_CROSSHAIR_COLOR,
                                    Game::HUD_BAR_BACK_COLOR,
                                    Game::HUD_SHIELD_COLOR,
                                    Game::HUD_PLATING_COLOR,
                                    Game::HUD_SHIELD_FLASH_COLOR,
                                    Game::HUD_HIT_COLOR,
                                    Game::HUD_HEAD_HIT_COLOR,
                                    Game::HUD_SHIELD_BROKE_COLOR,
                                    Game::HUD_KILL_COLOR,
                                    Game::HUD_WAVE_COLOR,
                                    Game::HUD_SOLDIER_COLOR,
                                    Game::HUD_DEATH_COLOR,
                                    Game::HUD_INK_COLOR,
                                    Game::HUD_DEEP_COLOR,
                                    Game::HUD_SLATE_COLOR,
                                    Game::HUD_LIT_COLOR,
                                    Game::HUD_PALE_COLOR,
                                    Game::HUD_LIME_COLOR,
                                    Game::HUD_RED_COLOR};
    for (std::size_t first = 0; first < std::size(colors); ++first)
    {
      for (std::size_t second = first + 1; second < std::size(colors); ++second)
      {
        Assert::IsTrue((colors[first] & COLOR_WITHOUT_ALPHA) != (colors[second] & COLOR_WITHOUT_ALPHA));
      }
    }
  }

  TEST_METHOD(TheLayoutPutsTheCrosshairInTheMiddleAndTheBarsAtTheTopLeft)
  {
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::AreEqual(1.0f, layout.scale, 0.0f);
    Assert::AreEqual(960.0f, layout.centerX, 0.0f);
    Assert::AreEqual(540.0f, layout.centerY, 0.0f);
    // The shield above the plating, both in the top left corner.
    Assert::AreEqual(layout.shieldBar.left, layout.platingBar.left, 0.0f);
    Assert::AreEqual(layout.shieldBar.right, layout.platingBar.right, 0.0f);
    Assert::IsTrue(layout.shieldBar.left > 0.0f && layout.shieldBar.right < 0.3f * static_cast<float>(WIDTH_PIXELS));
    Assert::IsTrue(layout.shieldBar.top < layout.shieldBar.bottom);
    Assert::IsTrue(layout.shieldBar.bottom < layout.platingBar.top);
    Assert::IsTrue(layout.platingBar.top < layout.platingBar.bottom);
    Assert::IsTrue(layout.platingBar.bottom < 0.15f * static_cast<float>(HEIGHT_PIXELS));
  }

  TEST_METHOD(TheHudGrowsWithThePicture)
  {
    const Game::HudLayout little = Game::LayOutHud(1280, 720);
    const Game::HudLayout large = Game::LayOutHud(3840, 2160);
    Assert::AreEqual(2.0f, large.scale, 0.0f);
    Assert::IsTrue(little.scale < 1.0f);
    Assert::IsTrue(large.shieldBar.right - large.shieldBar.left > little.shieldBar.right - little.shieldBar.left);
  }

  TEST_METHOD(OnAWiderScreenTheCornersAreThoseOfAPictureInTheMiddle)
  {
    const Game::HudLayout usual = Game::LayOutHud(2560, 1440);
    const Game::HudLayout wide = Game::LayOutHud(3440, 1440);
    Assert::AreEqual(usual.scale, wide.scale, 0.0f);
    Assert::AreEqual(usual.centerX - usual.shieldBar.left, wide.centerX - wide.shieldBar.left, 1.0f);
    Assert::AreEqual(usual.right - usual.centerX, wide.right - wide.centerX, 1.0f);
    Assert::IsTrue(wide.left > 400.0f && wide.right < 3040.0f);
  }

  TEST_METHOD(EverythingIsWholeTrianglesInsideThePicture)
  {
    Game::Hud hud;
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::Killed, PLAYER, FOE),
                                                EventOf(Game::CombatEventKind::ShieldBroke, FOE, PLAYER)};
    hud.Step(VitalsOf(40.0f, 70.0f), events, PLAYER, Game::WeaponKind::Autorifle);
    struct Size
    {
      std::uint32_t widthPixels;
      std::uint32_t heightPixels;
    };
    const Size sizes[] = {{640, 360}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {1080, 1920}, {5120, 1440}};
    for (const Size& size : sizes)
    {
      const std::vector<Neuron::OverlayVertex> vertices = Built(hud, 0.25f, size.widthPixels, size.heightPixels);
      Assert::IsFalse(vertices.empty());
      Assert::IsTrue(vertices.size() % 3 == 0);
      Assert::IsTrue(vertices.size() <= Neuron::MAX_OVERLAY_VERTICES);
      for (const Neuron::OverlayVertex& vertex : vertices)
      {
        Assert::IsTrue(vertex.xPixels >= 0.0f && vertex.xPixels <= static_cast<float>(size.widthPixels));
        Assert::IsTrue(vertex.yPixels >= 0.0f && vertex.yPixels <= static_cast<float>(size.heightPixels));
      }
    }
  }

  TEST_METHOD(APictureOfNoSizeHasNoHudAndTheListIsReplaced)
  {
    const Game::Hud hud;
    std::vector<Neuron::OverlayVertex> vertices(5);
    hud.Build(0, 1080, 0.0f, 0.0f, vertices);
    Assert::IsTrue(vertices.empty());
    hud.Build(1920, 1080, 0.0f, 0.0f, vertices);
    const std::size_t once = vertices.size();
    hud.Build(1920, 1080, 0.0f, 0.0f, vertices);
    Assert::IsTrue(vertices.size() == once);
  }

  TEST_METHOD(BeforeTheFirstStepTheBarsAreFull)
  {
    const Game::Hud hud;
    Assert::AreEqual(1.0f, hud.ShieldFraction(), 0.0f);
    Assert::AreEqual(1.0f, hud.PlatingFraction(), 0.0f);
    Assert::IsTrue(hud.Marker() == Game::HitMarker::None);
    Assert::IsFalse(hud.IsShieldFlashing());
  }

  TEST_METHOD(ABarIsAsFullAsWhatItShows)
  {
    Game::Hud hud(false);
    hud.Step(VitalsOf(Game::LIGHT_SHIELD_POINTS * 0.5f, Game::LIGHT_PLATING_POINTS * 0.25f), {}, PLAYER, Game::WeaponKind::PulseRifle);
    Assert::AreEqual(0.5f, hud.ShieldFraction(), 1.0e-6f);
    Assert::AreEqual(0.25f, hud.PlatingFraction(), 1.0e-6f);

    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    const Extent shield = ExtentOf(vertices, Game::HUD_SHIELD_COLOR);
    Assert::IsTrue(shield.count == 6);
    Assert::AreEqual(layout.shieldBar.left, shield.left, 0.0f);
    Assert::AreEqual(layout.shieldBar.top, shield.top, 0.0f);
    Assert::AreEqual(layout.shieldBar.bottom, shield.bottom, 0.0f);
    Assert::AreEqual((layout.shieldBar.left + layout.shieldBar.right) * 0.5f, shield.right, 1.0e-3f);

    const Extent plating = ExtentOf(vertices, Game::HUD_PLATING_COLOR);
    Assert::IsTrue(plating.count == 6);
    Assert::AreEqual(layout.platingBar.left, plating.left, 0.0f);
    Assert::AreEqual(layout.platingBar.left + (layout.platingBar.right - layout.platingBar.left) * 0.25f, plating.right, 1.0e-3f);
  }

  TEST_METHOD(AFullBarFillsItsPlaceAndABackLiesBehindBothBars)
  {
    Game::Hud hud(false);
    StepWith(hud, {});
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::AreEqual(layout.shieldBar.right, ExtentOf(vertices, Game::HUD_SHIELD_COLOR).right, 0.0f);
    Assert::AreEqual(layout.platingBar.right, ExtentOf(vertices, Game::HUD_PLATING_COLOR).right, 0.0f);

    const Extent back = ExtentOf(vertices, Game::HUD_BAR_BACK_COLOR);
    Assert::IsTrue(back.count == 12);
    Assert::AreEqual(layout.shieldBar.left, back.left, 0.0f);
    Assert::AreEqual(layout.platingBar.bottom, back.bottom, 0.0f);
    // The back is drawn before what it lies behind.
    const auto at = [&vertices](std::uint32_t _color)
    { return std::ranges::find(vertices, _color, &Neuron::OverlayVertex::colorSrgb) - vertices.begin(); };
    Assert::IsTrue(at(Game::HUD_BAR_BACK_COLOR) < at(Game::HUD_SHIELD_COLOR));
  }

  TEST_METHOD(AnEmptyBarShowsOnlyItsBack)
  {
    Game::Hud hud(false);
    hud.Step(VitalsOf(0.0f, 50.0f), {}, PLAYER, Game::WeaponKind::PulseRifle);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_SHIELD_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_PLATING_COLOR).count == 6);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_BAR_BACK_COLOR).count == 12);
  }

  TEST_METHOD(ABarIsNeverFullerThanFullNorEmptierThanEmpty)
  {
    Game::Hud hud;
    hud.Step(VitalsOf(Game::LIGHT_SHIELD_POINTS * 3.0f, -20.0f), {}, PLAYER, Game::WeaponKind::PulseRifle);
    Assert::AreEqual(1.0f, hud.ShieldFraction(), 0.0f);
    Assert::AreEqual(0.0f, hud.PlatingFraction(), 0.0f);
  }

  TEST_METHOD(TheCrosshairIsAroundTheMiddleOfThePicture)
  {
    Game::Hud hud;
    StepWith(hud, {});
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    const Extent crosshair = ExtentOf(vertices, Game::HUD_CROSSHAIR_COLOR);
    Assert::IsTrue(crosshair.count > 0);
    Assert::AreEqual(layout.centerX, (crosshair.left + crosshair.right) * 0.5f, 1.0e-3f);
    Assert::AreEqual(layout.centerY, (crosshair.top + crosshair.bottom) * 0.5f, 1.0e-3f);
    Assert::AreEqual(crosshair.right - crosshair.left, crosshair.bottom - crosshair.top, 1.0e-3f);
    Assert::IsTrue(crosshair.right - crosshair.left < 60.0f);

    // Its dark outline is a little larger all round, and drawn first so that the light part lies on it.
    const Extent outline = ExtentOf(vertices, Game::HUD_OUTLINE_COLOR);
    Assert::IsTrue(outline.count == crosshair.count);
    Assert::IsTrue(outline.left < crosshair.left && outline.right > crosshair.right);
    Assert::IsTrue(outline.top < crosshair.top && outline.bottom > crosshair.bottom);
  }

  TEST_METHOD(TheCrosshairSaysWhichRifleIsInHand)
  {
    Game::Hud hud;
    hud.Step(Game::Vitals{}, {}, PLAYER, Game::WeaponKind::PulseRifle);
    const Extent pulse = ExtentOf(Built(hud), Game::HUD_CROSSHAIR_COLOR);
    hud.Step(Game::Vitals{}, {}, PLAYER, Game::WeaponKind::Autorifle);
    const Extent slug = ExtentOf(Built(hud), Game::HUD_CROSSHAIR_COLOR);
    // Four ticks and a dot against four ticks, wider apart.
    Assert::IsTrue(pulse.count == 30);
    Assert::IsTrue(slug.count == 24);
    Assert::IsTrue(slug.right - slug.left > pulse.right - pulse.left);
  }

  TEST_METHOD(TheCrosshairGoesDimWhenCoverWouldStopTheShot)
  {
    Game::Hud hud;
    StepWith(hud, {});
    const Extent clear = ExtentOf(Built(hud), Game::HUD_CROSSHAIR_COLOR);
    hud.SetAimBlocked(true);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    const Extent dim = ExtentOf(vertices, Game::HUD_CROSSHAIR_BLOCKED_COLOR);
    // The same shape in the same place, in the other color.
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_CROSSHAIR_COLOR).count == 0);
    Assert::IsTrue(dim.count == clear.count);
    Assert::AreEqual(clear.left, dim.left, 0.0f);
    Assert::AreEqual(clear.bottom, dim.bottom, 0.0f);
    hud.SetAimBlocked(false);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_CROSSHAIR_BLOCKED_COLOR).count == 0);
  }

  TEST_METHOD(ADeadPlayerHasNoCrosshairAndKeepsTheBars)
  {
    Game::Hud hud(false);
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)};
    hud.Step(VitalsOf(0.0f, 0.0f), events, PLAYER, Game::WeaponKind::PulseRifle);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_CROSSHAIR_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_OUTLINE_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_HIT_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_BAR_BACK_COLOR).count == 12);
  }

  TEST_METHOD(AShotOfThePlayersThatLandsIsMarked)
  {
    Game::Hud hud;
    StepWith(hud, {});
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_HIT_COLOR).count == 0);

    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::Hit);
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const Extent marker = ExtentOf(Built(hud), Game::HUD_HIT_COLOR);
    // Four strokes around the middle, outside the crosshair's own middle.
    Assert::IsTrue(marker.count == 24);
    Assert::AreEqual(layout.centerX, (marker.left + marker.right) * 0.5f, 1.0e-3f);
    Assert::AreEqual(layout.centerY, (marker.top + marker.bottom) * 0.5f, 1.0e-3f);
    Assert::IsTrue(marker.alpha == 255);
  }

  TEST_METHOD(TheMarkFadesAndIsGone)
  {
    Game::Hud hud;
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    std::uint32_t lastAlpha = 256;
    for (std::uint8_t tick = 0; tick < Game::HIT_MARKER_TICKS; ++tick)
    {
      Assert::IsTrue(hud.Marker() == Game::HitMarker::Hit);
      // It fades within a step as well as from one step to the next.
      const Extent atStep = ExtentOf(Built(hud, 0.0f), Game::HUD_HIT_COLOR);
      const Extent halfway = ExtentOf(Built(hud, 0.5f), Game::HUD_HIT_COLOR);
      Assert::IsTrue(atStep.count == 24);
      Assert::IsTrue(atStep.alpha < lastAlpha);
      Assert::IsTrue(halfway.alpha < atStep.alpha);
      lastAlpha = halfway.alpha;
      StepWith(hud, {});
    }
    Assert::IsTrue(hud.Marker() == Game::HitMarker::None);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_HIT_COLOR).count == 0);
  }

  TEST_METHOD(OnlyThePlayersOwnShotsAreMarked)
  {
    Game::Hud hud;
    // A shot fired, a hit taken, a hit between two others, and whatever a soldier does to itself.
    StepWith(hud, {EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER), EventOf(Game::CombatEventKind::Hit, FOE, PLAYER),
                   EventOf(Game::CombatEventKind::Killed, FOE, FOE + 1), EventOf(Game::CombatEventKind::Hit, PLAYER, PLAYER)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::None);
  }

  TEST_METHOD(EachKindOfHitHasItsOwnMark)
  {
    Game::Hud hud;
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE, true)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::HeadHit);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_HEAD_HIT_COLOR).count == 24);

    StepWith(hud, {EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::ShieldBroke);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_SHIELD_BROKE_COLOR).count == 24);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_HEAD_HIT_COLOR).count == 0);

    StepWith(hud, {EventOf(Game::CombatEventKind::Killed, PLAYER, FOE)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::Kill);
    const Extent kill = ExtentOf(Built(hud), Game::HUD_KILL_COLOR);
    Assert::IsTrue(kill.count == 24);

    // The kill's mark is the largest.
    Game::Hud other;
    StepWith(other, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    const Extent hit = ExtentOf(Built(other), Game::HUD_HIT_COLOR);
    Assert::IsTrue(kill.right - kill.left > hit.right - hit.left);
  }

  TEST_METHOD(OneShotThatHitsBreaksAndKillsIsMarkedAsAKill)
  {
    // The server reports all three for the one shot, in this order (Simulation::Land).
    Game::Hud hud;
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE), EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE),
                   EventOf(Game::CombatEventKind::Killed, PLAYER, FOE)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::Kill);

    // And in any other order.
    Game::Hud reversed;
    StepWith(reversed, {EventOf(Game::CombatEventKind::Killed, PLAYER, FOE), EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    Assert::IsTrue(reversed.Marker() == Game::HitMarker::Kill);
  }

  TEST_METHOD(AKillStaysLongerThanAHitAndANewHitTakesItsPlace)
  {
    Game::Hud hud;
    StepWith(hud, {EventOf(Game::CombatEventKind::Killed, PLAYER, FOE)});
    for (std::uint8_t tick = 0; tick < Game::HIT_MARKER_TICKS; ++tick)
    {
      StepWith(hud, {});
    }
    Assert::IsTrue(hud.Marker() == Game::HitMarker::Kill);

    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    Assert::IsTrue(hud.Marker() == Game::HitMarker::Hit);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_HIT_COLOR).alpha == 255);
  }

  TEST_METHOD(ThePlayersOwnShieldBreakingFlashesItsBar)
  {
    Game::Hud hud;
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::ShieldBroke, FOE, PLAYER)};
    hud.Step(VitalsOf(0.0f, 80.0f), events, PLAYER, Game::WeaponKind::PulseRifle);
    Assert::IsTrue(hud.IsShieldFlashing());
    Assert::IsTrue(hud.Marker() == Game::HitMarker::None);

    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const Extent flash = ExtentOf(Built(hud), Game::HUD_SHIELD_FLASH_COLOR);
    Assert::IsTrue(flash.count == 6);
    Assert::IsTrue(flash.left < layout.shieldBar.left && flash.right > layout.shieldBar.right);
    Assert::IsTrue(flash.bottom < layout.platingBar.top);

    for (std::uint8_t tick = 0; tick < Game::SHIELD_FLASH_TICKS; ++tick)
    {
      Assert::IsTrue(hud.IsShieldFlashing());
      hud.Step(VitalsOf(0.0f, 80.0f), {}, PLAYER, Game::WeaponKind::PulseRifle);
    }
    Assert::IsFalse(hud.IsShieldFlashing());
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_SHIELD_FLASH_COLOR).count == 0);
  }

  TEST_METHOD(AnotherSoldiersShieldBreakingDoesNotFlashThePlayersBar)
  {
    Game::Hud hud;
    StepWith(hud, {EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE), EventOf(Game::CombatEventKind::ShieldBroke, FOE, FOE + 1)});
    Assert::IsFalse(hud.IsShieldFlashing());
  }

  TEST_METHOD(ATallyIsFivesAndOnes)
  {
    Assert::IsTrue(Game::TallyOf(0).fives == 0 && Game::TallyOf(0).ones == 0);
    Assert::IsTrue(Game::TallyOf(4).fives == 0 && Game::TallyOf(4).ones == 4);
    Assert::IsTrue(Game::TallyOf(5).fives == 1 && Game::TallyOf(5).ones == 0);
    Assert::IsTrue(Game::TallyOf(13).fives == 2 && Game::TallyOf(13).ones == 3);
    // A count past the most a tally shows is drawn as the most.
    Assert::IsTrue(Game::TallyOf(Game::MAX_TALLY).fives == 9 && Game::TallyOf(Game::MAX_TALLY).ones == 4);
    Assert::IsTrue(Game::TallyOf(1000000).fives == 9 && Game::TallyOf(1000000).ones == 4);
  }

  TEST_METHOD(BeforeTheFirstWaveNothingStandsAtTheTop)
  {
    Game::Hud hud;
    StepWith(hud, {});
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_WAVE_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_SOLDIER_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_DEATH_COLOR).count == 0);
    // No plate without a row to lie under: only the two bars have a back.
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_BAR_BACK_COLOR).count == 12);
  }

  TEST_METHOD(TheWaveIsATallyInTheMiddleOfTheTop)
  {
    Game::Hud hud;
    hud.SetStanding({.wave = 7});
    Assert::IsTrue(hud.Standing().wave == 7);
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const Extent wave = ExtentOf(Built(hud), Game::HUD_WAVE_COLOR);
    // One block for five and two bars: three marks of two triangles each.
    Assert::IsTrue(wave.count == 18);
    Assert::AreEqual(layout.centerX, (wave.left + wave.right) * 0.5f, 1.0f);
    Assert::AreEqual(layout.waveRowY, (wave.top + wave.bottom) * 0.5f, 1.0e-3f);
    Assert::IsTrue(wave.top > 0.0f);
    Assert::IsTrue(wave.bottom < 0.1f * static_cast<float>(HEIGHT_PIXELS));
  }

  TEST_METHOD(FiveWavesTakeLessRoomThanFour)
  {
    // That is what the block is for: the row does not grow without end.
    Game::Hud hud;
    hud.SetStanding({.wave = 4});
    const Extent four = ExtentOf(Built(hud), Game::HUD_WAVE_COLOR);
    hud.SetStanding({.wave = 5});
    const Extent five = ExtentOf(Built(hud), Game::HUD_WAVE_COLOR);
    Assert::IsTrue(four.count == 24);
    Assert::IsTrue(five.count == 6);
    Assert::IsTrue(five.right - five.left < four.right - four.left);
    Assert::AreEqual(four.bottom - four.top, five.bottom - five.top, 1.0e-3f);
  }

  TEST_METHOD(EverySoldierStillStandingIsAMarkBelowTheWave)
  {
    Game::Hud hud;
    hud.SetStanding({.wave = 3, .soldiers = 4});
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    const Extent soldiers = ExtentOf(vertices, Game::HUD_SOLDIER_COLOR);
    const Extent wave = ExtentOf(vertices, Game::HUD_WAVE_COLOR);
    Assert::IsTrue(soldiers.count == 24);
    Assert::AreEqual(layout.centerX, (soldiers.left + soldiers.right) * 0.5f, 1.0f);
    Assert::AreEqual(layout.soldierRowY, (soldiers.top + soldiers.bottom) * 0.5f, 1.0e-3f);
    Assert::IsTrue(soldiers.top > wave.bottom);

    // One falls: one mark fewer, and the row is shorter.
    hud.SetStanding({.wave = 3, .soldiers = 3});
    const Extent fewer = ExtentOf(Built(hud), Game::HUD_SOLDIER_COLOR);
    Assert::IsTrue(fewer.count == 18);
    Assert::IsTrue(fewer.right - fewer.left < soldiers.right - soldiers.left);

    // The quiet between waves: nobody stands, and the wave is still shown.
    hud.SetStanding({.wave = 3, .soldiers = 0});
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_SOLDIER_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_WAVE_COLOR).count == 18);
  }

  TEST_METHOD(NoMoreSoldiersAreMarkedThanTheRowHolds)
  {
    Game::Hud hud;
    hud.SetStanding({.wave = 1, .soldiers = 1000});
    Assert::IsTrue(ExtentOf(Built(hud), Game::HUD_SOLDIER_COLOR).count == static_cast<std::size_t>(Game::MAX_SOLDIER_MARKS) * 6);
  }

  TEST_METHOD(ThePlayersDeathsAreCrossesAtTheTopRight)
  {
    Game::Hud hud;
    hud.SetStanding({.wave = 2, .soldiers = 2, .playerDeaths = 7});
    const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
    const Extent deaths = ExtentOf(Built(hud), Game::HUD_DEATH_COLOR);
    // A large cross for five and two small ones, each of two strokes.
    Assert::IsTrue(deaths.count == 36);
    Assert::IsTrue(deaths.left > 0.75f * static_cast<float>(WIDTH_PIXELS));
    Assert::IsTrue(deaths.right < static_cast<float>(WIDTH_PIXELS));
    Assert::AreEqual(layout.deathRowRight, deaths.right, 2.0f);
    Assert::AreEqual(layout.deathRowY, (deaths.top + deaths.bottom) * 0.5f, 1.0e-3f);
  }

  TEST_METHOD(ADeadPlayerStillSeesHowTheFightStands)
  {
    Game::Hud hud;
    hud.Step(VitalsOf(0.0f, 0.0f), {}, PLAYER, Game::WeaponKind::PulseRifle);
    hud.SetStanding({.wave = 6, .soldiers = 5, .playerDeaths = 1});
    const std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_CROSSHAIR_COLOR).count == 0);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_WAVE_COLOR).count == 12);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_SOLDIER_COLOR).count == 30);
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_DEATH_COLOR).count == 12);
    // Each row lies on a plate of its own, with the two bars' backs.
    Assert::IsTrue(ExtentOf(vertices, Game::HUD_BAR_BACK_COLOR).count == 30);
  }

  TEST_METHOD(TheFullestHudFitsInEveryPicture)
  {
    Game::Hud hud;
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::Killed, PLAYER, FOE),
                                                EventOf(Game::CombatEventKind::ShieldBroke, FOE, PLAYER)};
    hud.Step(VitalsOf(40.0f, 70.0f), events, PLAYER, Game::WeaponKind::PulseRifle);
    hud.SetStanding({.wave = 1000, .soldiers = 1000, .playerDeaths = 1000});
    struct Size
    {
      std::uint32_t widthPixels;
      std::uint32_t heightPixels;
    };
    const Size sizes[] = {{640, 360}, {1280, 720}, {1920, 1080}, {3840, 2160}, {1080, 1920}, {5120, 1440}};
    for (const Size& size : sizes)
    {
      const std::vector<Neuron::OverlayVertex> vertices = Built(hud, 0.0f, size.widthPixels, size.heightPixels);
      Assert::IsTrue(vertices.size() % 3 == 0);
      Assert::IsTrue(vertices.size() <= Neuron::MAX_OVERLAY_VERTICES);
      for (const Neuron::OverlayVertex& vertex : vertices)
      {
        Assert::IsTrue(vertex.xPixels >= 0.0f && vertex.xPixels <= static_cast<float>(size.widthPixels));
        Assert::IsTrue(vertex.yPixels >= 0.0f && vertex.yPixels <= static_cast<float>(size.heightPixels));
      }
      // In a picture wider than it is high, the deaths at the right do not run into the wave in the middle.
      // In an upright one the two fullest tallies share a row and do; nothing is done about that.
      if (size.widthPixels > size.heightPixels)
      {
        const Extent wave = ExtentOf(vertices, Game::HUD_WAVE_COLOR);
        const Extent deaths = ExtentOf(vertices, Game::HUD_DEATH_COLOR);
        Assert::IsTrue(deaths.left > wave.right);
      }
    }
  }

  TEST_METHOD(TheEnergyIsInAPieceForEachDash)
  {
    Game::Hud hud(false);
    StepWith(hud, {});
    const std::uint32_t whole = Game::WithAlpha(Game::HUD_PALE_COLOR, 1.0f);
    // The pieces lie between the rows of the numbers, so they are told by where they are.
    const auto piecesOf = [&hud, whole](float _energyPoints)
    {
      hud.SetModules(_energyPoints, 0);
      const Game::HudLayout layout = Game::LayOutHud(WIDTH_PIXELS, HEIGHT_PIXELS);
      std::size_t bright = 0;
      for (const Neuron::OverlayVertex& vertex : Built(hud))
      {
        const bool isOnBar = vertex.xPixels >= layout.shieldBar.left && vertex.xPixels <= layout.shieldBar.right &&
                             vertex.yPixels > layout.platingBar.bottom && vertex.yPixels < 130.0f;
        bright += isOnBar && vertex.colorSrgb == whole ? 1U : 0U;
      }
      return bright / 6;
    };
    Assert::IsTrue(piecesOf(120.0f) == 3);
    Assert::IsTrue(piecesOf(119.0f) == 2);
    Assert::IsTrue(piecesOf(40.0f) == 1);
    Assert::IsTrue(piecesOf(39.0f) == 0);
    Assert::IsTrue(piecesOf(0.0f) == 0);
  }

  TEST_METHOD(ASlotShowsWhatIsOwnedAndWhetherItWouldFire)
  {
    Game::Hud hud;
    StepWith(hud, {});
    hud.SetModules(Game::LIGHT_ENERGY_POINTS, 0);
    std::vector<Neuron::OverlayVertex> vertices = Built(hud);
    Assert::IsTrue(IconCount(vertices, Game::HudIcon::PulseRifle) == 1 && IconCount(vertices, Game::HudIcon::Autorifle) == 1);
    Assert::IsTrue(IconCount(vertices, Game::HudIcon::Dash) == 1);
    Assert::IsTrue(IconCount(vertices, Game::HudIcon::Overcharge) == 0 && IconCount(vertices, Game::HudIcon::JumpJet) == 0);
    // The rifle in hand is brighter than the other.
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::PulseRifle) > IconAlpha(vertices, Game::HudIcon::Autorifle));

    hud.SetModules(Game::LIGHT_ENERGY_POINTS, Game::EVERY_MODULE);
    vertices = Built(hud);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::Dash) == 255);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::Overcharge) == 255);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::JumpJet) == 255);

    // Energy for a dash and not for the jet, and an overcharge that is not ready.
    Game::Vitals spent;
    spent.overchargeTicksLeft = 1;
    hud.Step(spent, {}, PLAYER, Game::WeaponKind::Autorifle);
    hud.SetModules(Game::JUMP_JET_ENERGY_POINTS - 1.0f, Game::EVERY_MODULE);
    vertices = Built(hud);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::Dash) == 255);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::Overcharge) < 128);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::JumpJet) < 128);
    Assert::IsTrue(IconAlpha(vertices, Game::HudIcon::PulseRifle) < IconAlpha(vertices, Game::HudIcon::Autorifle));
  }

  TEST_METHOD(WithoutTheIconsNoLayerIsNamed)
  {
    Game::Hud hud(false);
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    hud.SetModules(0.0f, Game::EVERY_MODULE);
    Assert::IsTrue(
      std::ranges::all_of(Built(hud), [](const Neuron::OverlayVertex& _vertex) { return _vertex.iconLayer == Neuron::NO_OVERLAY_LAYER; }));
  }

  TEST_METHOD(AWedgePointsAtWhoeverHitThePlayer)
  {
    Game::Hud hud;
    // The shot travels west, so it came from the east, and the player looks north: the wedge is to the right.
    StepWith(hud, {HitToward(FOE, PLAYER, -1.0f, 0.0f, true)});
    Assert::IsTrue(hud.WedgesShown() == 1);
    const Extent right = NearCrosshair(Built(hud), Game::HUD_SHIELD_COLOR);
    Assert::IsTrue(right.count == 12);
    Assert::IsTrue(right.left > 1060.0f && right.right < 1120.0f);
    Assert::AreEqual(540.0f, (right.top + right.bottom) * 0.5f, 0.1f);

    // The player turns to the east: it is ahead now.
    std::vector<Neuron::OverlayVertex> vertices;
    hud.Build(WIDTH_PIXELS, HEIGHT_PIXELS, 0.0f, 1.57079633f, vertices);
    const Extent ahead = NearCrosshair(vertices, Game::HUD_SHIELD_COLOR);
    Assert::AreEqual(960.0f, (ahead.left + ahead.right) * 0.5f, 0.1f);
    Assert::IsTrue(ahead.bottom < 440.0f);

    // The next one meets the plating: the same wedge, in the plating's color.
    StepWith(hud, {HitToward(FOE, PLAYER, -1.0f, 0.0f, false)});
    Assert::IsTrue(hud.WedgesShown() == 1);
    Assert::IsTrue(NearCrosshair(Built(hud), Game::HUD_SHIELD_COLOR).count == 0);
    Assert::IsTrue(NearCrosshair(Built(hud), Game::HUD_PLATING_COLOR).count == 12);

    for (std::uint8_t tick = 0; tick < Game::WEDGE_TICKS; ++tick)
    {
      Assert::IsTrue(hud.WedgesShown() == 1);
      StepWith(hud, {});
    }
    Assert::IsTrue(hud.WedgesShown() == 0);
  }

  TEST_METHOD(ManyShootersAreManyWedgesAndTheOldestMakesRoom)
  {
    Game::Hud hud;
    for (std::size_t shooter = 0; shooter <= Game::MAX_WEDGES; ++shooter)
    {
      StepWith(hud, {HitToward(static_cast<Game::SoldierId>(FOE + shooter), PLAYER, shooter == 0 ? -1.0f : 1.0f, 0.0f, true)});
      Assert::IsTrue(hud.WedgesShown() == std::min(shooter + 1, Game::MAX_WEDGES));
    }
    // The first came from the east and the others from the west: nothing is left on the right.
    Assert::IsTrue(NearCrosshair(Built(hud), Game::HUD_SHIELD_COLOR).right < 960.0f);
  }

  TEST_METHOD(TheTargetsBarsSayWhatIsLeftOfIt)
  {
    Game::Hud hud;
    // Half as strong as the player, which is what its bars are full at.
    Game::SoldierView foe{.id = FOE, .shieldPoints = 45.0f, .platingPoints = 55.0f};
    StepWith(hud, {});
    hud.FollowTarget(std::vector<Game::SoldierView>{foe});
    Assert::IsFalse(hud.Target().has_value());

    foe.shieldPoints = 0.0f;
    foe.platingPoints = 11.0f;
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    hud.FollowTarget(std::vector<Game::SoldierView>{foe});
    Game::Hud::TargetLeft left = hud.Target().value_or(Game::Hud::TargetLeft{});
    Assert::IsTrue(left.hasShield);
    Assert::AreEqual(0.0f, left.shieldFraction, 0.0f);
    Assert::AreEqual(0.2f, left.platingFraction, 1.0e-6f);
    const Extent plating = NearCrosshair(Built(hud), Game::HUD_PLATING_COLOR);
    Assert::IsTrue(plating.count == 6);
    Assert::AreEqual(910.0f, plating.left, 0.0f);
    Assert::AreEqual(930.0f, plating.right, 1.0e-3f);
    Assert::IsTrue(plating.top > 580.0f);

    // It dies, and the bars are empty until they go.
    foe.platingPoints = 0.0f;
    for (std::uint8_t tick = 0; tick < Game::TARGET_TICKS; ++tick)
    {
      Assert::IsTrue(hud.Target().has_value());
      StepWith(hud, {});
      hud.FollowTarget(std::vector<Game::SoldierView>{foe});
      left = hud.Target().value_or(Game::Hud::TargetLeft{});
      Assert::AreEqual(0.0f, left.platingFraction, 0.0f);
    }
    Assert::IsFalse(hud.Target().has_value());

    // The body stands again and is weaker. What it was before is forgotten, so its bar is full.
    foe.platingPoints = 22.0f;
    StepWith(hud, {EventOf(Game::CombatEventKind::Hit, PLAYER, FOE)});
    hud.FollowTarget(std::vector<Game::SoldierView>{foe});
    left = hud.Target().value_or(Game::Hud::TargetLeft{});
    Assert::AreEqual(1.0f, left.platingFraction, 0.0f);
    Assert::IsFalse(left.hasShield);
  }
};

} // namespace GameAppTests
