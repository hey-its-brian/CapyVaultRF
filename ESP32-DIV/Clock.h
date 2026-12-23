#pragma once

// Clock screen: large HH:MM with the date under it, and a mode to set them.
// The time is the ESP32's own clock. There is no battery-backed RTC, so it
// reads "not set" after every power-up until it is set here.

namespace ClockUI {

// Runs the screen until the user leaves it. The caller repaints what was
// underneath.
void run();

// True once the clock has been set since power-up.
bool timeIsSet();

}  // namespace ClockUI
