#ifndef FITSHOWSTOPCOMMAND_H
#define FITSHOWSTOPCOMMAND_H

#include <cstdint>

constexpr uint8_t FITSHOW_CONTROL_STOP = 3;
constexpr uint8_t FITSHOW_CONTROL_PAUSE = 6;
// Pause of the FitShow 5.6.0 and Merach 5.5.1.0 apps.
constexpr uint8_t FITSHOW_CONTROL_PAUSE_V2 = 10;
constexpr uint8_t FITSHOW_CONTROL_RESUME_V11 = 9;
constexpr uint8_t FITSHOW_CONTROL_PAUSE_V11 = 10;
constexpr uint8_t FITSHOW_STATUS_PAUSED = 10;
// Paused status in the short status frame 02 51 08 59 03
// (Fassi F 9.4 HRC with the Anyrun app, #646).
constexpr uint8_t FITSHOW_STATUS_PAUSED_SHORT = 8;

// Explicit Stop must not depend on the workout's paused state.
// Only FS devices advertising v1.1 Pause use the new path; Merach stays unchanged.
constexpr uint8_t fitshowStopCommand(bool pauseRequested, bool merachT12, bool fsPauseV11 = false) {
    return !pauseRequested ? FITSHOW_CONTROL_STOP
                           : ((merachT12 || fsPauseV11) ? FITSHOW_CONTROL_PAUSE_V11 : FITSHOW_CONTROL_PAUSE);
}

// Preserve Merach's existing policy; v1.1 FS can fall back if Pause is unacknowledged.
constexpr bool fitshowShouldFallbackToStop(uint8_t command, bool pauseStillRequested, bool fsPauseV11 = false) {
    return pauseStillRequested &&
           (command == FITSHOW_CONTROL_PAUSE || (fsPauseV11 && command == FITSHOW_CONTROL_PAUSE_V11));
}

#endif // FITSHOWSTOPCOMMAND_H
