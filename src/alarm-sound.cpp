#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <numbers>

#include <fcntl.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <aember-clock/alarm-sound.h>

namespace aember::clock {

namespace {

/// The type of ioctl()'s request parameter: unsigned long in glibc, int in
/// musl.
template <typename Request>
Request RequestOf(int (*)(int, Request, ...));
using IoctlRequest = decltype(RequestOf(&::ioctl));

/// ::ioctl with @p request converted to the C library's type.
/// Regression: musl's ioctl takes an int, and ALSA's request numbers
/// (_IOR/_IOW with the read bit) overflow it: -Werror=overflow broke the
/// musl builds.
template <typename... Args>
int Ioctl(int fd, unsigned long request, Args... args) {
  return ::ioctl(fd, static_cast<IoctlRequest>(request), args...);
}

}  // namespace

std::vector<std::int16_t> AlarmPcm(std::int64_t offset, int frames) {
  constexpr double kHz = 880.0;
  constexpr int kBeep = kSoundRate * 150 / 1000;
  constexpr int kGap = kSoundRate * 100 / 1000;
  constexpr int kBeeps = 4;
  constexpr int kFade = kSoundRate / 200;  // 5 ms edges: no clicks
  std::vector<std::int16_t> out(static_cast<std::size_t>(frames) *
                                kSoundChannels);
  for (int i = 0; i < frames; ++i) {
    const std::int64_t n = offset + i;
    const int in_pattern = static_cast<int>(n % kPatternFrames);
    const int slot = in_pattern / (kBeep + kGap);
    const int in_slot = in_pattern % (kBeep + kGap);
    double v = 0;
    if (slot < kBeeps && in_slot < kBeep) {
      const double edge = std::min(
          {1.0, in_slot / double(kFade), (kBeep - in_slot) / double(kFade)});
      const double ramp = std::min(
          1.0, 0.15 + 0.85 * double(n) / (double(kRampS) * kSoundRate));
      v = std::sin(2 * std::numbers::pi * kHz * double(n) / kSoundRate) * edge *
          ramp * 0.8;
    }
    const auto s = static_cast<std::int16_t>(std::lround(v * 32767));
    for (int c = 0; c < kSoundChannels; ++c) {
      out[static_cast<std::size_t>(i) * kSoundChannels + c] = s;
    }
  }
  return out;
}

std::string FindPcm(const std::string& card_name, const std::string& dev_dir) {
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator{dev_dir, ec}) {
    const std::string name = e.path().filename().string();
    if (!name.starts_with("controlC")) continue;
    const int fd = ::open(e.path().c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) continue;
    snd_ctl_card_info info{};
    const bool ok = Ioctl(fd, SNDRV_CTL_IOCTL_CARD_INFO, &info) == 0;
    ::close(fd);
    const auto* id = reinterpret_cast<const char*>(info.id);
    const auto* longname = reinterpret_cast<const char*>(info.name);
    if (ok && (card_name == id || card_name == longname ||
               std::strstr(longname, card_name.c_str()) != nullptr)) {
      return dev_dir + "/pcmC" + std::to_string(info.card) + "D0p";
    }
  }
  return {};
}

namespace {

// snd_pcm_hw_params as tinyalsa fills it: everything allowed, then the
// few fields we need pinned to one value.
void SetMask(snd_pcm_hw_params& p, int param, unsigned bit) {
  snd_mask& m = p.masks[param - SNDRV_PCM_HW_PARAM_FIRST_MASK];
  std::memset(m.bits, 0, sizeof m.bits);
  m.bits[bit >> 5] |= 1U << (bit & 31);
}

void SetInt(snd_pcm_hw_params& p, int param, unsigned value) {
  snd_interval& i = p.intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
  i.min = i.max = value;
  i.integer = 1;
}

snd_pcm_hw_params HwParams() {
  snd_pcm_hw_params p{};
  for (auto& m : p.masks) std::memset(m.bits, 0xff, sizeof m.bits);
  for (auto& i : p.intervals) {
    i.min = 0;
    i.max = UINT_MAX;
  }
  p.rmask = ~0U;
  SetMask(p, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
  SetMask(p, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
  SetMask(p, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
  SetInt(p, SNDRV_PCM_HW_PARAM_SAMPLE_BITS, 16);
  SetInt(p, SNDRV_PCM_HW_PARAM_FRAME_BITS, 16 * kSoundChannels);
  SetInt(p, SNDRV_PCM_HW_PARAM_CHANNELS, kSoundChannels);
  SetInt(p, SNDRV_PCM_HW_PARAM_RATE, kSoundRate);
  SetInt(p, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, 1024);
  SetInt(p, SNDRV_PCM_HW_PARAM_PERIODS, 4);
  return p;
}

}  // namespace

void AlarmSound::Start() {
  if (playing()) return;
  const std::string pcm = FindPcm();
  if (pcm.empty()) return;
  stop_ = false;
  thread_ = std::thread{[this, pcm] { Run(pcm); }};
}

void AlarmSound::Stop() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
}

void AlarmSound::Run(const std::string& pcm) {
  const int fd = ::open(pcm.c_str(), O_WRONLY | O_CLOEXEC);
  if (fd < 0) return;
  snd_pcm_hw_params hw = HwParams();
  if (Ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) != 0 ||
      Ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) != 0) {
    ::close(fd);
    return;
  }
  constexpr int kChunk = 1024;
  std::int64_t offset = 0;
  while (!stop_) {
    std::vector<std::int16_t> pcm_data = AlarmPcm(offset, kChunk);
    snd_xferi x{};
    x.buf = pcm_data.data();
    x.frames = kChunk;
    if (Ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) != 0) {
      if (errno == EPIPE && Ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) == 0) continue;
      break;  // the card went away
    }
    offset += kChunk;
  }
  Ioctl(fd, SNDRV_PCM_IOCTL_DROP);
  ::close(fd);
}

}  // namespace aember::clock
