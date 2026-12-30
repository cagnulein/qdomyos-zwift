#ifndef TRAINPROGRAMLAPBOUNDARY_H
#define TRAINPROGRAMLAPBOUNDARY_H

// A ZWO ramp can retain a positive duration on its final micro-step.
// A following row whose ramp elapsed time is zero marks a new segment.
constexpr bool shouldEmitTrainProgramAutoLap(bool enabled, int rampRemainingSeconds,
                                               bool nextStartsSegment) {
    return enabled && (rampRemainingSeconds == 0 ||
                       (rampRemainingSeconds > 0 && nextStartsSegment));
}

#endif
