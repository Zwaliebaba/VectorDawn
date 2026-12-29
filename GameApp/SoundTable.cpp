#include "pch.h"

#include "SoundTable.h"

#include "BodySound.h"
#include "BoltSound.h"
#include "DangerSound.h"
#include "Json.h"
#include "SoundCue.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>

namespace Game
{

namespace
{

// In the order of `SoundUse`.
constexpr std::array<std::string_view, SOUND_USE_COUNT> NAMES{
  "PulseRifleShot", "AutorifleShot",     "HitShield",        "HitPlating",   "ShieldBreak",
  "Death",          "BoltStrike",        "BoltHum",          "Music",        "Footstep",
  "Dash",           "RunnerStep",        "RunnerWindUp",     "RunnerStrike", "CaseLatched",
  "CaseReleased",   "PrinterActivation", "GeneratorAttacked"};

constexpr std::size_t LONGEST_TABLE_BYTES = 1U << 20U;

void Complain(std::vector<std::string>& _outProblems, std::string_view _where, std::string_view _what)
{
  std::string problem(SOUND_TABLE_FILE);
  problem += ": ";
  problem += _where;
  problem += _where.empty() ? "" : ": ";
  problem += _what;
  _outProblems.push_back(std::move(problem));
}

// A file is named, not pointed at: nothing in the name may lead out of the folder.
[[nodiscard]] bool IsAPlainWavName(std::string_view _name) noexcept
{
  constexpr std::string_view ENDING = ".wav";
  constexpr std::size_t LONGEST_NAME = 64;
  if (_name.size() <= ENDING.size() || _name.size() > LONGEST_NAME || !_name.ends_with(ENDING) || _name.front() == '.')
  {
    return false;
  }
  return std::all_of(_name.begin(), _name.end(),
                     [](char _letter)
                     {
                       return (_letter >= 'a' && _letter <= 'z') || (_letter >= 'A' && _letter <= 'Z') ||
                              (_letter >= '0' && _letter <= '9') || _letter == '_' || _letter == '-' || _letter == '.';
                     });
}

// A number of a setting, kept inside its range. Something that is no number, or outside, is said.
void ReadNumber(const Neuron::JsonValue& _value, std::string_view _use, std::string_view _name, float _least, float _most,
                float& _outNumber, std::vector<std::string>& _outProblems)
{
  if (_value.kind != Neuron::JsonValue::Kind::Number || !std::isfinite(_value.number))
  {
    Complain(_outProblems, _use, std::string(_name) + " is not a number");
    return;
  }
  const auto number = static_cast<float>(_value.number);
  if (number < _least || number > _most)
  {
    Complain(_outProblems, _use, std::string(_name) + " is outside " + std::to_string(_least) + " to " + std::to_string(_most));
  }
  _outNumber = std::clamp(number, _least, _most);
}

void ReadFiles(const Neuron::JsonValue& _value, std::string_view _use, std::vector<std::string>& _outFiles,
               std::vector<std::string>& _outProblems)
{
  if (_value.kind != Neuron::JsonValue::Kind::List)
  {
    Complain(_outProblems, _use, "files is not a list");
    return;
  }
  for (const Neuron::JsonValue& file : _value.items)
  {
    if (file.kind != Neuron::JsonValue::Kind::Text || !IsAPlainWavName(file.text))
    {
      Complain(_outProblems, _use, "a file is not the plain name of a .wav in this folder");
    }
    else if (_outFiles.size() == MOST_SOUND_FILES)
    {
      Complain(_outProblems, _use, "more files than are read");
      return;
    }
    else
    {
      _outFiles.push_back(file.text);
    }
  }
}

void ReadSetting(const Neuron::JsonValue& _value, std::string_view _use, SoundSetting& _outSetting, std::vector<std::string>& _outProblems)
{
  if (_value.kind != Neuron::JsonValue::Kind::Object)
  {
    Complain(_outProblems, _use, "is not an object");
    return;
  }
  for (std::size_t index = 0; index < _value.names.size(); ++index)
  {
    const std::string& name = _value.names[index];
    const Neuron::JsonValue& member = _value.items[index];
    if (name == "files")
    {
      ReadFiles(member, _use, _outSetting.files, _outProblems);
    }
    else if (name == "volume")
    {
      ReadNumber(member, _use, name, 0.0f, MOST_SOUND_VOLUME, _outSetting.volume, _outProblems);
    }
    else if (name == "pitch")
    {
      ReadNumber(member, _use, name, LOWEST_SET_PITCH, HIGHEST_SET_PITCH, _outSetting.pitch, _outProblems);
    }
    else if (name == "pitchSpread")
    {
      ReadNumber(member, _use, name, 0.0f, MOST_PITCH_SPREAD, _outSetting.pitchSpread, _outProblems);
    }
    else if (name == "fullMeters")
    {
      ReadNumber(member, _use, name, 0.0f, FARTHEST_SOUND_METERS, _outSetting.falloff.fullMeters, _outProblems);
    }
    else if (name == "silentMeters")
    {
      ReadNumber(member, _use, name, 0.0f, FARTHEST_SOUND_METERS, _outSetting.falloff.silentMeters, _outProblems);
    }
    else if (name != "note") // a note is for whoever reads the file
    {
      Complain(_outProblems, _use, "does not know \"" + name + "\"");
    }
  }
}

[[nodiscard]] std::optional<SoundUse> UseNamed(std::string_view _name) noexcept
{
  const auto found = std::find(NAMES.begin(), NAMES.end(), _name);
  if (found == NAMES.end())
  {
    return std::nullopt;
  }
  return static_cast<SoundUse>(std::distance(NAMES.begin(), found));
}

} // namespace

std::string_view NameOf(SoundUse _use) noexcept
{
  const auto index = static_cast<std::size_t>(_use);
  return index < NAMES.size() ? NAMES[index] : std::string_view{};
}

SoundTable::SoundTable()
{
  Of(SoundUse::PulseRifleShot).falloff = SHOT_FALLOFF;
  Of(SoundUse::AutorifleShot).falloff = SHOT_FALLOFF;
  Of(SoundUse::HitShield).falloff = HIT_FALLOFF;
  Of(SoundUse::HitPlating).falloff = HIT_FALLOFF;
  Of(SoundUse::ShieldBreak).falloff = FALL_FALLOFF;
  Of(SoundUse::Death).falloff = FALL_FALLOFF;
  Of(SoundUse::BoltStrike).falloff = BOLT_STRIKE_FALLOFF;
  Of(SoundUse::BoltHum).falloff = BOLT_HUM_FALLOFF;
  Of(SoundUse::Footstep).falloff = FOOTSTEP_FALLOFF;
  Of(SoundUse::Dash).falloff = DASH_FALLOFF;
  Of(SoundUse::RunnerStep).falloff = FOOTSTEP_FALLOFF;
  Of(SoundUse::RunnerWindUp).falloff = RUNNER_WIND_UP_FALLOFF;
  Of(SoundUse::RunnerStrike).falloff = RUNNER_STRIKE_FALLOFF;
  Of(SoundUse::PrinterActivation).falloff = PRINTER_ACTIVATION_FALLOFF;
  Of(SoundUse::GeneratorAttacked).falloff = GENERATOR_ATTACKED_FALLOFF;
}

SoundTable ReadSoundTable(std::string_view _json, std::vector<std::string>& _outProblems)
{
  SoundTable table;
  std::string problem;
  const std::optional<Neuron::JsonValue> root = Neuron::ParseJson(_json, &problem);
  if (!root.has_value())
  {
    Complain(_outProblems, "", "not JSON: " + problem);
    return table;
  }
  if (root->NumberOr("version", 0.0) != static_cast<double>(SOUND_TABLE_VERSION))
  {
    Complain(_outProblems, "", "version is not " + std::to_string(SOUND_TABLE_VERSION));
    return table;
  }
  const Neuron::JsonValue* const sounds = root->Find("sounds");
  if (sounds == nullptr || sounds->kind != Neuron::JsonValue::Kind::Object)
  {
    Complain(_outProblems, "", "has no object \"sounds\"");
    return table;
  }
  std::array<bool, SOUND_USE_COUNT> seen{};
  for (std::size_t index = 0; index < sounds->names.size(); ++index)
  {
    const std::string& name = sounds->names[index];
    const std::optional<SoundUse> use = UseNamed(name);
    if (!use.has_value())
    {
      Complain(_outProblems, name, "is not a sound the game has");
      continue;
    }
    bool& wasSeen = seen[static_cast<std::size_t>(*use)];
    if (wasSeen)
    {
      Complain(_outProblems, name, "is there twice; the first one counts");
      continue;
    }
    wasSeen = true;
    SoundSetting& setting = table.Of(*use);
    ReadSetting(sounds->items[index], name, setting, _outProblems);
    // A sound that is silent no nearer than it is full would be heard nowhere or everywhere.
    if (*use != SoundUse::Music && !(setting.falloff.silentMeters > setting.falloff.fullMeters))
    {
      Complain(_outProblems, name, "silentMeters is not beyond fullMeters; both stay as the code has them");
      setting.falloff = SoundTable().Of(*use).falloff;
    }
  }
  return table;
}

std::filesystem::path FindSoundDirectory(const std::filesystem::path& _start)
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / "Assets" / "Sounds";
    if (std::filesystem::is_regular_file(candidate / SOUND_TABLE_FILE, ignored))
    {
      return candidate;
    }
    const std::filesystem::path above = at.parent_path();
    if (above == at)
    {
      break;
    }
    at = above;
  }
  return {};
}

SoundTable LoadSoundTable(const std::filesystem::path& _directory, std::vector<std::string>& _outProblems)
{
  std::ifstream file(_directory / SOUND_TABLE_FILE, std::ios::binary);
  std::string text;
  if (file)
  {
    text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }
  if (!file || text.empty() || text.size() > LONGEST_TABLE_BYTES)
  {
    Complain(_outProblems, "", "not found, empty or too long; every sound is the one made in code");
    return {};
  }
  return ReadSoundTable(text, _outProblems);
}

} // namespace Game
