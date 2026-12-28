#include "pch.h"

#include "SoldierCast.h"
#include "TestRig.h"
#include "Tuning.h"

#include <cmath>
#include <cstddef>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FRAME_SECONDS = 1.0f / 60.0f;

[[nodiscard]] Game::SoldierView ViewOf(Game::SoldierId _id, const XMFLOAT3& _feet = {}, float _platingPoints = Game::LIGHT_PLATING_POINTS)
{
  return {.id = _id, .feet = _feet, .shieldPoints = Game::LIGHT_SHIELD_POINTS, .platingPoints = _platingPoints};
}

void Advance(Game::SoldierCast& _cast, const std::vector<Game::SoldierView>& _soldiers, float _seconds)
{
  const long frames = std::lround(_seconds / FRAME_SECONDS);
  for (long frame = 0; frame < frames; ++frame)
  {
    _cast.Advance(FRAME_SECONDS, _soldiers);
  }
}

// Where the head is in the soldier model: the fourth row of its matrix.
[[nodiscard]] XMFLOAT3 HeadInModel(const Game::SoldierCast::Member& _member)
{
  const XMFLOAT4X4& head = _member.animator.BoneToModel()[TestRig().Head()];
  return {head._41, head._42, head._43};
}

} // namespace

TEST_CLASS(SoldierCastTests)
{
public:
  TEST_METHOD(EverySoldierShownGetsABodyAndKeepsIt)
  {
    Game::SoldierCast cast(TestRig());
    Assert::IsTrue(cast.Members().empty());

    std::vector<Game::SoldierView> soldiers = {ViewOf(3, {1.0f, 0.0f, 2.0f}), ViewOf(9, {-4.0f, 0.5f, 0.0f})};
    soldiers[1].yawRadians = 1.57079633f;
    Advance(cast, soldiers, 0.1f);
    Assert::IsTrue(cast.Members().size() == 2);
    Assert::IsNull(cast.Find(4));

    // Each stands where it is shown, turned the way it is shown.
    const Game::SoldierCast::Member* const nine = cast.Find(9);
    Assert::IsNotNull(nine);
    XMFLOAT3 ahead;
    XMStoreFloat3(&ahead, XMVector3Transform(g_XMIdentityR2, XMLoadFloat4x4(&nine->modelToWorld)));
    Assert::AreEqual(-3.0f, ahead.x, 1.0e-5f);
    Assert::AreEqual(0.5f, ahead.y, 1.0e-5f);
    Assert::AreEqual(0.0f, ahead.z, 1.0e-5f);

    // A soldier listed twice in a frame is one soldier, animated once.
    soldiers.push_back(ViewOf(3, {50.0f, 0.0f, 50.0f}));
    cast.Advance(FRAME_SECONDS, soldiers);
    Assert::IsTrue(cast.Members().size() == 2);
    Assert::AreEqual(1.0f, cast.Find(3)->stance.feet.x, 0.0f);
  }

  TEST_METHOD(BodiesMoveByWhereTheirSoldiersAreShown)
  {
    Game::SoldierCast cast(TestRig());
    std::vector<Game::SoldierView> soldiers = {ViewOf(1), ViewOf(2)};
    for (int frame = 0; frame < 60; ++frame)
    {
      soldiers[0].feet.z += Game::LIGHT_RUN_METERS_PER_SECOND * FRAME_SECONDS;
      cast.Advance(FRAME_SECONDS, soldiers);
    }
    Assert::IsTrue(cast.Find(1)->animator.Gait() == Game::SoldierGait::Run);
    Assert::IsTrue(cast.Find(2)->animator.Gait() == Game::SoldierGait::Idle);
  }

  TEST_METHOD(EventsStartRecoilAFlinchAndAFall)
  {
    Game::SoldierCast cast(TestRig());
    const std::vector<Game::SoldierView> soldiers = {ViewOf(1), ViewOf(2), ViewOf(3)};
    Advance(cast, soldiers, 0.2f);
    const Neuron::BonePose untouched = cast.Find(3)->animator.Pose();

    const Game::CombatEvent events[] = {
      {.kind = Game::CombatEventKind::Fired, .source = 1, .target = 1},
      {.kind = Game::CombatEventKind::Hit, .source = 1, .target = 2},
      {.kind = Game::CombatEventKind::ShieldBroke, .source = 1, .target = 2},
      // About someone who was never shown: dropped.
      {.kind = Game::CombatEventKind::Killed, .source = 1, .target = 77, .direction = {1.0f, 0.0f, 0.0f}},
    };
    cast.Play(events);
    cast.Advance(0.04f, soldiers);

    Assert::IsTrue(cast.Find(1)->animator.SightWeight() > 0.0f); // the rifle is on its way up
    Assert::AreEqual(0.0f, cast.Find(2)->animator.SightWeight(), 0.0f);
    const std::size_t head = TestRig().Head();
    const XMFLOAT4& flinched = cast.Find(2)->animator.Pose()[head].rotation;
    const XMFLOAT4& steady = cast.Find(3)->animator.Pose()[head].rotation;
    Assert::IsTrue(std::abs(flinched.x - steady.x) + std::abs(flinched.y - steady.y) + std::abs(flinched.z - steady.z) > 1.0e-3f);
    Assert::IsTrue(cast.Members().size() == 3);
    Assert::IsFalse(cast.Find(1)->animator.IsDead() || cast.Find(2)->animator.IsDead() || cast.Find(3)->animator.IsDead());

    // Killed by a shot going toward +X: the soldier faces +Z, so it goes down to its right.
    const Game::CombatEvent killed[] = {{.kind = Game::CombatEventKind::Killed, .source = 1, .target = 2, .direction = {1.0f, 0.0f, 0.0f}}};
    cast.Play(killed);
    std::vector<Game::SoldierView> after = soldiers;
    after[1].platingPoints = 0.0f;
    Advance(cast, after, 3.0f);
    Assert::IsTrue(cast.Find(2)->animator.IsDead());
    Assert::IsTrue(HeadInModel(*cast.Find(2)).x > 0.8f);
    Assert::IsFalse(cast.Find(3)->animator.IsDead());
  }

  TEST_METHOD(ASoldierWithoutPlatingFallsEvenWhenTheEventWasLost)
  {
    Game::SoldierCast cast(TestRig());
    Advance(cast, {ViewOf(5)}, 0.2f);
    Advance(cast, {ViewOf(5, {}, 0.0f)}, 3.0f);
    Assert::IsTrue(cast.Find(5)->animator.IsDead());
    Assert::IsTrue(HeadInModel(*cast.Find(5)).y < 0.55f);

    // The event turning up late does not start the fall over.
    const Neuron::BonePose lying = cast.Find(5)->animator.Pose();
    const Game::CombatEvent late[] = {{.kind = Game::CombatEventKind::Killed, .source = 1, .target = 5, .direction = {0.0f, 0.0f, 1.0f}}};
    cast.Play(late);
    Advance(cast, {ViewOf(5, {}, 0.0f)}, 0.1f);
    Assert::AreEqual(lying[TestRig().Hips()].translation.y, cast.Find(5)->animator.Pose()[TestRig().Hips()].translation.y, 1.0e-6f);
  }

  TEST_METHOD(ABodyComesApartAfterItsFallAndIsGoneBeforeItIsForgotten)
  {
    Game::SoldierCast cast(TestRig());
    Advance(cast, {ViewOf(5)}, 0.2f);
    Assert::AreEqual(0.0f, cast.Find(5)->animator.Broken());
    const Game::CombatEvent killed[] = {{.kind = Game::CombatEventKind::Killed, .source = 1, .target = 5, .direction = {0.0f, 0.0f, 1.0f}}};
    cast.Play(killed);
    // Its fall is seen whole, and from then on there is a little less of it in every frame, shown by the server or not.
    Advance(cast, {}, 1.4f);
    Assert::AreEqual(0.0f, cast.Find(5)->animator.Broken());
    float before = 0.0f;
    for (int frame = 0; frame < 120; ++frame)
    {
      cast.Advance(FRAME_SECONDS, {});
      const float broken = cast.Find(5)->animator.Broken();
      Assert::IsTrue(broken >= before && broken - before < 0.03f);
      before = broken;
    }
    Assert::AreEqual(1.0f, before);
  }

  TEST_METHOD(ASoldierFirstShownDeadHasLongBeenGone)
  {
    Game::SoldierCast cast(TestRig());
    cast.Advance(FRAME_SECONDS, std::vector{ViewOf(5, {}, 0.0f)});
    Assert::IsTrue(cast.Find(5)->animator.IsDead());
    Assert::AreEqual(1.0f, cast.Find(5)->animator.Broken());
    // And it is whole again when it stands up.
    cast.Advance(FRAME_SECONDS, std::vector{ViewOf(5)});
    Assert::AreEqual(0.0f, cast.Find(5)->animator.Broken());
  }

  TEST_METHOD(ASoldierWhosePlatingIsBackStandsUp)
  {
    Game::SoldierCast cast(TestRig());
    Advance(cast, {ViewOf(5)}, 0.2f);
    Advance(cast, {ViewOf(5, {}, 0.0f)}, 3.0f);
    Assert::IsTrue(cast.Find(5)->animator.IsDead());

    // Restored somewhere else: standing, and not shown running there.
    Advance(cast, {ViewOf(5, {30.0f, 0.0f, 30.0f})}, 0.1f);
    Assert::IsFalse(cast.Find(5)->animator.IsDead());
    Assert::IsTrue(cast.Find(5)->animator.Gait() == Game::SoldierGait::Idle);
    Assert::IsTrue(HeadInModel(*cast.Find(5)).y > 1.4f);
  }

  TEST_METHOD(TheLivingLeaveAtOnceAndTheDeadLieAWhile)
  {
    Game::SoldierCast cast(TestRig());
    Advance(cast, {ViewOf(1), ViewOf(2)}, 0.2f);
    const Game::CombatEvent killed[] = {{.kind = Game::CombatEventKind::Killed, .source = 1, .target = 2, .direction = {0.0f, 0.0f, 1.0f}}};
    cast.Play(killed);

    // Neither is shown any more. The living one is gone with the next frame.
    cast.Advance(FRAME_SECONDS, {});
    Assert::IsNull(cast.Find(1));
    Assert::IsNotNull(cast.Find(2));

    // The dead one goes on falling where it was, although nothing shows it.
    Advance(cast, {}, 2.0f);
    Assert::IsNotNull(cast.Find(2));
    Assert::IsTrue(HeadInModel(*cast.Find(2)).y < 0.55f);
    Assert::IsTrue(HeadInModel(*cast.Find(2)).z > 0.8f);

    Advance(cast, {}, Game::CORPSE_SECONDS);
    Assert::IsTrue(cast.Members().empty());
  }

  TEST_METHOD(ASoldierFirstShownDeadIsDead)
  {
    Game::SoldierCast cast(TestRig());
    cast.Advance(FRAME_SECONDS, std::vector<Game::SoldierView>{ViewOf(8, {}, 0.0f)});
    Assert::IsTrue(cast.Find(8)->animator.IsDead());
  }
};

} // namespace GameAppTests
