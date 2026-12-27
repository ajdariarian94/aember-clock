/**
 * @file ioctl.h
 * @brief ::ioctl with the request in the C library's type (glibc and musl).
 */
#pragma once

#include <sys/ioctl.h>

namespace aember::clock {

namespace detail {
template <typename Request>
Request RequestOf(int (*)(int, Request, ...));
}  // namespace detail

/// The type of ioctl()'s request parameter: unsigned long in glibc, int in
/// musl.
using IoctlRequest = decltype(detail::RequestOf(&::ioctl));

/// ::ioctl with @p request converted to the C library's type.
/// Regression: musl's ioctl takes an int, and request numbers with the
/// read bit (_IOR: ALSA's SNDRV_*, evdev's EVIOCGBIT) overflow it:
/// -Werror=overflow broke the musl builds.
template <typename... Args>
int Ioctl(int fd, unsigned long request, Args... args) {
  return ::ioctl(fd, static_cast<IoctlRequest>(request), args...);
}

}  // namespace aember::clock
