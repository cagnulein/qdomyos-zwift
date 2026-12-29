#ifndef DISTANCESPEEDESTIMATOR_H
#define DISTANCESPEEDESTIMATOR_H

#include <cstdint>
#include <deque>

// Speed from a cumulative distance counter, in metres. Timestamps must be monotonic milliseconds.
// A 15-second window averages coarse (e.g. 10 m) distance steps; never extrapolate a stale counter.
class DistanceSpeedEstimator {
  public:
    void reset() { samples.clear(); speed = 0; }

    double update(std::int64_t now, std::uint32_t distance, std::uint16_t strokes, bool moving) {
        if (!moving) {
            reset();
            return 0;
        }
        if (!samples.empty() && (now <= samples.back().time || now - lastPacket > 5000 ||
            distance < samples.back().distance || strokes < lastStrokes))
            reset();
        if (samples.empty()) {
            samples.push_back({now, distance});
            lastPacket = lastStroke = lastDistance = now;
            lastStrokes = strokes;
            return 0;
        }
        if (strokes != lastStrokes)
            lastStroke = now;
        if (distance != samples.back().distance)
            lastDistance = now;
        lastPacket = now;
        lastStrokes = strokes;
        if (now - lastStroke >= 6000 || now - lastDistance >= 8000) {
            reset();
            return 0;
        }
        samples.push_back({now, distance});
        while (samples.size() > 1 && samples[1].time <= now - 15000)
            samples.pop_front();
        const auto elapsed = now - samples.front().time;
        if (elapsed < 10000) {
            speed = 0;
        } else {
            speed = (distance - samples.front().distance) * 3600.0 / elapsed;
            // A counter jump/reset must not generate an extreme speed or contaminate the next window.
            if (speed > 60.0)
                reset();
        }
        return speed;
    }

    double current(std::int64_t now) {
        if (!samples.empty() && (now - lastPacket >= 5000 || now - lastStroke >= 6000 || now - lastDistance >= 8000))
            reset();
        return speed;
    }

  private:
    struct Sample { std::int64_t time; std::uint32_t distance; };
    std::deque<Sample> samples;
    std::int64_t lastPacket = 0, lastStroke = 0, lastDistance = 0;
    std::uint16_t lastStrokes = 0;
    double speed = 0;
};
#endif
