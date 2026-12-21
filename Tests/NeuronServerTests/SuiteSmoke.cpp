#include "pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronServerTests
{

// A suite with no tests passes vstest as "no tests found" (AGENTS.md §3). This is the placeholder
// that makes the suite real; delete it when the first test of NeuronServer lands, and not before.
TEST_CLASS(SuiteSmoke)
{
public:
  TEST_METHOD(SuiteRuns)
  {
    Assert::IsTrue(true);
  }
};

} // namespace NeuronServerTests
