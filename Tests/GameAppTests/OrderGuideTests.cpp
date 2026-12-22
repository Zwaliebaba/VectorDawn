#include "pch.h"

#include "OrderGuide.h"

#include "BlockText.h"
#include "Camera.h"
#include "GroundFile.h"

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
    Assert::IsTrue(Game::TitleOf(arena, {.site = 1, .strength = 3}) == "CLEAR DEPOT 2");
  }

  TEST_METHOD(TheTerminalIsInReachFromTwoMetersAndNotFromTheMiddleOfTheHub)
  {
    const Game::Arena arena = OrderLand();
    const Game::Arena::HubDesc hub = arena.Hub().value_or(Game::Arena::HubDesc{});
    Assert::IsTrue(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters + 2.0f, 0.0f, hub.terminalZMeters, 0.0f)));
    Assert::IsTrue(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters, 5.0f, hub.terminalZMeters - 2.9f, 0.0f)));
    Assert::IsFalse(Game::IsAtTerminal(arena, XMVectorSet(hub.terminalXMeters + 3.1f, 0.0f, hub.terminalZMeters, 0.0f)));
    Assert::IsFalse(Game::IsAtTerminal(arena, XMVectorSet(hub.xMeters, 0.0f, hub.zMeters, 0.0f)));
    // Ground without a hub has no terminal to be at.
    Assert::IsFalse(Game::IsAtTerminal(Game::MakeMvpArena(), XMVectorZero()));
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

  TEST_METHOD(GroundWithoutAHubSaysNothingOfOrders)
  {
    const Game::Arena arena = Game::MakeMvpArena();
    Game::OrderGuide guide;
    std::vector<Neuron::OverlayVertex> vertices;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, {}, arena, ViewOf(ViewFrom(0.0f, 0.0f, 0.0f), 0.0f, 0.0f), vertices);
    Assert::IsTrue(vertices.empty());
  }

  TEST_METHOD(TheGuideSaysWhatIsAskedAndHowFarItIs)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderBoard board;
    Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, XM_PIDIV2), 60.0f, 60.0f);

    // Without an order: one dim line and no mark.
    std::vector<Neuron::OverlayVertex> none;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, none);
    Assert::IsTrue(CountOf(none, Game::ORDER_DIM_COLOR) == VerticesOf("NO ORDER"));
    Assert::IsTrue(CountOf(none, Game::ORDER_COLOR) == 0);

    // With one: its title in the terminal's color with the mark, and under it how many stand and how far it is.
    board.stage = Game::OrderStage::Out;
    board.active = {.site = 0, .strength = 3};
    view.standing = 6;
    std::vector<Neuron::OverlayVertex> out;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, out);
    Assert::IsTrue(CountOf(out, Game::ORDER_COLOR) == VerticesOf("CLEAR RELAY 1") + 6);
    // The site is 240 meters east of the hub.
    Assert::IsTrue(CountOf(out, Game::ORDER_TEXT_COLOR) == VerticesOf("6 STANDING") + VerticesOf("240 M") + VerticesOf("CREDITS 0"));
    Assert::IsTrue(out.size() % 3 == 0 && out.size() < Neuron::MAX_OVERLAY_VERTICES / 4);

    // Cleared: it says so, and the distance is the one home.
    board.stage = Game::OrderStage::Homeward;
    view.ownFeet = {300.0f, 0.0f, 60.0f};
    std::vector<Neuron::OverlayVertex> home;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, home);
    Assert::IsTrue(CountOf(home, Game::ORDER_COLOR) == VerticesOf("RELAY 1 CLEARED") + 6);
    Assert::IsTrue(CountOf(home, Game::ORDER_TEXT_COLOR) ==
                   VerticesOf("RETURN TO THE HUB") + VerticesOf("240 M") + VerticesOf("CREDITS 0"));
  }

  TEST_METHOD(AMarkOutOfViewIsHollow)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.site = 0, .strength = 1};
    // The site is east of the hub. Looking east it is in view, and looking west it is behind.
    std::vector<Neuron::OverlayVertex> ahead;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, ViewOf(ViewFrom(60.0f, 60.0f, XM_PIDIV2), 60.0f, 60.0f), ahead);
    std::vector<Neuron::OverlayVertex> behind;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, ViewOf(ViewFrom(60.0f, 60.0f, -XM_PIDIV2), 60.0f, 60.0f), behind);
    Assert::IsTrue(behind.size() == ahead.size() + 6);
    Assert::IsTrue(CountOf(behind, Game::ORDER_BACK_COLOR) == CountOf(ahead, Game::ORDER_BACK_COLOR) + 6);
  }

  TEST_METHOD(ItSaysHowTheLastOrderEndedForAWhile)
  {
    const Game::Arena arena = OrderLand();
    const Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    Game::OrderGuide guide;
    Game::OrderBoard board;
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::None);

    board.completed = 1;
    board.lastEnding = Game::OrderEnding::Completed;
    guide.Step(board);
    Assert::IsTrue(guide.Saying() == Game::OrderEnding::Completed);
    std::vector<Neuron::OverlayVertex> vertices;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
    Assert::IsTrue(CountOf(vertices, Game::ORDER_COLOR) == VerticesOf("ORDER COMPLETE") + VerticesOf("CREDITS 0"));
    Assert::IsTrue(CountOf(vertices, Game::ORDER_DIM_COLOR) == 0);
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
    Assert::IsTrue(CountOf(vertices, Game::ORDER_FAILED_COLOR) == VerticesOf("ORDER FAILED"));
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
    Assert::IsTrue(CountOf(with, Game::ORDER_COLOR) == CountOf(without, Game::ORDER_COLOR) + VerticesOf("E - ORDERS"));
  }

  TEST_METHOD(TheMoneyIsAlwaysShownAndCountsUpWhenAnOrderPays)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    const Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    Game::OrderBoard board;
    board.money = 400;
    // Money that was kept from an earlier run is simply there: nothing counts up.
    guide.Step(board);
    Assert::IsTrue(guide.ShownMoney(board) == 400);
    std::vector<Neuron::OverlayVertex> vertices;
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
    Assert::IsTrue(CountOf(vertices, Game::ORDER_TEXT_COLOR) == VerticesOf("CREDITS 400"));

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
    // While that is said the money is lime with the news, and what was paid is said under it.
    vertices.clear();
    guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
    Assert::IsTrue(CountOf(vertices, Game::ORDER_COLOR) == VerticesOf("ORDER COMPLETE") + VerticesOf("CREDITS 700"));
    Assert::IsTrue(CountOf(vertices, Game::ORDER_TEXT_COLOR) == VerticesOf("PAID 300"));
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

  TEST_METHOD(TheModulesThatAreOwnedAreListedWithWhetherTheyWouldFire)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderGuide guide;
    Game::OrderGuide::ViewDesc view = ViewOf(ViewFrom(60.0f, 60.0f, 0.0f), 60.0f, 60.0f);
    view.energyPoints = Game::LIGHT_ENERGY_POINTS;
    Game::OrderBoard board;
    guide.Step(board);
    const auto build = [&]
    {
      std::vector<Neuron::OverlayVertex> vertices;
      guide.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, view, vertices);
      return vertices;
    };
    const std::vector<Neuron::OverlayVertex> none = build();

    board.modules = Game::EVERY_MODULE;
    const std::vector<Neuron::OverlayVertex> ready = build();
    Assert::IsTrue(CountOf(ready, Game::ORDER_COLOR) ==
                   CountOf(none, Game::ORDER_COLOR) + VerticesOf("R OVERCHARGE") + VerticesOf("F JUMP JET"));
    Assert::IsTrue(CountOf(ready, Game::ORDER_DIM_COLOR) == CountOf(none, Game::ORDER_DIM_COLOR));

    // Spent: the overcharge counts its seconds down, rounded up, and the jet waits for energy.
    view.overchargeTicksLeft = 13 * Game::TICKS_PER_SECOND + 1;
    view.energyPoints = Game::JUMP_JET_ENERGY_POINTS - 1.0f;
    const std::vector<Neuron::OverlayVertex> spent = build();
    Assert::IsTrue(CountOf(spent, Game::ORDER_COLOR) == CountOf(none, Game::ORDER_COLOR));
    Assert::IsTrue(CountOf(spent, Game::ORDER_DIM_COLOR) ==
                   CountOf(none, Game::ORDER_DIM_COLOR) + VerticesOf("R OVERCHARGE 14") + VerticesOf("F JUMP JET"));
  }
};

} // namespace GameAppTests
