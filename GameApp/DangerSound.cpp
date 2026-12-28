#include "pch.h"

#include "DangerSound.h"

#include "OrderGuide.h"

#include <algorithm>

namespace Game
{

namespace
{

// The sound comes from over the top of what makes it, as its mark does: from inside, its own walls would muffle it.
constexpr float ONE_PIECE_METERS = 5.0f;

void AddFlat(SoundUse _use, float _volume, const SoundTable& _table, std::vector<SoundCue>& _outCues)
{
  const SoundSetting& setting = _table.Of(_use);
  _outCues.push_back({.sound = _use, .placed = false, .flat = {.volume = _volume * setting.volume, .pitch = setting.pitch}, .emitter = {}});
}

void AddPlaced(SoundUse _use, float _xMeters, float _zMeters, float _volume, const Arena& _arena, const Neuron::SoundListener& _listener,
               const SoundTable& _table, std::vector<SoundCue>& _outCues)
{
  const SoundSetting& setting = _table.Of(_use);
  const SoundCue cue{.sound = _use,
                     .placed = true,
                     .flat = {},
                     .emitter = {.positionMeters = MarkPlaceOver(_arena, _xMeters, _zMeters, ONE_PIECE_METERS),
                                 .volume = _volume * setting.volume,
                                 .pitch = setting.pitch,
                                 .falloff = setting.falloff,
                                 .priority = WARNING_PRIORITY}};
  if (Neuron::LoudnessOf(_listener, cue.emitter) > 0.0f)
  {
    _outCues.push_back(cue);
  }
}

} // namespace

void DangerSounds::Follow(const DangerView& _view, const Arena& _arena, const Neuron::SoundListener& _listener, const SoundTable& _table,
                          std::vector<SoundCue>& _outCues)
{
  _outCues.clear();
  if (_view.board == nullptr)
  {
    return;
  }
  const OrderBoard& board = *_view.board;
  for (float& seconds : m_secondsUntilWarning)
  {
    seconds = std::max(seconds - _view.secondsPassed, 0.0f);
  }
  if (_view.isAlive && IsSameOrder(_view))
  {
    FollowCase(board, _table, _outCues);
    if (board.active.kind == OrderKind::Recover && _view.pack.isOut && !m_packWasOut)
    {
      AddPlaced(SoundUse::PrinterActivation, _view.pack.xMeters, _view.pack.zMeters, PRINTER_ACTIVATION_VOLUME, _arena, _listener, _table,
                _outCues);
    }
    FollowGenerators(board, _arena, _listener, _table, _outCues);
  }
  else
  {
    m_warnsOf = 0;
    m_secondsUntilWarning.fill(0.0f);
  }
  m_hasLast = true;
  m_own = _view.own;
  m_last = board;
  m_packWasOut = _view.pack.isOut;
}

bool DangerSounds::IsSameOrder(const DangerView& _view) const noexcept
{
  const OrderBoard& board = *_view.board;
  // The counts of orders that ended tell two orders apart that ask for the same.
  return m_hasLast && _view.own == m_own && board.stage == OrderStage::Out && m_last.stage == OrderStage::Out &&
         board.active == m_last.active && board.completed == m_last.completed && board.failed == m_last.failed;
}

void DangerSounds::FollowCase(const OrderBoard& _board, const SoundTable& _table, std::vector<SoundCue>& _outCues) const
{
  if (_board.active.kind != OrderKind::Recover || _board.caseState == m_last.caseState)
  {
    return;
  }
  if (_board.caseState == CaseState::Carried)
  {
    AddFlat(SoundUse::CaseLatched, CASE_LATCHED_VOLUME, _table, _outCues);
  }
  else if (_board.caseState == CaseState::Down && m_last.caseState == CaseState::Carried)
  {
    AddFlat(SoundUse::CaseReleased, CASE_RELEASED_VOLUME, _table, _outCues);
  }
}

void DangerSounds::FollowGenerators(const OrderBoard& _board, const Arena& _arena, const Neuron::SoundListener& _listener,
                                    const SoundTable& _table, std::vector<SoundCue>& _outCues)
{
  if (_board.active.kind != OrderKind::Restart || _board.active.site >= _arena.Sites().size())
  {
    return;
  }
  // One that was already being shut off when it was first seen is not warned of: that is found, and did not happen.
  m_warnsOf = static_cast<std::uint8_t>((m_warnsOf | (_board.feedsAtRisk & ~m_last.feedsAtRisk)) & _board.feedsAtRisk & _board.feedsDone);
  const std::vector<Arena::FeedDesc>& feeds = _arena.Sites()[_board.active.site].feeds;
  for (std::size_t feed = 0; feed < std::min(feeds.size(), MOST_FEEDS); ++feed)
  {
    if ((m_warnsOf >> feed & 1U) != 0 && !(m_secondsUntilWarning[feed] > 0.0f))
    {
      AddPlaced(SoundUse::GeneratorAttacked, feeds[feed].xMeters, feeds[feed].zMeters, GENERATOR_ATTACKED_VOLUME, _arena, _listener, _table,
                _outCues);
      m_secondsUntilWarning[feed] = GENERATOR_ATTACKED_EVERY_SECONDS;
    }
  }
}

} // namespace Game
