#include "pch.h"

#include "OrderGuide.h"

#include "BlockText.h"
#include "Camera.h"
#include "GroundFile.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr std::uint32_t WIDTH_PIXELS = 1920;
constexpr std::uint32_t HEIGHT_PIXELS = 1080;
constexpr float MARGIN_PIXELS = 64.0f;

Game::Arena OrderLand()
{
  return Game::MakeLandscapeArena(
    Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
    Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 0\nPad.003 300 300 0\nPad.004 180 180 0\n"));
}

// The same with a printer that the hub's gate leads to.
Game::Arena PrinterLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nPrinter.001 300 300 1\nGate.001 300 238 0\nFeed.001 240 320 0\n"
                                                    "Feed.002 360 320 0\n"));
}

// The frame's matrix for a camera at a point that looks along a yaw, level.
XMMATRIX ViewFrom(float _xMeters, float _zMeters, float _yawRadians)
{
  Neuron::Camera camera;
  camera.positionMeters = {_xMeters, 2.0f, _zMeters};
  camera.yawRadians = _yawRadians;
  return Neuron::ViewProjection(camera, static_cast<float>(WIDTH_PIXELS) / static_cast<float>(HEIGHT_PIXELS));
}

Game::OrderGuide::ViewDesc ViewOf(FXMMATRIX _viewProjection, float _xMeters, float _zMeters)
{
  Game::OrderGuide::ViewDesc view;
  XMStoreFloat4x4(&view.viewProjection, _viewProjection);
  view.ownFeet = {_xMeters, 0.0f, _zMeters};
  return view;
}

std::size_t CountOf(const std::vector<Neuron::OverlayVertex>& _vertices, std::uint32_t _color)
{
  std::size_t count = 0;
  for (const Neuron::OverlayVertex& vertex : _vertices)
  {
    count += vertex.colorSrgb == _color ? 1U : 0U;
  }
  return count;
}

// The same, whatever the alpha.
std::size_t CountOfHue(const std::vector<Neuron::OverlayVertex>& _vertices, std::uint32_t _color)
{
  return static_cast<std::size_t>(std::ranges::count_if(_vertices, [_color](const Neuron::OverlayVertex& _vertex)
                                                        { return ((_vertex.colorSrgb ^ _color) & 0x00FFFFFFU) == 0; }));
}

std::size_t IconCount(const std::vector<Neuron::OverlayVertex>& _vertices, Game::HudIcon _icon)
{
  return static_cast<std::size_t>(std::ranges::count(_vertices, Game::LayerOf(_icon), &Neuron::OverlayVertex::iconLayer)) / 6;
}

// How many vertices a line of text is.
std::size_t VerticesOf(const std::string& _text)
{
  std::vector<Neuron::OverlayVertex> vertices;
  Game::AddText(vertices, _text, 0.0f, 0.0f, 1.0f, 0);
  return vertices.size();
}

} // namespace

TEST_CLASS(OrderGuideTests)
{
public:
  TEST_METHOD(ASiteIsCalledByItsKitAndItsNumber)
  {
    const Game::Arena arena = OrderLand();
    Assert::IsTrue(Game::SiteNameOf(arena, 0) == "RELAY 1");
    Assert::IsTrue(Game::SiteNameOf(arena, 1) == "DEPOT 2");
    Assert::IsTrue(Game::SiteNameOf(arena, 2) == "OUTPOST 3");
    Assert::IsTrue(Game::SiteNameOf(arena, 3) == "RELAY 4");
    // A site the land does not have still has a name, so that a board from other land reads as wrong and not as nothing.
    Assert::IsTrue(Game::SiteNameOf(arena, 9) == "SITE 10");
    const Game::Arena withNest =
      Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                               Game::ParsePlaces("Hub 60 60 0\nNest.002 300 300 0\nPad.001 300 60 0\n"));
    Assert::IsTrue(Game::SiteNameOf(withNest, 1) == "NEST 2");
    Assert::IsTrue(Game::TitleOf(arena, {.site = 1, .strength = 3}) == "CLEAR DEPOT 2");
  }

  TEST_METHOD(TheTerminalIsInReachFromTwoMetersAndNotFromTheMiddleOfTheHub)
  {
    const Game::Arena arena = OrderLand();
    const Game::Arena::HubDesc hub = arena.Hub();
    Assert::IsTrue(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters + 2.0f, 0.0f, hub.terminalZMeters, 0.0f)));
    Assert::IsTrue(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters, 5.0f, hub.terminalZMeters - 2.9f, 0.0f)));
    Assert::IsFalse(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters + 3.1f, 0.0f, hub.terminalZMeters, 0.0f)));
    Assert::IsFalse(Game::IsAtTerminal(arena, XMVectorSet(hub.xMeters, 0.0f, hub.zMeters, 0.0f)));
    // Ground without a hub has no terminal to be at.
  }

  TEST_METHOD(TheOrderSendsThePlayerToItsSiteAndThenHome)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board;
    Assert::IsFalse(Game::DestinationOf(arena, board).has_value());
    board.stage = Game::OrderStage::Out;
    board.active = {.site = 2, .strength = 1};
    Assert::IsTrue(Game::DestinationOf(arena, board).has_value());
    XMFLOAT3 destination = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
    Assert::AreEqual(300.0f, destination.x, 1.0e-4f);
    Assert::AreEqual(300.0f, destination.z, 1.0e-4f);
    Assert::IsTrue(destination.y > 0.0f);
    board.stage = Game::OrderStage::Homeward;
    Assert::IsTrue(Game::DestinationOf(arena, board).has_value());
    destination = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
    Assert::AreEqual(60.0f, destination.x, 1.0e-4f);
    Assert::AreEqual(60.0f, destination.z, 1.0e-4f);
    // A site the land does not have is nowhere to send anybody.
    board.stage = Game::OrderStage::Out;
    board.active.site = 40;
    Assert::IsFalse(Game::DestinationOf(arena, board).has_value());
  }

  TEST_METHOD(AtThePrinterItSendsThePlayerFromFeedToFeedAndThenToTheGate)
  {
    const Game::Arena arena = PrinterLand();
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Shutdown, .site = 0, .strength = 4};
    Assert::IsTrue(Game::TitleOf(arena, board.active) == "STOP THE PRINTER");
    const auto isAt = [&](float _xMeters, float _zMeters)
    {
      const XMFLOAT3 place = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
      return std::abs(place.x - _xMeters) < 0.01f && std::abs(place.z - _zMeters) < 0.01f;
    };
    Assert::IsTrue(isAt(240.0f, 320.0f));
    board.feedsDone = 2;
    Assert::IsTrue(isAt(240.0f, 320.0f));
    board.feedsDone = 1;
    Assert::IsTrue(isAt(360.0f, 320.0f));
    Assert::IsTrue(Game::FeedsDoneOf(board) == 1);
    board.feedsDone = 3;
    board.stage = Game::OrderStage::Homeward;
    Assert::IsTrue(isAt(300.0f, 238.0f));
    board.active.site = 40;
    Assert::IsFalse(Game::DestinationOf(arena, board).has_value());
  }

  TEST_METHOD(TheTripsAreShownWhereThereIsAGateAndAtItWhatItDoes)
  {
    Assert::IsFalse(Game::HasGate(OrderLand()));
    const Game::Arena arena = PrinterLand();
    Assert::IsTrue(Game::HasGate(arena));
    const auto textOf = [&](std::uint8_t _trips, float _xMeters, float _zMeters, Game::OrderStage _stage, std::uint8_t _quarters)
    {
      Game::OrderGuide guide;
      Game::OrderBoard board;
      board.gateTrips = _trips;
      board.stage = _stage;
      board.active = {.kind = Game::OrderKind::Shutdown, .site = 0, .strength = 4};
      board.workQuarters = _quarters;
      std::vector<Neuron::OverlayVertex> vertices;
      // Seen from behind, so that no mark in the picture gets into the count.
      guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, ViewOf(ViewFrom(_xMeters, _zMeters, XM_PI), _xMeters, _zMeters), vertices);
      return CountOf(vertices, Game::HUD_PALE_COLOR);
    };
    const Game::Arena::GateDesc gate = arena.Hub().gate.value_or(Game::Arena::GateDesc{});
    const auto none = Game::OrderStage::None;
    const std::size_t away = textOf(0, 200.0f, 200.0f, none, 0);
    // An open gate's plate is in lime, and a shut one's is not.
    Assert::IsTrue(away == textOf(1, 200.0f, 200.0f, none, 0) + VerticesOf("GATE 0"));
    Assert::IsTrue(textOf(0, gate.xMeters - 6.0f, gate.zMeters, none, 0) > textOf(0, gate.xMeters - 40.0f, gate.zMeters, none, 0));
    Assert::IsTrue(textOf(0, 240.0f, 318.0f, Game::OrderStage::Out, 2) ==
                   textOf(0, 240.0f, 318.0f, Game::OrderStage::Out, 0) + VerticesOf("CUTTING THE FEED LINE"));
  }

  TEST_METHOD(AtAStationItSaysWhichGeneratorIsBeingShutOff)
  {
    const Game::Arena arena =
      Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                               Game::ParsePlaces("Hub 60 60 0\nStation.001 300 300 0\nGate.001 300 238 0\nGenerator.001 240 320 0\n"
                                                 "Generator.002 360 320 0\n"));
    Assert::IsTrue(Game::HasGate(arena));
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Restart, .site = 0, .strength = 4};
    board.feedsDone = 1;
    Assert::IsTrue(Game::TitleOf(arena, board.active) == "START THE GENERATORS");
    Assert::AreEqual(360.0f, Game::DestinationOf(arena, board).value_or(XMFLOAT3{}).x, 1.0e-3f);
    Assert::IsFalse(Game::IsWayBackOpen(board, Game::SiteKitKind::Station));
    const auto redOf = [&]
    {
      std::vector<Neuron::OverlayVertex> vertices;
      Game::OrderGuide().Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, ViewOf(ViewFrom(270.0f, 300.0f, XM_PI), 270.0f, 300.0f),
                               vertices);
      return CountOf(vertices, Game::HUD_RED_COLOR);
    };
    Assert::IsTrue(redOf() == 0);
    // Looking away from it: the words, and the square on the map.
    board.feedsAtRisk = 1;
    Assert::IsTrue(redOf() == VerticesOf("A GENERATOR IS BEING SHUT OFF") + 6);
    board.stage = Game::OrderStage::Homeward;
    Assert::AreEqual(238.0f, Game::DestinationOf(arena, board).value_or(XMFLOAT3{}).z, 1.0e-3f);
    Assert::IsTrue(Game::IsWayBackOpen(board, Game::SiteKitKind::Station));
  }

  TEST_METHOD(APlaceAheadIsMarkedWhereItIsSeen)
  {
    // Looking along +Z from the origin at a point straight ahead at eye height: the middle of the picture.
    const XMMATRIX view = ViewFrom(0.0f, 0.0f, 0.0f);
    Game::ScreenMark mark = Game::PlaceScreenMark(view, XMVectorSet(0.0f, 2.0f, 100.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsTrue(mark.isInView);
    Assert::AreEqual(960.0f, mark.xPixels, 0.5f);
    Assert::AreEqual(540.0f, mark.yPixels, 0.5f);
    // A little to the right and higher: right of the middle and above it.
    mark = Game::PlaceScreenMark(view, XMVectorSet(10.0f, 12.0f, 100.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsTrue(mark.isInView);
    Assert::IsTrue(mark.xPixels > 960.0f && mark.xPixels < 1400.0f);
    Assert::IsTrue(mark.yPixels < 540.0f && mark.yPixels > 100.0f);
  }

  TEST_METHOD(APlaceOutOfViewIsMarkedAtTheEdgeOnItsSide)
  {
    const XMMATRIX view = ViewFrom(0.0f, 0.0f, 0.0f);
    // Far to the right, ahead: held at the right edge.
    Game::ScreenMark mark = Game::PlaceScreenMark(view, XMVectorSet(500.0f, 2.0f, 50.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsFalse(mark.isInView);
    Assert::AreEqual(static_cast<float>(WIDTH_PIXELS) - MARGIN_PIXELS, mark.xPixels, 0.0f);
    // Behind and to the right: still to the right, which is the way to turn.
    mark = Game::PlaceScreenMark(view, XMVectorSet(50.0f, 2.0f, -100.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsFalse(mark.isInView);
    Assert::AreEqual(static_cast<float>(WIDTH_PIXELS) - MARGIN_PIXELS, mark.xPixels, 0.0f);
    // Behind and to the left.
    mark = Game::PlaceScreenMark(view, XMVectorSet(-50.0f, 2.0f, -100.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsFalse(mark.isInView);
    Assert::AreEqual(MARGIN_PIXELS, mark.xPixels, 0.0f);
    // Straight behind: at the bottom, in the middle.
    mark = Game::PlaceScreenMark(view, XMVectorSet(0.0f, 2.0f, -100.0f, 0.0f), WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
    Assert::IsFalse(mark.isInView);
    Assert::AreEqual(960.0f, mark.xPixels, 1.0f);
    Assert::AreEqual(static_cast<float>(HEIGHT_PIXELS) - MARGIN_PIXELS, mark.yPixels, 0.0f);
    // Wherever the place is, the mark is in the picture.
    for (int turn = 0; turn < 64; ++turn)
    {
      const float bearing = XM_2PI * static_cast<float>(turn) / 64.0f;
      mark = Game::PlaceScreenMark(
        view, XMVectorSet(std::sin(bearing) * 200.0f, static_cast<float>(turn % 7) * 30.0f - 60.0f, std::cos(bearing) * 200.0f, 0.0f),
        WIDTH_PIXELS, HEIGHT_PIXELS, MARGIN_PIXELS);
      Assert::IsTrue(mark.xPixels >= MARGIN_PIXELS && mark.xPixels <= static_cast<float>(WIDTH_PIXELS) - MARGIN_PIXELS);
      Assert::IsTrue(mark.yPixels >= MARGIN_PIXELS && mark.yPixels <= static_cast<float>(HEIGHT_PIXELS) - MARGIN_PIXELS);
    }
  }

  TEST_METHOD(TheMarkFloatsOverTheHighestThingAtAPlace)
  {
    const Game::Arena arena = OrderLand();
    const Game::Arena::SiteDesc& site = arena.Sites()[0];
    float highest = 0.0f;
    for (const Game::Box& block : arena.Cover())
    {
      if (std::fabs(block.min.x - site.xMeters) < 25.0f && std::fabs(block.min.z - site.zMeters) < 25.0f)
      {
        highest = std::max(highest, block.max.y);
      }
    }
    Assert::IsTrue(highest > 5.0f);
    const XMFLOAT3 over = Game::MarkPlaceOver(arena, site.xMeters, site.zMeters, Game::SITE_PAD_RADIUS_METERS);
    Assert::IsTrue(over.y > highest && over.y < highest + 5.0f);
    // Where nothing stands it floats over the ground.
    const XMFLOAT3 bare = Game::MarkPlaceOver(arena, 120.0f, 380.0f, 10.0f);
    Assert::IsTrue(bare.x == 120.0f && bare.y > 0.0f && bare.y < 5.0f);
  }

  TEST_METHOD(TheGuideSaysWhatIsAskedAndHowFarItIs)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderBoard board;
    // Seen from halfway, so that the hub's own buildings are behind.
    Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(120.0f, 60.0f, XM_PIDIV2), 120.0f, 60.0f);

    // Without an order nothing is asked: the map and the money, and no order's mark.
    std::vector<Neuron::OverlayVertex> none;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, none);
    Assert::IsTrue(IconCount(none, Game::HudIcon::OrderClear) == 0);
    Assert::IsTrue(CountOf(none, Game::HUD_RED_COLOR) == 0);

    // With one: its mark before its name, on the map and over the site, a red mark for each who stands, and how far it is.
    board.stage = Game::OrderStage::Out;
    board.active = {.site = 0, .strength = 3};
    view.standing = 6;
    std::vector<Neuron::OverlayVertex> out;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, out);
    Assert::IsTrue(IconCount(out, Game::HudIcon::OrderClear) == 3);
    Assert::IsTrue(CountOf(out, Game::HUD_RED_COLOR) == 36);
    // The site is 180 meters to the east.
    Assert::IsTrue(CountOf(out, Game::HUD_PALE_COLOR) ==
                   CountOf(none, Game::HUD_PALE_COLOR) + VerticesOf("CLEAR RELAY 1") + VerticesOf("180 M"));
    Assert::IsTrue(out.size() % 3 == 0 && out.size() < Neuron::MAX_OVERLAY_VERTICES / 4);

    // More than there is room for are one mark and a number.
    view.standing = Game::MAX_STANDING_MARKS + 4;
    std::vector<Neuron::OverlayVertex> many;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, many);
    Assert::IsTrue(CountOf(many, Game::HUD_RED_COLOR) == 6);
    Assert::IsTrue(CountOf(many, Game::HUD_PALE_COLOR) == CountOf(out, Game::HUD_PALE_COLOR) + VerticesOf("14"));

    // Cleared: the way home, and nobody is counted. The hub is behind, so only the line and the map show its emblem.
    board.stage = Game::OrderStage::Homeward;
    std::vector<Neuron::OverlayVertex> home;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, home);
    Assert::IsTrue(IconCount(home, Game::HudIcon::OrderClear) == 0);
    Assert::IsTrue(IconCount(home, Game::HudIcon::Hub) == 2);
    Assert::IsTrue(CountOf(home, Game::HUD_RED_COLOR) == 0);
    Assert::IsTrue(CountOf(home, Game::HUD_PALE_COLOR) == CountOf(none, Game::HUD_PALE_COLOR) + VerticesOf("RETURN TO THE HUB"));
  }

  TEST_METHOD(ItSaysHowTheLastOrderEndedForAWhile)
  {
    const Game::Arena arena = OrderLand();
    const Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    Game::OrderGuide guide(false);
    Game::OrderBoard board;
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::None);
    std::vector<Neuron::OverlayVertex> before;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, before);

    board.completed = 1;
    board.lastEnding = Game::OrderEnding::Completed;
    board.lastPay = 300;
    board.money = 300;
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::Completed);
    std::vector<Neuron::OverlayVertex> vertices;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
    // The money goes from pale to lime, and the banner is there, with a lime edge.
    Assert::IsTrue(CountOf(vertices, Game::HUD_PALE_COLOR) ==
                   CountOf(before, Game::HUD_PALE_COLOR) - VerticesOf("0") + VerticesOf("ORDER COMPLETE") + VerticesOf("+300"));
    Assert::IsTrue(CountOfHue(vertices, Game::HUD_LIME_COLOR) == CountOfHue(before, Game::HUD_LIME_COLOR) + VerticesOf("0") + 6);
    for (int tick = 0; tick < Game::ORDER_ENDING_TICKS - 1; ++tick)
    {
      guide.Step(board);
    }
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::Completed);
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::None);

    board.failed = 1;
    board.lastEnding = Game::OrderEnding::Failed;
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::Failed);
    vertices.clear();
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
    Assert::IsTrue(CountOf(vertices, Game::HUD_PALE_COLOR) ==
                   CountOf(before, Game::HUD_PALE_COLOR) - VerticesOf("0") + VerticesOf("300") + VerticesOf("ORDER FAILED"));
    // Red is the enemy's, and nobody of it is here.
    Assert::IsTrue(CountOfHue(vertices, Game::HUD_RED_COLOR) == 0);
  }

  TEST_METHOD(AtTheTerminalItSaysWhichKeyOpensIt)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    std::vector<Neuron::OverlayVertex> without;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, {}, arena, view, without);
    view.showsPrompt = true;
    std::vector<Neuron::OverlayVertex> with;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, {}, arena, view, with);
    // What it does, and the cap of the key, which has its letter in dark.
    Assert::IsTrue(CountOf(with, Game::HUD_PALE_COLOR) == CountOf(without, Game::HUD_PALE_COLOR) + VerticesOf("ORDERS") + 6);
    Assert::IsTrue(CountOf(with, Game::HUD_DEEP_COLOR) == CountOf(without, Game::HUD_DEEP_COLOR) + VerticesOf("E"));
  }

  TEST_METHOD(TheMoneyCountsUpWhenAnOrderPays)
  {
    Game::OrderGuide guide;
    Game::OrderBoard board;
    board.money = 400;
    // Money that was kept from an earlier run is simply there: nothing counts up.
    guide.Step(board);
    Assert::IsTrue(guide.ShownMoney(board) == 400);

    // An order comes home and pays 300: the money starts where it was and arrives in a second and a half.
    board.completed = 1;
    board.lastEnding = Game::OrderEnding::Completed;
    board.lastPay = 300;
    board.money = 700;
    guide.Step(board);
    Assert::IsTrue(guide.ShownMoney(board) == 400);
    std::uint32_t last = 400;
    for (int tick = 0; tick < Game::PAY_COUNT_TICKS; ++tick)
    {
      guide.Step(board);
      Assert::IsTrue(guide.ShownMoney(board) >= last && guide.ShownMoney(board) <= 700);
      last = guide.ShownMoney(board);
    }
    Assert::IsTrue(last == 700);
  }

  TEST_METHOD(AFailedOrderCountsNoMoneyUp)
  {
    Game::OrderGuide guide;
    Game::OrderBoard board;
    board.money = 400;
    board.lastPay = 300; // of an order before it
    guide.Step(board);
    board.failed = 1;
    board.lastEnding = Game::OrderEnding::Failed;
    board.lastPay = 0;
    guide.Step(board);
    Assert::IsTrue(guide.ShownMoney(board) == 400);
  }

  TEST_METHOD(InTheFieldItSaysWhatPressingOnIsAndWhatItStakes)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Homeward;
    board.active = {.site = 0, .strength = 2, .reward = 200};
    std::vector<Neuron::OverlayVertex> without;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, without);

    board.hasFurther = true;
    board.further = {.site = 1, .strength = 3, .reward = 450};
    std::vector<Neuron::OverlayVertex> with;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, with);
    Assert::IsTrue(CountOf(with, Game::HUD_DEEP_COLOR) == CountOf(without, Game::HUD_DEEP_COLOR) + VerticesOf("E"));
    Assert::IsTrue(CountOf(with, Game::HUD_PALE_COLOR) ==
                   CountOf(without, Game::HUD_PALE_COLOR) + VerticesOf("PRESS ON: " + Game::TitleOf(arena, board.further) + "  +450") + 6);
    Assert::IsTrue(CountOf(with, Game::HUD_LIME_COLOR) ==
                   CountOf(without, Game::HUD_LIME_COLOR) + VerticesOf("BOTH PAID AT THE HUB OR NEITHER  200 AT STAKE"));

    // At the terminal the key opens the terminal, and the prompt says that and not this.
    view.showsPrompt = true;
    std::vector<Neuron::OverlayVertex> atTerminal;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, atTerminal);
    Assert::IsTrue(CountOf(atTerminal, Game::HUD_LIME_COLOR) == CountOf(without, Game::HUD_LIME_COLOR));
  }

  TEST_METHOD(ARecoverOrderSendsThePlayerToTheCaseAndWithItToTheHub)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Recover, .site = 0, .strength = 2, .reward = 200};
    board.caseState = Game::CaseState::AtSite;
    board.caseXMeters = 300.0f;
    board.caseZMeters = 61.5f;
    Assert::IsTrue(Game::TitleOf(arena, board.active) == "RECOVER THE CASE AT RELAY 1");
    XMFLOAT3 destination = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
    Assert::AreEqual(300.0f, destination.x, 1.0e-4f);
    Assert::AreEqual(61.5f, destination.z, 1.0e-4f);
    Assert::IsFalse(Game::IsCarryingCase(board));
    // Within reach of it, and not from further off.
    Assert::IsTrue(Game::IsAtCase(board, XMVectorSet(300.0f + Game::CASE_REACH_METERS - 0.1f, 0.0f, 61.5f, 0.0f)));
    Assert::IsFalse(Game::IsAtCase(board, XMVectorSet(300.0f + Game::CASE_REACH_METERS + 0.1f, 0.0f, 61.5f, 0.0f)));

    board.caseState = Game::CaseState::Carried;
    Assert::IsTrue(Game::IsCarryingCase(board));
    destination = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
    Assert::AreEqual(60.0f, destination.x, 1.0e-4f);
    Assert::AreEqual(60.0f, destination.z, 1.0e-4f);
    // A case that is carried is not lifted again.
    Assert::IsFalse(Game::IsAtCase(board, XMVectorSet(300.0f, 0.0f, 61.5f, 0.0f)));

    board.caseState = Game::CaseState::Down;
    board.caseXMeters = 200.0f;
    board.caseZMeters = 80.0f;
    destination = Game::DestinationOf(arena, board).value_or(XMFLOAT3{});
    Assert::AreEqual(200.0f, destination.x, 1.0e-4f);
    Assert::AreEqual(80.0f, destination.z, 1.0e-4f);
    Assert::IsTrue(Game::IsAtCase(board, XMVectorSet(201.0f, 0.0f, 80.0f, 0.0f)));

    // Another kind of order has no case, whatever the board holds.
    board.active.kind = Game::OrderKind::Clear;
    Assert::IsFalse(Game::IsAtCase(board, XMVectorSet(200.0f, 0.0f, 80.0f, 0.0f)));
    board.caseState = Game::CaseState::Carried;
    Assert::IsFalse(Game::IsCarryingCase(board));
  }

  TEST_METHOD(AtTheCaseItSaysWhatLiftingItDoesAndWithItHowToPutItDown)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Recover, .site = 0, .strength = 2, .reward = 200};
    board.caseState = Game::CaseState::AtSite;
    // Ten meters to the right of somebody who looks away from it and from the hub, so that no mark is in the picture.
    board.caseXMeters = 210.0f;
    board.caseZMeters = 61.5f;
    const Game::OrderGuide::ViewDesc away = ViewOf(ViewFrom(200.0f, 61.5f, 0.0f), 200.0f, 61.5f);
    std::vector<Neuron::OverlayVertex> far;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, away, far);

    // The same picture with the case within reach: the key as a cap, what it does, and what that costs.
    board.caseXMeters = 201.0f;
    std::vector<Neuron::OverlayVertex> atCase;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, away, atCase);
    Assert::IsTrue(CountOf(atCase, Game::HUD_DEEP_COLOR) == CountOf(far, Game::HUD_DEEP_COLOR) + VerticesOf("E"));
    Assert::IsTrue(CountOf(atCase, Game::HUD_LIME_COLOR) ==
                   CountOf(far, Game::HUD_LIME_COLOR) + VerticesOf("A PACK COMES FOR WHOEVER TAKES IT. NO SPRINTING WITH IT"));

    // Carried: the line says where to, with the hub's mark, and under it which key puts it down. No key is shown as a cap.
    board.caseState = Game::CaseState::Carried;
    std::vector<Neuron::OverlayVertex> carried;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, away, carried);
    Assert::IsTrue(CountOf(carried, Game::HUD_DEEP_COLOR) == CountOf(far, Game::HUD_DEEP_COLOR));
    Assert::IsTrue(IconCount(carried, Game::HudIcon::Hub) == IconCount(far, Game::HudIcon::Hub) + 1);
    Assert::IsTrue(CountOf(carried, Game::HUD_PALE_COLOR) ==
                   CountOf(far, Game::HUD_PALE_COLOR) - VerticesOf(Game::TitleOf(arena, board.active)) +
                     VerticesOf("CARRY THE CASE TO THE HUB") + VerticesOf("E PUTS THE CASE DOWN. NO SPRINTING WITH IT"));

    // Put down where the player stands: lifting it again is offered, and no pack is promised twice.
    board.caseState = Game::CaseState::Down;
    std::vector<Neuron::OverlayVertex> down;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, away, down);
    Assert::IsTrue(CountOf(down, Game::HUD_DEEP_COLOR) == CountOf(far, Game::HUD_DEEP_COLOR) + VerticesOf("E"));
    Assert::IsTrue(CountOf(down, Game::HUD_LIME_COLOR) == CountOf(far, Game::HUD_LIME_COLOR) + VerticesOf("NO SPRINTING WITH IT"));
  }

  TEST_METHOD(WhatIsCarriedIsSaidWithTheOrderThatWasPressedOnTo)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    const Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Homeward;
    board.active = {.site = 1, .strength = 3, .reward = 450};
    std::vector<Neuron::OverlayVertex> plain;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, plain);
    board.carried = 200;
    std::vector<Neuron::OverlayVertex> carrying;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, carrying);
    Assert::IsTrue(CountOf(carrying, Game::HUD_PALE_COLOR) == CountOf(plain, Game::HUD_PALE_COLOR) + VerticesOf("+200 CARRIED"));
  }
};

} // namespace GameAppTests
