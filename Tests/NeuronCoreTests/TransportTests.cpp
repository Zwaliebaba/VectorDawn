#include "pch.h"

#include "DelayedTransport.h"
#include "LoopbackTransport.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronCoreTests
{

namespace
{

std::vector<std::byte> Numbered(std::uint8_t _number)
{
  return {std::byte{_number}};
}

// The numbers of everything waiting at one end, in the order it arrives.
std::vector<int> Drain(Neuron::Transport& _transport, Neuron::Delivery _delivery)
{
  std::vector<int> numbers;
  Neuron::Message message;
  while (_transport.Receive(message))
  {
    if (message.delivery == _delivery && message.bytes.size() == 1)
    {
      numbers.push_back(static_cast<int>(message.bytes.front()));
    }
  }
  return numbers;
}

} // namespace

TEST_CLASS(TransportTests)
{
public:
  TEST_METHOD(LoopbackCarriesBothWaysAndKeepsMessagesWhole)
  {
    Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
    const std::vector<std::byte> hello = {std::byte{1}, std::byte{2}, std::byte{3}};
    pair.first->Send(Neuron::Delivery::Reliable, hello);
    pair.second->Send(Neuron::Delivery::Datagram, Numbered(9));

    Neuron::Message message;
    Assert::IsTrue(pair.second->Receive(message));
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable && message.bytes == hello);
    Assert::IsFalse(pair.second->Receive(message));
    Assert::IsTrue(pair.first->Receive(message));
    Assert::IsTrue(message.delivery == Neuron::Delivery::Datagram && message.bytes == Numbered(9));
  }

  TEST_METHOD(LoopbackRefusesADatagramThatIsTooLargeAndClosesWithEitherEnd)
  {
    Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
    const std::vector<std::byte> large(Neuron::MAX_DATAGRAM_BYTES + 1);
    pair.first->Send(Neuron::Delivery::Datagram, large);
    pair.first->Send(Neuron::Delivery::Reliable, large);
    Neuron::Message message;
    Assert::IsTrue(pair.second->Receive(message));
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
    Assert::IsFalse(pair.second->Receive(message));

    Assert::IsTrue(pair.first->IsOpen());
    pair.second.reset();
    Assert::IsFalse(pair.first->IsOpen());
  }

  TEST_METHOD(TheDialHoldsAMessageForItsDelayInEachDirection)
  {
    Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
    Neuron::DelayedTransport dial(*pair.first, 1);
    dial.SetConditions({.delayMilliseconds = 50});

    dial.Advance(1000);
    dial.Send(Neuron::Delivery::Datagram, Numbered(1));
    dial.Advance(1049);
    Assert::IsTrue(Drain(*pair.second, Neuron::Delivery::Datagram).empty());
    dial.Advance(1050);
    Assert::IsTrue(Drain(*pair.second, Neuron::Delivery::Datagram) == std::vector<int>{1});

    // The way back is held as long again: a round trip is twice the dial.
    pair.second->Send(Neuron::Delivery::Datagram, Numbered(2));
    dial.Advance(1060);
    dial.Advance(1109);
    Assert::IsTrue(Drain(dial, Neuron::Delivery::Datagram).empty());
    dial.Advance(1110);
    Assert::IsTrue(Drain(dial, Neuron::Delivery::Datagram) == std::vector<int>{2});
  }

  TEST_METHOD(TheDialLosesDatagramsAndNeverAReliableMessage)
  {
    Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
    Neuron::DelayedTransport dial(*pair.first, 7);
    dial.SetConditions({.datagramLossPercent = 100});
    for (std::uint8_t number = 0; number < 20; ++number)
    {
      dial.Send(Neuron::Delivery::Datagram, Numbered(number));
      dial.Send(Neuron::Delivery::Reliable, Numbered(number));
    }
    dial.Advance(1);
    Neuron::Message message;
    int reliable = 0;
    while (pair.second->Receive(message))
    {
      Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
      ++reliable;
    }
    Assert::AreEqual(20, reliable);

    // At thirty percent, about three in ten are lost: between two and four hundred of a thousand.
    dial.SetConditions({.datagramLossPercent = 30});
    for (int sent = 0; sent < 1000; ++sent)
    {
      dial.Send(Neuron::Delivery::Datagram, Numbered(0));
    }
    dial.Advance(2);
    const int arrived = static_cast<int>(Drain(*pair.second, Neuron::Delivery::Datagram).size());
    Assert::IsTrue(arrived > 600 && arrived < 800);
  }

  TEST_METHOD(JitterReordersDatagramsAndNotReliableMessages)
  {
    Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
    Neuron::DelayedTransport dial(*pair.first, 3);
    dial.SetConditions({.delayMilliseconds = 20, .jitterMilliseconds = 40});
    for (std::uint8_t number = 0; number < 50; ++number)
    {
      dial.Advance(number);
      dial.Send(Neuron::Delivery::Datagram, Numbered(number));
      dial.Send(Neuron::Delivery::Reliable, Numbered(number));
    }

    std::vector<int> datagrams;
    std::vector<int> reliable;
    for (std::uint64_t now = 50; now < 200; ++now)
    {
      dial.Advance(now);
      Neuron::Message message;
      while (pair.second->Receive(message))
      {
        (message.delivery == Neuron::Delivery::Datagram ? datagrams : reliable).push_back(static_cast<int>(message.bytes.front()));
      }
    }

    Assert::AreEqual(50, static_cast<int>(datagrams.size()));
    Assert::AreEqual(50, static_cast<int>(reliable.size()));
    bool datagramsInOrder = true;
    for (std::size_t index = 0; index < 50; ++index)
    {
      Assert::AreEqual(static_cast<int>(index), reliable[index]);
      datagramsInOrder = datagramsInOrder && datagrams[index] == static_cast<int>(index);
    }
    Assert::IsFalse(datagramsInOrder);
  }

  TEST_METHOD(TheSameSeedIsTheSameNetwork)
  {
    std::vector<int> runs[2];
    for (std::vector<int>& run : runs)
    {
      Neuron::LoopbackTransport::Pair pair = Neuron::LoopbackTransport::MakePair();
      Neuron::DelayedTransport dial(*pair.first, 42);
      dial.SetConditions({.delayMilliseconds = 10, .jitterMilliseconds = 30, .datagramLossPercent = 20});
      for (std::uint8_t number = 0; number < 100; ++number)
      {
        dial.Advance(number);
        dial.Send(Neuron::Delivery::Datagram, Numbered(number));
        for (const int arrived : Drain(*pair.second, Neuron::Delivery::Datagram))
        {
          run.push_back(arrived);
        }
      }
    }
    Assert::IsFalse(runs[0].empty());
    Assert::IsTrue(runs[0] == runs[1]);
  }
};

} // namespace NeuronCoreTests
