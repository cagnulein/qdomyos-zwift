#ifndef FITSHOWSTOPCOMMAND_H
#define FITSHOWSTOPCOMMAND_H

#include <cstdint>

constexpr uint8_t FITSHOW_CONTROL_STOP = 3;
constexpr uint8_t FITSHOW_CONTROL_PAUSE = 6;
// Pause of the FitShow 5.6.0 and Merach 5.5.1.0 apps.
constexpr uint8_t FITSHOW_CONTROL_PAUSE_V2 = 10;
constexpr uint8_t FITSHOW_STATUS_PAUSED = 10;
// Paused status in the short status frame 02 51 08 59 03
// (Fassi F 9.4 HRC with the Anyrun app, #646).
constexpr uint8_t FITSHOW_STATUS_PAUSED_SHORT = 8;

// Explicit Stop must not depend on the workout's paused state.
constexpr uint8_t fitshowStopCommand(bool pauseRequested, bool merachT12) {
    return !pauseRequested ? FITSHOW_CONTROL_STOP
                           : (merachT12 ? FITSHOW_CONTROL_PAUSE_V2 : FITSHOW_CONTROL_PAUSE);
}

#endif // FITSHOWSTOPCOMMAND_H
