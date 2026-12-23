#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

namespace Game
{

// One number for the files a world is read from (ADR-063). A client says it at the hello and a server
// whose own differs turns the client away, so two ends never play on different ground without knowing.
// It is FNV-1a over 64 bits: it catches a copy that is old, changed or damaged, and it is no defense
// against a client that lies, which says whatever number it likes.

using WorldHash = std::uint64_t;

/// The hash of nothing. An arena that was not read from files has it.
inline constexpr WorldHash NO_WORLD_HASH = 0xCBF29CE484222325ULL;

/// Take `_bytes` into `_hash` as one file: its length goes in too, so that two files are not the same as
/// one that holds both.
[[nodiscard]] WorldHash HashFile(std::span<const std::byte> _bytes, WorldHash _hash = NO_WORLD_HASH) noexcept;

/// The hash of the files at `_paths`, in that order. Nothing when one of them cannot be read.
[[nodiscard]] std::optional<WorldHash> HashFiles(std::span<const std::filesystem::path> _paths);

} // namespace Game
