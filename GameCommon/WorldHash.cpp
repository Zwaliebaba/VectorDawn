#include "pch.h"

#include "WorldHash.h"

#include <fstream>
#include <vector>

namespace Game
{

namespace
{

constexpr WorldHash FNV_PRIME = 0x00000100000001B3ULL;

[[nodiscard]] WorldHash Mixed(WorldHash _hash, std::byte _byte) noexcept
{
  return (_hash ^ static_cast<WorldHash>(_byte)) * FNV_PRIME;
}

} // namespace

WorldHash HashFile(std::span<const std::byte> _bytes, WorldHash _hash) noexcept
{
  std::uint64_t length = _bytes.size();
  for (std::size_t index = 0; index < sizeof(length); ++index)
  {
    _hash = Mixed(_hash, static_cast<std::byte>(length & 0xFFU));
    length >>= 8U;
  }
  for (const std::byte byte : _bytes)
  {
    _hash = Mixed(_hash, byte);
  }
  return _hash;
}

std::optional<WorldHash> HashFiles(std::span<const std::filesystem::path> _paths)
{
  WorldHash hash = NO_WORLD_HASH;
  std::vector<char> bytes;
  for (const std::filesystem::path& path : _paths)
  {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
      return std::nullopt;
    }
    const std::streamoff size = file.tellg();
    if (size < 0)
    {
      return std::nullopt;
    }
    bytes.resize(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!bytes.empty() && !file.read(bytes.data(), size))
    {
      return std::nullopt;
    }
    hash = HashFile(std::as_bytes(std::span<const char>(bytes)), hash);
  }
  return hash;
}

} // namespace Game
