/**
 * @file platform.h
 * @brief How Qt draws and where taps come from on the device.
 */
#pragma once

#include <QByteArray>
#include <QString>
#include <string>
#include <vector>

namespace aember::clock {

/// "linuxfb" if @p framebuffer is a character device, otherwise
/// "offscreen" (LXC's optional bind leaves an empty file when the host has
/// no framebuffer; linuxfb aborts on it). Same rule as aember-monitor.
QByteArray ChoosePlatform(const QString& framebuffer);

/// What an evdev device can report (EVIOCGBIT).
struct InputCaps {
  QString path;
  bool abs_xy = false;     ///< ABS_X and ABS_Y
  bool btn_touch = false;  ///< BTN_TOUCH (a touchscreen)
  bool btn_left = false;   ///< BTN_LEFT
};

/// The capabilities of every /dev/input/event* in @p dir (unreadable ones
/// are skipped).
std::vector<InputCaps> ScanInputs(const QString& dir);

/// QT_QPA_EVDEV_MOUSE_PARAMETERS for absolute pointers Qt's own discovery
/// misses: absolute X/Y with a left button but no BTN_TOUCH (QEMU's
/// usb-tablet, some touch controllers). Empty when there are none, so a
/// real touchscreen or mouse keeps Qt's discovery.
QByteArray AbsolutePointerParameters(const std::vector<InputCaps>& inputs);

/// <prefix>/share/aember-clock/fonts for the program at @p argv0 (an
/// absolute path) or else @p self_exe (/proc/self/exe). argv0 wins: started
/// through a dynamic loader (`aember-cli/run.py dev`), /proc/self/exe is
/// the loader. Neither: /usr/share/aember-clock/fonts.
std::string FontDir(const char* argv0, const std::string& self_exe);

}  // namespace aember::clock
