#pragma once

#include "SoundClip.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>

namespace Neuron
{

/// The most a WAV file may hold and still be read: ten minutes of two channels. A file is read whole.
inline constexpr std::size_t MAX_WAV_SAMPLES = std::size_t{SOUND_SAMPLES_PER_SECOND} * 2 * 600;

/// The clip in the bytes of a WAV file (ADR-038). What is read is plain: samples of 16 bits or of 32-bit
/// float, one channel or two, at `SOUND_SAMPLES_PER_SECOND`. Nothing comes back for anything else, or for
/// bytes that are not a whole WAV file; the bytes are not trusted.
[[nodiscard]] std::optional<SoundClip> ReadWav(std::span<const std::byte> _bytes);

/// The clip in a WAV file, or nothing when there is no such file or `ReadWav` refuses it.
[[nodiscard]] std::optional<SoundClip> LoadWav(const std::filesystem::path& _path);

} // namespace Neuron
