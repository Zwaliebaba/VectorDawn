#include "pch.h"

#include "Json.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronCoreTests
{

namespace
{

// A text that has to be JSON, read. The test fails here when it is not.
[[nodiscard]] Neuron::JsonValue Parsed(std::string_view _text)
{
  std::optional<Neuron::JsonValue> value = Neuron::ParseJson(_text);
  Assert::IsTrue(value.has_value());
  return std::move(value).value_or(Neuron::JsonValue{});
}

} // namespace

TEST_CLASS(JsonTests)
{
public:
  TEST_METHOD(ATableOfNumbersTextsAndListsIsRead)
  {
    const Neuron::JsonValue value =
      Parsed(R"( { "version": 1, "name": "Shot", "files": ["a.wav", "b.wav"], "loud": -0.5e1, "on": true, "none": null } )");
    Assert::IsTrue(value.kind == Neuron::JsonValue::Kind::Object);
    Assert::AreEqual(1.0, value.NumberOr("version", 0.0));
    Assert::AreEqual(-5.0, value.NumberOr("loud", 0.0));
    Assert::AreEqual(std::string("Shot"), value.Find("name")->text);
    const Neuron::JsonValue* const files = value.Find("files");
    Assert::IsTrue(files != nullptr && files->kind == Neuron::JsonValue::Kind::List && files->items.size() == 2);
    Assert::AreEqual(std::string("b.wav"), files->items[1].text);
    Assert::IsTrue(value.Find("on")->boolean);
    Assert::IsTrue(value.Find("none")->kind == Neuron::JsonValue::Kind::Null);
  }

  TEST_METHOD(MembersStayInTheOrderTheyWereWritten)
  {
    const Neuron::JsonValue value = Parsed(R"({"b": 1, "a": 2, "c": 3})");
    Assert::IsTrue(value.names.size() == 3);
    Assert::AreEqual(std::string("b"), value.names[0]);
    Assert::AreEqual(std::string("c"), value.names[2]);
  }

  TEST_METHOD(AMissingMemberOrOneOfAnotherKindGivesTheFallback)
  {
    const Neuron::JsonValue value = Parsed(R"({"volume": "loud"})");
    Assert::AreEqual(0.7, value.NumberOr("volume", 0.7));
    Assert::AreEqual(0.3, value.NumberOr("pitch", 0.3));
    Assert::IsTrue(value.Find("pitch") == nullptr);
    Assert::IsTrue(value.Find("volume")->Find("deeper") == nullptr);
  }

  TEST_METHOD(EscapesInAStringAreTakenApart)
  {
    const Neuron::JsonValue value = Parsed(R"(["a\"b\\c\/d\n\t", "\u00e9\u20ac", "\ud83d\ude00"])");
    Assert::IsTrue(value.items.size() == 3);
    Assert::AreEqual(std::string("a\"b\\c/d\n\t"), value.items[0].text);
    Assert::AreEqual(std::string("\xC3\xA9\xE2\x82\xAC"), value.items[1].text);
    Assert::AreEqual(std::string("\xF0\x9F\x98\x80"), value.items[2].text);
  }

  TEST_METHOD(EmptyListsAndObjectsAreRead)
  {
    const Neuron::JsonValue value = Parsed("{\"a\":[],\"b\":{}}");
    Assert::IsTrue(value.Find("a")->items.empty() && value.Find("a")->kind == Neuron::JsonValue::Kind::List);
    Assert::IsTrue(value.Find("b")->names.empty() && value.Find("b")->kind == Neuron::JsonValue::Kind::Object);
  }

  TEST_METHOD(WhatIsNotJsonIsRefusedWithAReason)
  {
    for (const char* const text : {"",     "{",     "[1,]",        "{\"a\" 1}",  "{\"a\":1,}",  "{a:1}",         "[01]",
                                   "[1.]", "[+1]",  "[1e]",        "\"open",     "[\"\\x\"]",   "[\"\\ud83d\"]", "[\"\\ude00\"]",
                                   "tru",  "[1] 2", "{\"a\":1} x", "[\"a\nb\"]", "// note\n{}", "[1e999]"})
    {
      std::string problem;
      Assert::IsFalse(Neuron::ParseJson(text, &problem).has_value());
      Assert::IsFalse(problem.empty());
    }
  }

  TEST_METHOD(ATextNestedTooDeepIsRefusedAndOneAtTheLimitIsRead)
  {
    const std::string atLimit = std::string(Neuron::MAX_JSON_DEPTH, '[') + std::string(Neuron::MAX_JSON_DEPTH, ']');
    const std::string tooDeep = "[" + atLimit + "]";
    Assert::IsTrue(Neuron::ParseJson(atLimit).has_value());
    Assert::IsFalse(Neuron::ParseJson(tooDeep).has_value());
    Assert::IsFalse(Neuron::ParseJson(std::string(100000, '[')).has_value());
  }

  TEST_METHOD(TheProblemSaysWhere)
  {
    std::string problem;
    Assert::IsFalse(Neuron::ParseJson("{\"a\": ?}", &problem).has_value());
    Assert::IsTrue(problem.find("at byte 6") != std::string::npos);
  }
};

} // namespace NeuronCoreTests
