#include "pch.h"

#include "ByteReader.h"
#include "ByteWriter.h"

#include <cstddef>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronCoreTests
{

TEST_CLASS(ByteStreamTests)
{
public:
  TEST_METHOD(WhatIsWrittenIsReadBack)
  {
    std::vector<std::byte> bytes;
    Neuron::ByteWriter writer(bytes);
    writer.WriteU8(200);
    writer.WriteI8(-100);
    writer.WriteU16(60000);
    writer.WriteI16(-30000);
    writer.WriteU32(4000000000U);
    writer.WriteFloat(-1.25f);
    Assert::AreEqual(14, static_cast<int>(bytes.size()));

    Neuron::ByteReader reader(bytes);
    Assert::AreEqual(200, static_cast<int>(reader.ReadU8()));
    Assert::AreEqual(-100, static_cast<int>(reader.ReadI8()));
    Assert::AreEqual(60000, static_cast<int>(reader.ReadU16()));
    Assert::AreEqual(-30000, static_cast<int>(reader.ReadI16()));
    Assert::IsTrue(reader.ReadU32() == 4000000000U);
    Assert::AreEqual(-1.25f, reader.ReadFloat(), 0.0f);
    Assert::IsTrue(reader.OkAndDone());
  }

  TEST_METHOD(ValuesAreLittleEndian)
  {
    std::vector<std::byte> bytes;
    Neuron::ByteWriter writer(bytes);
    writer.WriteU16(0x1234);
    Assert::IsTrue(bytes[0] == std::byte{0x34} && bytes[1] == std::byte{0x12});
  }

  TEST_METHOD(AReadPastTheEndFailsAndStaysFailed)
  {
    std::vector<std::byte> bytes;
    Neuron::ByteWriter writer(bytes);
    writer.WriteU16(7);
    writer.WriteU8(9);

    Neuron::ByteReader reader(bytes);
    Assert::AreEqual(7, static_cast<int>(reader.ReadU16()));
    Assert::IsTrue(reader.Ok());
    Assert::IsFalse(reader.OkAndDone()); // a byte is left over
    Assert::IsTrue(reader.ReadU32() == 0U);
    Assert::IsFalse(reader.Ok());
    // The byte that is there is not handed out after a failure: a failed message is refused whole.
    Assert::AreEqual(0, static_cast<int>(reader.ReadU8()));
    Assert::IsFalse(reader.OkAndDone());
  }
};

} // namespace NeuronCoreTests
