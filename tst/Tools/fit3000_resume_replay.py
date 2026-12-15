#!/usr/bin/env python3
"""Replay the FIT3000 Resume trace from 2026-12-11 against production queue code.

Run from a full repository checkout:
    python3 tst/Tools/fit3000_resume_replay.py 556a5c1 d8dd175

This is a diagnostic characterization harness, not a Qt/BLE integration test.
It extracts the actual queue methods from each git revision and compiles them
with a deterministic clock and transport/telemetry stubs. The replay compares
the historical timeout with the one-shot retry, including when telemetry
confirms the incline after the retry. No actual treadmill is controlled.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

SOURCE = "src/devices/horizontreadmill/horizontreadmill.cpp"


def method(source, name, return_type="void"):
    marker = return_type + " horizontreadmill::" + name + "("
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
#include <optional>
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
    enum WORKOUT_EVENT_STATE { STARTED, PAUSED, RESUMED, STOPPED };
    void onTrainingProgramTransition() {} // base power-follow reset is outside this replay
    void workoutEventStateChanged(WORKOUT_EVENT_STATE) {}
};
struct horizontreadmill : treadmill {
    double requestSpeed = -1, requestInclination = -100;
    double fit3000ExpectedSpeed = -1, fit3000ExpectedIncline = -100;
    int requestStart = -1, requestStop = -1;
    bool paused = false, autoResistanceEnable = true, initDone = true;
    bool fit3000PhysicalStop = false, fit3000NewProgramRowPending = false;
    bool fit3000 = true, bgymDd05 = false;
    bool bgymDd05ProgramRowPending = false, bgymDd05SequenceActive = false;
    struct Dd05SpeedConfirmation {
        double plateauSpeed = -1;
        qint64 plateauSince = 0;
        qint64 targetSince = 0;
        bool retryAvailable = true;
    };
    std::optional<Dd05SpeedConfirmation> dd05SpeedConfirmation;
    bool fit3000DeceleratingBeforeIncline = false;
    static constexpr qint64 fit3000CommandSpacingMs = 10000;
    struct Fit3000ResumeStart {
        bool acknowledged = false;
        qint64 movingSince = 0;
    };
    std::optional<Fit3000ResumeStart> fit3000ResumeStart;
    struct Fit3000ResumeIncline {
        double command;
        double initialSpeed;
        double initialIncline;
        qint64 baselineReportedSince = 0;
        qint64 targetReportedSince = 0;
        bool retryAvailable = true;
        bool reuseFtmsControl = false;
        bool awaitingInclineResponse = false;
    };
    bool fit3000RestoringResumeIncline = false;
    std::optional<Fit3000ResumeIncline> fit3000ResumeInclineRetry;
    qint64 fit3000Deadline = 0, fit3000NotBefore = 0;
    qint64 fit3000LastSpeedTelemetry = 0, fit3000LastInclineTelemetry = 0;
    double minInclination = -6, maxInclination = 48;
    QLowEnergyService service, *gattFTMSService = &service, *gattCustomService = nullptr;
    Characteristic gattWriteCharControlPointId;
    Metric rawSpeed, rawInclination;
    std::vector<std::pair<char, double>> commands;
    std::vector<bool> reusedControl;
    std::vector<std::string> messages;
    bool isPaused() { return paused; }
    bool connected() { return true; }
    bool isFit3000() { return fit3000; }
    bool isBgymDd05() { return bgymDd05; }
    double treadmillInclinationOverride(double d) { return d; }
    double treadmillInclinationOverrideReverse(double d, double) { return d; }
    void forceIncline(double v, bool reuseFtmsControl = false) {
        commands.push_back({'I', v});
        reusedControl.push_back(reuseFtmsControl);
    }
    void forceSpeed(double v) { commands.push_back({'S', v}); }
    void debug(const std::string &v) { messages.push_back(v); }
    void updateFit3000Targets();
    void clearFit3000Targets();
    void recordFit3000SpeedTelemetry(double speed, qint64 sampleTime);
    bool shouldSequenceFtmsTargets();
    void beginFit3000ProgramRow();
    void onTrainingProgramTransition();
    void workoutEventStateChanged(WORKOUT_EVENT_STATE state);
    void telemetry(qint64 t, double s, double i) {
        QDateTime::time = t;
        rawSpeed.v = s;
        rawInclination.v = i;
        fit3000LastInclineTelemetry = t;
#if HAS_RESUME_START_GATE
        recordFit3000SpeedTelemetry(s, t);
#else
        fit3000LastSpeedTelemetry = t;
#endif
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

static void resume(horizontreadmill &d, bool restoringWorkout = true, bool waitForMotion = false) {
    d.telemetry(1000, 4, 6);
    d.paused = true;
    d.telemetry(2000, 0, 0);
    d.paused = false;
    d.requestStart = 1;
#if HAS_RESUME_RETRY
    d.workoutEventStateChanged(restoringWorkout ? treadmill::RESUMED : treadmill::STARTED);
#else
    (void)restoringWorkout;
#endif
    d.row(4, 6);
    d.telemetry(3000, 0, 0);
    assert(d.commands.empty());

    // Seed the fields set by the production FIT3000 Start handler.
    d.requestStart = -1;
    d.fit3000PhysicalStop = false;
    d.fit3000LastSpeedTelemetry = d.fit3000LastInclineTelemetry = 0;
    d.fit3000NotBefore = 5000;
    d.fit3000Deadline = 18000;
    d.fit3000ExpectedSpeed = -1;
    d.fit3000ExpectedIncline = -100;
    d.fit3000DeceleratingBeforeIncline = false;
    if (waitForMotion)
        d.fit3000ResumeStart.emplace();
    d.telemetry(4000, 0, 0);
    d.telemetry(6000, 0, 0);
    assert(d.commands.empty());
    d.telemetry(7000, 1, 0);
    if (waitForMotion) {
        assert(d.commands.empty());
        return;
    }
    assert(d.commands.size() == 1 && d.commands[0].first == 'I' && d.commands[0].second == 6);
}

int main() {
    constexpr size_t inclineWrites = HAS_RESUME_RETRY ? 2 : 1;
    const std::pair<char, double> restoreIncline{'I', 6.0};
#if HAS_DD05_SEQUENCE
    {
        horizontreadmill d;
        d.fit3000 = false;
        d.bgymDd05 = true;
        d.telemetry(1000, 2, 2);
        d.row(3.5, 8);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(1000, 2, 2);
        assert((d.commands == std::vector<std::pair<char, double>>{{'I', 8}}));
        d.telemetry(10999, 2, 8);
        assert(d.commands.size() == 1);
        d.telemetry(11000, 2, 8);
        assert((d.commands == std::vector<std::pair<char, double>>{{'I', 8}, {'S', 3.5}}));
        for (int t = 12000; t <= 21000; t += 1000)
            d.telemetry(t, 3.5, 8);
        assert(!d.shouldSequenceFtmsTargets());

        d.row(2, 3);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(22000, 3.5, 8);
        assert((d.commands.size() == 3 && d.commands.back() == std::make_pair('I', 3.0)));
        d.telemetry(32000, 3.5, 3);
        assert((d.commands.size() == 4 && d.commands.back() == std::make_pair('S', 2.0)));
        std::cout << "PASS DD05 observed ascent and descent rows: incline first, then speed after 10s\n";
    }
    {
        horizontreadmill d;
        d.fit3000 = false;
        d.bgymDd05 = true;
        d.telemetry(1000, 3.5, 2);
        d.row(2, 8);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(1000, 3.5, 2);
        assert((d.commands == std::vector<std::pair<char, double>>{{'S', 2}}));
        for (int t = 2000; t <= 11000; t += 1000)
            d.telemetry(t, 2, 2);
        assert((d.commands == std::vector<std::pair<char, double>>{{'S', 2}, {'I', 8}}));
        d.telemetry(21000, 3.5, 8);
        assert((d.commands.size() == 3 && d.commands.back() == std::make_pair('S', 2.0)));
        d.requestStop = 1;
        d.telemetry(22000, 2, 8);
        assert(d.commands.size() == 3 && !d.shouldSequenceFtmsTargets());
        std::cout << "PASS DD05 slows before a climb, restores a reverted speed and cancels on Stop\n";
    }
#endif

#if HAS_DD05_SPEED_RETRY
    // Walking trace: ACK 3.5, telemetry plateaus at 3.0.
    // No-load trace: ACK 2.5, one target sample, then back to 3.5.
    for (bool slowdown : {false, true}) {
        horizontreadmill d;
        d.fit3000 = false;
        d.bgymDd05 = true;
        const double initial = slowdown ? 3.5 : 3.0;
        const double target = slowdown ? 2.5 : 3.5;
        d.telemetry(1000, initial, 2);
        d.row(target, 8);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(1000, initial, 2);
        const int sent = slowdown ? 1000 : 11000;
        if (!slowdown)
            d.telemetry(sent, initial, 8);
        const double grade = slowdown ? 2 : 8;
        const size_t count = d.commands.size();
        assert(d.commands.back() == std::make_pair('S', target));
        if (slowdown)
            d.telemetry(sent + 500, target, grade);
        for (int t = sent + 1000; t < sent + 10000; t += 1000)
            d.telemetry(t, initial, grade);
        assert(d.commands.size() == count);
        d.telemetry(sent + 10000, initial, grade);
        assert(d.commands.size() == count + 1 && d.commands.back() == std::make_pair('S', target));
        // A transient target after the retry is not enough to release incline.
        d.telemetry(sent + 11000, target, grade);
        for (int t = sent + 12000; t <= sent + 24000; t += 1000)
            d.telemetry(t, initial, grade);
        assert(d.commands.size() == count + 1);
        for (int t = sent + 25000; t <= sent + 28000; t += 1000)
            d.telemetry(t, target, grade);
        if (slowdown)
            assert(d.commands.size() == count + 2 && d.commands.back() == std::make_pair('I', 8.0));
        else
            assert(d.commands.size() == count + 1 && !d.shouldSequenceFtmsTargets());
    }
    // Never replay an old target after Stop, Pause, loss of FTMS, console
    // stop, a new program row, or an explicit different speed request.
    for (int cancel = 0; cancel < 6; ++cancel) {
        horizontreadmill d;
        d.fit3000 = false;
        d.bgymDd05 = true;
        d.telemetry(1000, 3.5, 8);
        d.row(2.5, 12);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(1000, 3.5, 8);
        for (int t = 2000; t < 11000; t += 1000)
            d.telemetry(t, 3.5, 8);
        if (cancel == 0) d.requestStop = 1;
        if (cancel == 1) d.paused = true;
        if (cancel == 2) d.initDone = false;
        if (cancel == 3) d.fit3000PhysicalStop = true;
        if (cancel == 4) d.row(2, 10);
        if (cancel == 5) d.requestSpeed = 2;
        d.telemetry(11000, 3.5, 8);
        assert(d.commands.size() == 1);
    }
    // A gap in measured speed is not evidence of a stable plateau.
    {
        horizontreadmill d;
        d.fit3000 = false;
        d.bgymDd05 = true;
        d.telemetry(1000, 3.5, 8);
        d.row(2.5, 12);
        assert(d.shouldSequenceFtmsTargets());
        d.telemetry(1000, 3.5, 8);
        d.telemetry(2000, 3.5, 8);
        d.telemetry(11000, 3.5, 8);
        assert(d.commands.size() == 1);
        // Even after the one permitted retry, a failed slowdown must never climb.
        for (int t = 12000; t <= 61000; t += 1000)
            d.telemetry(t, 3.5, 8);
        assert(d.commands.size() == 2 && d.commands.back() == std::make_pair('S', 2.5));
        assert(!d.shouldSequenceFtmsTargets());
    }
    std::cout << "PASS DD05 recorded speed mismatch/reversion, one-shot retry, stable confirmation and cancellation\n";
#endif
#if HAS_RESUME_START_GATE
    {
        horizontreadmill d;
        resume(d, true, true);
        d.telemetry(7500, 1, 0);
        assert(d.commands.empty());
        d.fit3000ResumeStart->acknowledged = true;
        d.telemetry(8000, 1, 0);
        d.telemetry(8150, 0, 0);
        assert(d.commands.empty());
        d.telemetry(9200, 1, 0);
        d.telemetry(9200, 1, 0);
        assert(d.commands.empty());
        d.telemetry(9700, 1, 0);
        assert(d.commands.size() == 1 && d.commands.back() == restoreIncline);
        assert(!d.fit3000ResumeStart);
#if HAS_RESUME_CONTROL_REUSE
        assert(d.reusedControl == std::vector<bool>{true});
        d.telemetry(20000, 1, 0);
        assert(d.commands.size() == 1);
        d.fit3000ResumeInclineRetry->awaitingInclineResponse = false;
        d.telemetry(20500, 1, 0);
        assert((d.reusedControl == std::vector<bool>{true, true}));
        d.telemetry(30500, 1, 6);
        assert(d.commands.size() == 2);
        d.fit3000ResumeInclineRetry->awaitingInclineResponse = false;
        d.telemetry(31000, 1, 6);
        d.telemetry(32000, 1, 6);
        assert(d.commands.size() == 3 && d.commands.back().first == 'S' && d.commands.back().second == 4);
        std::cout << "PASS Resume inclines reuse control and wait for each FTMS response\n";
#endif
        std::cout << "PASS Resume waits for ACK and two positive samples after the zero glitch\n";
    }
    {
        horizontreadmill d;
        resume(d, true, true);
        d.telemetry(18000, 1, 0);
        assert(d.commands.empty() && d.requestSpeed == -1 && !d.fit3000ResumeStart);
        std::cout << "PASS missing Resume acknowledgment times out without sending movement\n";
    }
#endif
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
        assert(d.commands.size() == inclineWrites && d.commands.back() == restoreIncline);
        assert(d.requestSpeed == 5.5);
        d.telemetry(67000, 1, 0);
        assert(d.requestSpeed == -1 && d.commands.size() == inclineWrites && d.fit3000Deadline == 0);
        assert(d.messages.back().find("dropping queued movement") != std::string::npos);
        d.row(2.5, 0);
        d.telemetry(111000, 1, 0);
        assert(d.commands.size() == inclineWrites + 1 && d.commands.back().first == 'S' && d.commands.back().second == 2.5);
        std::cout << "PASS unconfirmed incline: expected write count, no speed until next row\n";
    }
#if HAS_RESUME_RETRY
    {
        horizontreadmill d;
        resume(d);
        d.telemetry(16999, 1, 0);
        assert(d.commands.size() == 1);
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 2 && d.commands.back() == restoreIncline);
        d.telemetry(18000, 1, 6);
        d.telemetry(26999, 1, 6);
        assert(d.commands.size() == 2);
        d.telemetry(27000, 1, 6);
        assert(d.commands.size() == 3 && d.commands.back().first == 'S' && d.commands.back().second == 4);
        std::cout << "PASS retry restores speed only after measured incline and another 10s\n";
    }
    {
        horizontreadmill d;
        resume(d, false);
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 1);
        std::cout << "PASS ordinary Start never retries\n";
    }
    {
        horizontreadmill d;
        resume(d);
        d.telemetry(9000, 1, 1);
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 1);
        std::cout << "PASS retry waits for incline to settle after measured movement\n";
    }
#if HAS_STABLE_RESUME_INCLINE
    {
        horizontreadmill d;
        resume(d);
        d.telemetry(7500, 1, 6);
        d.telemetry(8050, 1, 0);
        d.telemetry(16999, 1, 0);
        assert(d.commands.size() == 1);
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 2 && d.commands.back() == restoreIncline);

        d.telemetry(27000, 1, 6);
        d.telemetry(27550, 1, 0);
        d.telemetry(28500, 1, 0);
        assert(d.commands.size() == 2);
        d.telemetry(29000, 1, 6);
        d.telemetry(29500, 1, 6);
        assert(d.commands.size() == 2);
        d.telemetry(30000, 1, 6);
        assert(d.commands.size() == 3 && d.commands.back().first == 'S' && d.commands.back().second == 4);
        std::cout << "PASS FIT3000 transient 6% then 0% still retries, stable 6% required for speed\n";
    }
#endif
    for (bool stop : {true, false}) {
        horizontreadmill d;
        resume(d);
        if (stop)
            d.requestStop = 1;
        else
            d.initDone = false;
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 1 && d.fit3000Deadline == 0);
        assert(!d.fit3000ResumeInclineRetry);
    }
    std::cout << "PASS Stop and unavailable FTMS cancel the retry\n";
#endif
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
        d.telemetry(17000, 1, 0);
        assert(d.commands.size() == 1);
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
        dd05_speed_retry = "BGYM-DD05: retrying unconfirmed speed once" in source
        dd05_sequence = "bool horizontreadmill::shouldSequenceFtmsTargets(" in source
        if dd05_sequence:
            # Keep one harness for the old FIT3000 builds and the shared sequence.
            for shared, historical in (
                ("updateFtmsTargetSequence", "updateFit3000Targets"),
                ("clearFtmsTargetSequence", "clearFit3000Targets"),
                ("recordSequencedFtmsSpeedTelemetry", "recordFit3000SpeedTelemetry"),
            ):
                source = source.replace(shared, historical)
        new = "void horizontreadmill::onTrainingProgramTransition(" in source
        retry = "fit3000ResumeInclineRetry" in source
        stable_resume_incline = "targetReportedSince" in source
        resume_start_gate = "void horizontreadmill::recordFit3000SpeedTelemetry(" in source
        resume_control_reuse = "bool horizontreadmill::" in source and "resume.awaitingInclineResponse" in source
        transition = "onTrainingProgramTransition" if new else "beginFit3000ProgramRow"
        with tempfile.TemporaryDirectory(prefix="fit3000-replay-") as directory:
            tmp = Path(directory)
            (tmp / "queue.cpp").write_text(
                method(source, "updateFit3000Targets") + "\n" +
                method(source, "clearFit3000Targets") + "\n", encoding="utf-8"
            )
            transitions = [method(source, transition)]
            if retry:
                transitions.append(method(source, "workoutEventStateChanged"))
            if resume_start_gate:
                transitions.append(method(source, "recordFit3000SpeedTelemetry"))
            if dd05_sequence:
                transitions.append(method(source, "shouldSequenceFtmsTargets", "bool"))
            (tmp / "transition.cpp").write_text("\n".join(transitions) + "\n", encoding="utf-8")
            (tmp / "replay.cpp").write_text(HARNESS, encoding="utf-8")
            print("Revision " + rev, flush=True)
            subprocess.run([
                os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra",
                "-DNEW_REV=" + str(int(new)), "-DHAS_RESUME_RETRY=" + str(int(retry)),
                "-DHAS_STABLE_RESUME_INCLINE=" + str(int(stable_resume_incline)),
                "-DHAS_RESUME_START_GATE=" + str(int(resume_start_gate)),
                "-DHAS_RESUME_CONTROL_REUSE=" + str(int(resume_control_reuse)),
                "-DHAS_DD05_SEQUENCE=" + str(int(dd05_sequence)),
                "-DHAS_DD05_SPEED_RETRY=" + str(int(dd05_speed_retry)), str(tmp / "replay.cpp"),
                "-o", str(tmp / "replay")
            ], check=True)
            subprocess.run([str(tmp / "replay")], check=True)


if __name__ == "__main__":
    main()
