#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Neuron
{

/// One value of a JSON text (ADR-038): a small table a person edits by hand, read whole and once.
/// It is a tree of plain values, kept in the order they were written.
struct JsonValue
{
  enum class Kind : unsigned char
  {
    Null,
    Bool,
    Number,
    Text,
    List,
    Object
  };

  Kind kind = Kind::Null;
  bool boolean = false;
  double number = 0.0;
  std::string text;
  std::vector<JsonValue> items;   // of a list, or the values of an object, as written
  std::vector<std::string> names; // of an object: the name of each of `items`

  /// The member of an object with this name, or nothing: also when this is no object.
  [[nodiscard]] const JsonValue* Find(std::string_view _name) const noexcept;

  /// The number in the member `_name`, or `_otherwise` when there is none or it is not a number.
  [[nodiscard]] double NumberOr(std::string_view _name, double _otherwise) const noexcept;
};

/// How deep lists and objects may sit inside one another. A text that goes deeper is refused.
inline constexpr int MAX_JSON_DEPTH = 32;

/// Read a whole JSON text. Nothing comes back for a text that is not JSON, and `_outProblem`, when given,
/// then says what was wrong and at which byte. Numbers are doubles; a name written twice is kept twice
/// and `Find` gives the first.
[[nodiscard]] std::optional<JsonValue> ParseJson(std::string_view _text, std::string* _outProblem = nullptr);

} // namespace Neuron
