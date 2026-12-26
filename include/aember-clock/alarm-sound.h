#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace aember::clock {

inline constexpr int kSoundRate = 48000;
inline constexpr int kSoundChannels = 2;
/// The pattern repeats every this many frames (four beeps, a pause).
inline constexpr int kPatternFrames = kSoundRate * 2;
/// From quiet to full volume over this long.
inline constexpr int kRampS = 30;

/// Interleaved stereo S16 samples of the alarm, @p frames from frame
/// @p offset since it started: 880 Hz beeps (150 ms on, 100 ms off, four
/// of them, then a pause), getting louder over kRampS. Pure.
std::vector<std::int16_t> AlarmPcm(std::int64_t offset, int frames);

/// The ALSA playback device of the card called @p card_name
/// (/dev/snd/pcmC<n>D0p), found through /dev/snd/controlC*; empty if none.
std::string FindPcm(const std::string& card_name = "aember-speaker",
                    const std::string& dev_dir = "/dev/snd");

/// Plays AlarmPcm on a thread, through the kernel's ALSA interface
/// directly (no libasound: the SDK has none). Without a sound card
/// Start() does nothing.
class AlarmSound {
 public:
  AlarmSound() = default;
  AlarmSound(const AlarmSound&) = delete;
  AlarmSound& operator=(const AlarmSound&) = delete;
  ~AlarmSound() { Stop(); }

  void Start();
  void Stop();
  [[nodiscard]] bool playing() const { return thread_.joinable(); }

 private:
  void Run(const std::string& pcm);

  std::thread thread_;
  std::atomic<bool> stop_{false};
};

}  // namespace aember::clock
