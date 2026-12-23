#include "pch.h"

#include "LeaveMenu.h"

#include "Motion.h"

#include <cstdint>
#include <utility>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr std::uint32_t WIDTH_PIXELS = 1920;
constexpr std::uint32_t HEIGHT_PIXELS = 1080;

void PointAt(Game::LeaveMenu& _menu, float _x, float _y)
{
  Game::PanelPointer& pointer = _menu.Pointer();
  pointer.Move(_x - pointer.X(), _y - pointer.Y(), WIDTH_PIXELS, HEIGHT_PIXELS);
}

} // namespace

TEST_CLASS(LeaveMenuTests)
{
public:
  TEST_METHOD(ItIsInTheMiddleOfEveryPictureWithBothChoicesInside)
  {
    for (const auto& [width, height] :
         {std::pair{1920U, 1080U}, std::pair{3840U, 2160U}, std::pair{1280U, 720U}, std::pair{640U, 480U}, std::pair{3440U, 1440U}})
    {
      const Game::LeaveMenuLayout layout = Game::LayOutLeaveMenu(width, height);
      Assert::IsTrue(layout.plate.left >= 0.0f && layout.plate.top >= 0.0f);
      Assert::AreEqual(static_cast<float>(width) * 0.5f, (layout.plate.left + layout.plate.right) * 0.5f, 1.0f);
      Assert::AreEqual(static_cast<float>(height) * 0.5f, (layout.plate.top + layout.plate.bottom) * 0.5f, 1.0f);
      Assert::IsTrue(layout.resume.left > layout.plate.left && layout.resume.right < layout.plate.right);
      Assert::IsTrue(layout.resume.top > layout.plate.top && layout.resume.bottom < layout.quit.top);
      Assert::IsTrue(layout.quit.bottom > layout.quit.top && layout.quit.bottom < layout.plate.bottom);
    }
  }

  TEST_METHOD(ItOpensOnResumeAndThePointerPicksWhatItIsOn)
  {
    const Game::LeaveMenuLayout layout = Game::LayOutLeaveMenu(WIDTH_PIXELS, HEIGHT_PIXELS);
    Game::LeaveMenu menu;
    Assert::IsFalse(menu.IsOpen());
    Assert::IsFalse(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS).has_value());
    menu.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::IsTrue(menu.IsOpen());
    Assert::IsTrue(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS) == Game::LeaveChoice::Resume);
    PointAt(menu, layout.quit.left + 10.0f, layout.quit.top + 10.0f);
    Assert::IsTrue(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS) == Game::LeaveChoice::Quit);
    // Between the two, and off the menu, a click does nothing.
    PointAt(menu, layout.quit.left + 10.0f, (layout.resume.bottom + layout.quit.top) * 0.5f);
    Assert::IsFalse(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS).has_value());
    PointAt(menu, 5.0f, 5.0f);
    Assert::IsFalse(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS).has_value());
    // Left on Quit and opened again, it is back on Resume.
    PointAt(menu, layout.quit.left + 10.0f, layout.quit.top + 10.0f);
    menu.Close();
    Assert::IsFalse(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS).has_value());
    menu.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::IsTrue(menu.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS) == Game::LeaveChoice::Resume);
  }

  TEST_METHOD(TheClickOnResumeIsNotAlsoAShot)
  {
    Game::LeaveMenu menu;
    Assert::IsTrue(menu.Pointer().ButtonsFor(Game::Button::FIRE) == Game::Button::FIRE);
    // Opened and closed between two ticks, so that no tick saw it open.
    menu.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    menu.Close();
    Assert::IsTrue(menu.Pointer().ButtonsFor(Game::Button::FIRE) == 0);
    Assert::IsTrue(menu.Pointer().ButtonsFor(0) == 0);
    Assert::IsTrue(menu.Pointer().ButtonsFor(Game::Button::FIRE) == Game::Button::FIRE);
    menu.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::IsTrue(menu.Pointer().ButtonsFor(0xFF) == 0);
  }

  TEST_METHOD(AClosedMenuDrawsNothingAndAnOpenOneLightsWhatIsPointedAt)
  {
    Game::LeaveMenu menu;
    std::vector<Neuron::OverlayVertex> vertices(3);
    menu.Build(WIDTH_PIXELS, HEIGHT_PIXELS, vertices);
    Assert::IsTrue(vertices.size() == 3);

    const Game::LeaveMenuLayout layout = Game::LayOutLeaveMenu(WIDTH_PIXELS, HEIGHT_PIXELS);
    menu.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    // The dark letters are those of the choice under the pointer.
    const auto darkIn = [&](const Game::HudRect& _rect)
    {
      vertices.clear();
      menu.Build(WIDTH_PIXELS, HEIGHT_PIXELS, vertices);
      Assert::IsTrue(!vertices.empty() && vertices.size() % 3 == 0);
      // It fits beside the terminal's panel at its fullest, which was 10,830 vertices with the HUD (ADR-037).
      Assert::IsTrue(vertices.size() < 4000);
      int count = 0;
      for (const Neuron::OverlayVertex& vertex : vertices)
      {
        count += vertex.colorSrgb == Game::HUD_INK_COLOR && vertex.yPixels > _rect.top && vertex.yPixels < _rect.bottom ? 1 : 0;
      }
      return count;
    };
    Assert::IsTrue(darkIn(layout.resume) > 0);
    Assert::IsTrue(darkIn(layout.quit) == 0);
    PointAt(menu, layout.quit.left + 10.0f, layout.quit.top + 10.0f);
    Assert::IsTrue(darkIn(layout.resume) == 0);
    Assert::IsTrue(darkIn(layout.quit) > 0);
  }
};

} // namespace GameAppTests
