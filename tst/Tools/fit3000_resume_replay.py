#!/usr/bin/env python3
"""Replay the FIT3000 Resume trace from 2026-12-11 against production queue code.

Run from a full repository checkout:
    python3 tst/Tools/fit3000_resume_replay.py 556a5c1 d8dd175

This is a diagnostic characterization harness, not a Qt/BLE integration test.
It extracts the actual queue methods from each git revision and compiles them
with a deterministic clock and transport/telemetry stubs. The ACK-without-
movement case deliberately asserts the existing blocked/dropped behavior, not
that this behavior is desirable. No actual treadmill is controlled.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

SOURCE = "src/devices/horizontreadmill/horizontreadmill.cpp"


def method(source, name):
    marker = "void horizontreadmill::" + name + "("
    start = source.index(marker)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth and end < len(source):
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    if depth:
        raise ValueError("Unbalanced braces in " + name)
    return source[start:end]


HARNESS = r"""
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
using qint64 = long long;
#define emit
#define QStringLiteral(x) x
static double qAbs(double v) { return std::abs(v); }
static double qBound(double lo, double val, double hi) { return std::clamp(val, lo, hi); }
static double float_one_point_round(double v) { return std::round(v * 10) / 10; }
struct QDateTime {
    static inline qint64 time = 0;
    static qint64 currentMSecsSinceEpoch() { return time; }
};
struct QLowEnergyService {
    enum State { ServiceDiscovered };
    State state() { return ServiceDiscovered; }
};
struct Characteristic { bool isValid() { return true; } };
struct Metric { double v = 0; double value() { return v; } };
struct treadmill {
    void onTrainingProgramTransition() {} // base power-follow reset is outside this replay
};
struct horizontreadmill : treadmill {
    double requestSpeed = -1, requestInclination = -100;
    double fit3000ExpectedSpeed = -1, fit3000ExpectedIncline = -100;
    int requestStart = -1, requestStop = -1;
    bool paused = false, autoResistanceEnable = true, initDone = true;
    bool fit3000PhysicalStop = false, fit3000NewProgramRowPending = false;
    bool fit3000DeceleratingBeforeIncline = false;
    qint64 fit3000Deadline = 0, fit3000NotBefore = 0;
    qint64 fit3000LastSpeedTelemetry = 0, fit3000LastInclineTelemetry = 0;
    double minInclination = -6, maxInclination = 48;
    QLowEnergyService service, *gattFTMSService = &service, *gattCustomService = nullptr;
    Characteristic gattWriteCharControlPointId;
    Metric rawSpeed, rawInclination;
    std::vector<std::pair<char, double>> commands;
    std::vector<std::string> messages;
    bool isPaused() { return paused; }
    bool connected() { return true; }
    bool isFit3000() { return true; }
    double treadmillInclinationOverride(double d) { return d; }
    double treadmillInclinationOverrideReverse(double d, double) { return d; }
    void forceIncline(double v) { commands.push_back({'I', v}); }
    void forceSpeed(double v) { commands.push_back({'S', v}); }
    void debug(const std::string &v) { messages.push_back(v); }
    void updateFit3000Targets();
    void clearFit3000Targets();
    void beginFit3000ProgramRow();
    void onTrainingProgramTransition();
    void telemetry(qint64 t, double s, double i) {
        QDateTime::time = t;
        rawSpeed.v = s;
        rawInclination.v = i;
        fit3000LastSpeedTelemetry = fit3000LastInclineTelemetry = t;
        updateFit3000Targets();
    }
    void row(double s, double i) {
#if NEW_REV
        onTrainingProgramTransition();
#else
        beginFit3000ProgramRow();
#endif
        requestSpeed = s;
        requestInclination = i;
    }
};
#include "queue.cpp"
#include "transition.cpp"

static void resume(horizontreadmill &d) {
    d.telemetry(1000, 4, 6);
    d.paused = true;
    d.telemetry(2000, 0, 0);
    d.paused = false;
    d.requestStart = 1;
    d.row(4, 6);
    d.telemetry(3000, 0, 0);
    assert(d.commands.empty());

    // Seed the fields set in the production FIT3000 Start handler for the
    // two historical revisions. This harness does not execute that handler.
    d.requestStart = -1;
    d.fit3000PhysicalStop = false;
    d.fit3000LastSpeedTelemetry = d.fit3000LastInclineTelemetry = 0;
    d.fit3000NotBefore = 5000;
    d.fit3000Deadline = 18000;
    d.fit3000ExpectedSpeed = -1;
    d.fit3000ExpectedIncline = -100;
    d.fit3000DeceleratingBeforeIncline = false;
    d.telemetry(4000, 0, 0);
    d.telemetry(6000, 0, 0);
    assert(d.commands.empty());
    d.telemetry(7000, 1, 0);
    assert(d.commands.size() == 1 && d.commands[0].first == 'I' && d.commands[0].second == 6);
}

int main() {
    {
        horizontreadmill d;
        resume(d);
        d.telemetry(8000, 1, 6);
        d.telemetry(16999, 1, 6);
        assert(d.commands.size() == 1);
        d.telemetry(17000, 1, 6);
        assert(d.commands.size() == 2 && d.commands[1].first == 'S' && d.commands[1].second == 4);
        std::cout << "PASS normal Resume: confirmed 6%, then 4 km/h after 10s\n";
    }
    {
        horizontreadmill d;
        resume(d);
        // Transport accepts the write; actual incline stays 0. No BLE ACK
        // is parsed here because the production queue uses physical telemetry.
        for (int t = 7500; t < 67000; t += 500) {
            if (t == 40500) d.requestSpeed = 4.5;
            if (t == 41500) d.requestSpeed = 5;
            if (t == 42500) d.requestSpeed = 5.5;
            d.telemetry(t, 1, 0);
        }
        assert(d.commands.size() == 1 && d.requestSpeed == 5.5);
        d.telemetry(67000, 1, 0);
        assert(d.requestSpeed == -1 && d.commands.size() == 1 && d.fit3000Deadline == 0);
        assert(d.messages.back().find("dropping queued movement") != std::string::npos);
        d.row(2.5, 0);
        d.telemetry(111000, 1, 0);
        assert(d.commands.size() == 2 && d.commands[1].first == 'S' && d.commands[1].second == 2.5);
        std::cout << "REPRODUCED ACK without incline: manual requests blocked, timeout drops queue, next row works\n";
    }
    {
        horizontreadmill d;
        resume(d);
        d.paused = true;
        d.telemetry(9000, 1, 0);
        assert(d.requestSpeed == -1 && d.fit3000Deadline == 0);
        d.telemetry(100000, 0, 0);
        assert(d.commands.size() == 1);
        std::cout << "PASS Pause cancels queued movement\n";
    }
    {
        horizontreadmill d;
        resume(d);
        d.row(2.5, 0);
        d.telemetry(67000, 1, 0);
        assert(d.requestSpeed == 2.5 && d.fit3000Deadline == 0);
        d.telemetry(67500, 1, 0);
        assert(d.commands.size() == 2 && d.commands.back().second == 2.5);
        std::cout << "PASS newer row survives timeout\n";
    }
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("revisions", nargs="+", help="Git revisions available locally")
    args = parser.parse_args()
    for rev in args.revisions:
        source = subprocess.check_output(["git", "show", rev + ":" + SOURCE], text=True)
        new = "void horizontreadmill::onTrainingProgramTransition(" in source
        transition = "onTrainingProgramTransition" if new else "beginFit3000ProgramRow"
        with tempfile.TemporaryDirectory(prefix="fit3000-replay-") as directory:
            tmp = Path(directory)
            (tmp / "queue.cpp").write_text(
                method(source, "updateFit3000Targets") + "\n" +
                method(source, "clearFit3000Targets") + "\n", encoding="utf-8"
            )
            (tmp / "transition.cpp").write_text(method(source, transition) + "\n", encoding="utf-8")
            (tmp / "replay.cpp").write_text(HARNESS, encoding="utf-8")
            print("Revision " + rev, flush=True)
            subprocess.run([
                os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra",
                "-DNEW_REV=" + str(int(new)), str(tmp / "replay.cpp"),
                "-o", str(tmp / "replay")
            ], check=True)
            subprocess.run([str(tmp / "replay")], check=True)


if __name__ == "__main__":
    main()
