#include "pch.h"

#include "Json.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <utility>

namespace Neuron
{

namespace
{

// Reads one text from front to back. The first thing that is wrong stops it and is kept.
class Reader
{
public:
  explicit Reader(std::string_view _text) noexcept
    : m_text(_text)
  {
  }

  [[nodiscard]] bool ReadWhole(JsonValue& _outValue)
  {
    if (!ReadValue(_outValue, 0))
    {
      return false;
    }
    SkipSpace();
    return m_at == m_text.size() || Fail("something follows the value");
  }

  [[nodiscard]] std::string Problem() const
  {
    return m_problem + " at byte " + std::to_string(m_at);
  }

private:
  [[nodiscard]] bool Fail(const char* _problem)
  {
    if (m_problem.empty())
    {
      m_problem = _problem;
    }
    return false;
  }

  void SkipSpace() noexcept
  {
    while (m_at < m_text.size() && (m_text[m_at] == ' ' || m_text[m_at] == '\t' || m_text[m_at] == '\n' || m_text[m_at] == '\r'))
    {
      ++m_at;
    }
  }

  [[nodiscard]] bool Take(char _wanted) noexcept
  {
    if (m_at < m_text.size() && m_text[m_at] == _wanted)
    {
      ++m_at;
      return true;
    }
    return false;
  }

  [[nodiscard]] bool TakeWord(std::string_view _word) noexcept
  {
    if (m_text.substr(m_at, _word.size()) == _word)
    {
      m_at += _word.size();
      return true;
    }
    return false;
  }

  [[nodiscard]] bool ReadValue(JsonValue& _outValue, int _depth)
  {
    SkipSpace();
    if (m_at >= m_text.size())
    {
      return Fail("the text ends where a value is expected");
    }
    const char first = m_text[m_at];
    if (first == '{')
    {
      return ReadObject(_outValue, _depth);
    }
    if (first == '[')
    {
      return ReadList(_outValue, _depth);
    }
    if (first == '"')
    {
      _outValue.kind = JsonValue::Kind::Text;
      return ReadText(_outValue.text);
    }
    if (TakeWord("true"))
    {
      _outValue.kind = JsonValue::Kind::Bool;
      _outValue.boolean = true;
      return true;
    }
    if (TakeWord("false"))
    {
      _outValue.kind = JsonValue::Kind::Bool;
      return true;
    }
    if (TakeWord("null"))
    {
      return true;
    }
    return ReadNumber(_outValue);
  }

  [[nodiscard]] bool ReadObject(JsonValue& _outValue, int _depth)
  {
    if (_depth >= MAX_JSON_DEPTH)
    {
      return Fail("too deep");
    }
    _outValue.kind = JsonValue::Kind::Object;
    ++m_at; // the brace
    SkipSpace();
    if (Take('}'))
    {
      return true;
    }
    for (;;)
    {
      SkipSpace();
      if (m_at >= m_text.size() || m_text[m_at] != '"')
      {
        return Fail("a name is expected");
      }
      std::string name;
      JsonValue member;
      if (!ReadText(name))
      {
        return false;
      }
      SkipSpace();
      if (!Take(':'))
      {
        return Fail("a colon is expected after a name");
      }
      if (!ReadValue(member, _depth + 1))
      {
        return false;
      }
      _outValue.names.push_back(std::move(name));
      _outValue.items.push_back(std::move(member));
      SkipSpace();
      if (Take('}'))
      {
        return true;
      }
      if (!Take(','))
      {
        return Fail("a comma or a closing brace is expected");
      }
    }
  }

  [[nodiscard]] bool ReadList(JsonValue& _outValue, int _depth)
  {
    if (_depth >= MAX_JSON_DEPTH)
    {
      return Fail("too deep");
    }
    _outValue.kind = JsonValue::Kind::List;
    ++m_at; // the bracket
    SkipSpace();
    if (Take(']'))
    {
      return true;
    }
    for (;;)
    {
      JsonValue item;
      if (!ReadValue(item, _depth + 1))
      {
        return false;
      }
      _outValue.items.push_back(std::move(item));
      SkipSpace();
      if (Take(']'))
      {
        return true;
      }
      if (!Take(','))
      {
        return Fail("a comma or a closing bracket is expected");
      }
    }
  }

  // Four hex digits, as after `\u`.
  [[nodiscard]] bool ReadHex(std::uint32_t& _outCode) noexcept
  {
    if (m_text.size() - m_at < 4)
    {
      return false;
    }
    const char* const first = m_text.data() + m_at;
    const std::from_chars_result result = std::from_chars(first, first + 4, _outCode, 16);
    if (result.ec != std::errc() || result.ptr != first + 4)
    {
      return false;
    }
    m_at += 4;
    return true;
  }

  static void AppendUtf8(std::string& _text, std::uint32_t _code)
  {
    if (_code < 0x80)
    {
      _text.push_back(static_cast<char>(_code));
    }
    else if (_code < 0x800)
    {
      _text.push_back(static_cast<char>(0xC0 | (_code >> 6)));
      _text.push_back(static_cast<char>(0x80 | (_code & 0x3F)));
    }
    else if (_code < 0x10000)
    {
      _text.push_back(static_cast<char>(0xE0 | (_code >> 12)));
      _text.push_back(static_cast<char>(0x80 | ((_code >> 6) & 0x3F)));
      _text.push_back(static_cast<char>(0x80 | (_code & 0x3F)));
    }
    else
    {
      _text.push_back(static_cast<char>(0xF0 | (_code >> 18)));
      _text.push_back(static_cast<char>(0x80 | ((_code >> 12) & 0x3F)));
      _text.push_back(static_cast<char>(0x80 | ((_code >> 6) & 0x3F)));
      _text.push_back(static_cast<char>(0x80 | (_code & 0x3F)));
    }
  }

  [[nodiscard]] bool ReadEscape(std::string& _outText)
  {
    if (m_at >= m_text.size())
    {
      return Fail("the text ends inside a string");
    }
    const char escape = m_text[m_at++];
    switch (escape)
    {
    case '"':
    case '\\':
    case '/':
      _outText.push_back(escape);
      return true;
    case 'b':
      _outText.push_back('\b');
      return true;
    case 'f':
      _outText.push_back('\f');
      return true;
    case 'n':
      _outText.push_back('\n');
      return true;
    case 'r':
      _outText.push_back('\r');
      return true;
    case 't':
      _outText.push_back('\t');
      return true;
    case 'u':
    {
      std::uint32_t code = 0;
      if (!ReadHex(code))
      {
        return Fail("four hex digits are expected after \\u");
      }
      // A character beyond the first 65536 is written as two halves, the high one first.
      if (code >= 0xD800 && code <= 0xDBFF)
      {
        std::uint32_t low = 0;
        if (!TakeWord("\\u") || !ReadHex(low) || low < 0xDC00 || low > 0xDFFF)
        {
          return Fail("half a character");
        }
        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
      }
      else if (code >= 0xDC00 && code <= 0xDFFF)
      {
        return Fail("half a character");
      }
      AppendUtf8(_outText, code);
      return true;
    }
    default:
      return Fail("an escape that JSON does not have");
    }
  }

  [[nodiscard]] bool ReadText(std::string& _outText)
  {
    ++m_at; // the opening quote
    while (m_at < m_text.size())
    {
      const char next = m_text[m_at++];
      if (next == '"')
      {
        return true;
      }
      if (static_cast<unsigned char>(next) < 0x20)
      {
        return Fail("a control character inside a string");
      }
      if (next != '\\')
      {
        _outText.push_back(next);
      }
      else if (!ReadEscape(_outText))
      {
        return false;
      }
    }
    return Fail("the text ends inside a string");
  }

  [[nodiscard]] bool IsDigitAt(std::size_t _at) const noexcept
  {
    return _at < m_text.size() && m_text[_at] >= '0' && m_text[_at] <= '9';
  }

  // JSON's own shape of a number, which is narrower than what `from_chars` takes: no leading plus, no
  // leading zeros, digits on both sides of a point.
  [[nodiscard]] bool ReadNumber(JsonValue& _outValue)
  {
    std::size_t end = m_at;
    if (end < m_text.size() && m_text[end] == '-')
    {
      ++end;
    }
    if (!IsDigitAt(end))
    {
      return Fail("a value is expected");
    }
    if (m_text[end] == '0')
    {
      ++end;
    }
    else
    {
      while (IsDigitAt(end))
      {
        ++end;
      }
    }
    if (end < m_text.size() && m_text[end] == '.')
    {
      ++end;
      if (!IsDigitAt(end))
      {
        return Fail("digits are expected after the point");
      }
      while (IsDigitAt(end))
      {
        ++end;
      }
    }
    if (end < m_text.size() && (m_text[end] == 'e' || m_text[end] == 'E'))
    {
      ++end;
      if (end < m_text.size() && (m_text[end] == '+' || m_text[end] == '-'))
      {
        ++end;
      }
      if (!IsDigitAt(end))
      {
        return Fail("digits are expected in the exponent");
      }
      while (IsDigitAt(end))
      {
        ++end;
      }
    }
    const char* const first = m_text.data() + m_at;
    const char* const last = m_text.data() + end;
    const std::from_chars_result result = std::from_chars(first, last, _outValue.number);
    if (result.ec != std::errc() || result.ptr != last)
    {
      return Fail("a number out of range");
    }
    _outValue.kind = JsonValue::Kind::Number;
    m_at = end;
    return true;
  }

  std::string_view m_text;
  std::size_t m_at = 0;
  std::string m_problem;
};

} // namespace

const JsonValue* JsonValue::Find(std::string_view _name) const noexcept
{
  for (std::size_t index = 0; index < names.size(); ++index)
  {
    if (names[index] == _name)
    {
      return &items[index];
    }
  }
  return nullptr;
}

double JsonValue::NumberOr(std::string_view _name, double _otherwise) const noexcept
{
  const JsonValue* const found = Find(_name);
  return found != nullptr && found->kind == Kind::Number ? found->number : _otherwise;
}

std::optional<JsonValue> ParseJson(std::string_view _text, std::string* _outProblem)
{
  Reader reader(_text);
  JsonValue value;
  if (reader.ReadWhole(value))
  {
    return value;
  }
  if (_outProblem != nullptr)
  {
    *_outProblem = reader.Problem();
  }
  return std::nullopt;
}

} // namespace Neuron
