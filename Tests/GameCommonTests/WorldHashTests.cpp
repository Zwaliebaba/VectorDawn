#include "pch.h"

#include "Arena.h"
#include "WorldHash.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

std::span<const std::byte> BytesOf(std::string_view _text)
{
  return std::as_bytes(std::span<const char>(_text));
}

void Write(const std::filesystem::path& _path, std::string_view _text)
{
  std::ofstream out(_path, std::ios::binary | std::ios::trunc);
  out.write(_text.data(), static_cast<std::streamsize>(_text.size()));
}

} // namespace

TEST_CLASS(WorldHashTests)
{
public:
  TEST_METHOD(TheHashIsTheSameForTheSameBytesAndAnotherForAnyOther)
  {
    Assert::IsTrue(Game::HashFile(BytesOf("Hub 0 0 0\n")) == Game::HashFile(BytesOf("Hub 0 0 0\n")));
    Assert::IsTrue(Game::HashFile(BytesOf("Hub 0 0 0\n")) != Game::HashFile(BytesOf("Hub 0 0 1\n")));
    Assert::IsTrue(Game::HashFile(BytesOf("Hub 0 0 0\n")) != Game::HashFile(BytesOf("Hub 0 0 0")));
    // A file that is there and empty is not no file.
    Assert::IsTrue(Game::HashFile({}) != Game::NO_WORLD_HASH);
    // FNV-1a over 64 bits of the length in eight bytes and then "a", worked out apart from this code: the
    // number is the same on every machine, or two machines could never agree.
    Assert::IsTrue(Game::HashFile(BytesOf("a")) == 0x529A4DDC8FF56BBFULL);
  }

  TEST_METHOD(TwoFilesAreNotOneThatHoldsBoth)
  {
    const Game::WorldHash apart = Game::HashFile(BytesOf("cd"), Game::HashFile(BytesOf("ab")));
    const Game::WorldHash moved = Game::HashFile(BytesOf("bcd"), Game::HashFile(BytesOf("a")));
    const Game::WorldHash joined = Game::HashFile({}, Game::HashFile(BytesOf("abcd")));
    Assert::IsTrue(apart != moved && apart != joined && moved != joined);
    // And their order counts.
    Assert::IsTrue(apart != Game::HashFile(BytesOf("ab"), Game::HashFile(BytesOf("cd"))));
  }

  TEST_METHOD(FilesAreHashedAsTheirBytesAndAMissingOneIsNoHash)
  {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "VectorDawnWorldHashTests";
    std::filesystem::create_directories(directory);
    const std::array<std::filesystem::path, 2> files{directory / "One.bin", directory / "Two.bin"};
    Write(files[0], std::string_view("one\r\n\0two", 9));
    Write(files[1], "");

    const std::optional<Game::WorldHash> hash = Game::HashFiles(files);
    if (!hash.has_value())
    {
      Assert::Fail(L"Two files that are there were not read.");
      return;
    }
    Assert::IsTrue(*hash == Game::HashFile({}, Game::HashFile(BytesOf(std::string_view("one\r\n\0two", 9)))));

    std::filesystem::remove(files[1]);
    Assert::IsFalse(Game::HashFiles(files).has_value());
    Assert::IsTrue(Game::HashFiles({}) == Game::NO_WORLD_HASH);

    std::error_code failed;
    std::filesystem::remove_all(directory, failed);
  }

  TEST_METHOD(AnArenaThatWasMadeHasTheHashOfNothing)
  {
    const Game::Arena made(Game::Heightfield::Flat({.cellsX = 4, .cellsZ = 4, .spacingMeters = 2.0f}, 0.0f), {});
    Assert::IsTrue(made.Hash() == Game::NO_WORLD_HASH);
  }
};

} // namespace GameCommonTests
