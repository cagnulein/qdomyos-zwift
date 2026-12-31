#ifndef FITSHOWCOMMANDQUEUE_H
#define FITSHOWCOMMANDQUEUE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "fitshowstopcommand.h"

// Write queue of the FitShow treadmill driver. The driver calls tick() on
// every poll and onFrame() for every valid packet from the treadmill.
//
// Ordinary commands keep the existing policy: written on every other tick,
// three writes, then dropped. A startup workout target is written only once;
// its acknowledgement can be observed during the same bounded wait. A command is answered when the treadmill echoes
// its first two bytes, except workout targets require a full matching echo
// after dispatch. With an empty queue every tick polls the status.
//
// Standard Pause is a ladder:
//   53 06 - the original FitShow Pause. Some controllers apply it without an
//           echo and only report the pause in a status frame (Fassi F 9.4 HRC
//           with the Anyrun app: no echo, then 02 51 08 59 03, see #646);
//   53 0A - the Pause of the FitShow 5.6.0 and Merach 5.5.1.0 apps;
//   53 03 - Stop, for controllers that ignore both (Blacklord, #5986).
// Each Pause step is written once and the status is polled on the next five
// ticks: a second write of a Pause the controller already applied silently
// could resume it if the command toggles. The echo of a written step, or a
// paused status (10, or 8 in the short frame) answering a poll sent after the
// write, completes the Pause. The Merach T12 Pause (53 0A) keeps the ordinary
// policy and never becomes Stop. A later Start, Stop or a disconnect removes
// the pending Pause from the queue (cancelPause()).
//
// A treadmill that is already idle may ignore 53 06 and keep answering the
// polls with the short NORMAL frame 02 51 00 51 03 (Tunturi T80, #4524). The
// Pause then ends after the 53 06 step, without 53 0A or Stop, only when the
// last IDLE_STATUS_FRAMES statuses before the write were that short NORMAL
// frame, that run did not follow a countdown (status 2: a T80 started from its
// console sent NORMAL for 3.5 s between two countdowns, #4524), no Start
// was written since then (unless a later status showed it took effect: 2, 3
// or paused), and every status from the second poll after the write was
// short NORMAL again (at least IDLE_STATUS_FRAMES of them). Any other status
// (running, countdown, a full frame) keeps the ladder going.
class FitShowCommandQueue {
  public:
    enum class Action { Wait, Write, PollStatus };

    struct Tick {
        Action action = Action::Wait;
        std::vector<uint8_t> payload; // Write: payload without header/checksum/footer
        std::string info;             // Write: log label
        std::vector<std::string> log; // what the queue decided on this tick
        bool fellBackToStop = false;  // the Pause ladder turned into Stop on this tick
    };

    static constexpr int TICKS_PER_COMMAND = 6; // ordinary: 3 writes, 2 ticks apart; Pause step: 1 write, 5 polls
    static constexpr uint8_t CONTROL = 0x53;
    static constexpr uint8_t STATUS_POLL = 0x51;
    static constexpr uint8_t CONTROL_START = 0x01;
    static constexpr uint8_t CONTROL_TARGET = 0x02;
    // FITSHOW_STATUS_NORMAL, _START and _RUNNING of the driver
    static constexpr uint8_t STATUS_NORMAL = 0x00;
    static constexpr uint8_t STATUS_START = 0x02;
    static constexpr uint8_t STATUS_RUNNING = 0x03;
    static constexpr int IDLE_STATUS_FRAMES = 3;

    void enqueue(const uint8_t *payload, size_t len, const std::string &info, bool workoutTarget = false) {
        Entry e;
        e.payload.assign(payload, payload + len);
        e.info = info;
        e.workoutTarget = workoutTarget;
        m_queue.push_back(e);
    }

    bool cancelWorkoutTarget() {
        bool removed = false;
        for (size_t i = 0; i < m_queue.size();) {
            if (m_queue[i].workoutTarget) {
                if (i == 0) m_retry = 0;
                m_queue.erase(m_queue.begin() + static_cast<std::ptrdiff_t>(i));
                removed = true;
            } else {
                ++i;
            }
        }
        return removed;
    }

    void enqueueStop() {
        Entry e;
        e.payload = {CONTROL, FITSHOW_CONTROL_STOP};
        e.info = "stop tape";
        m_queue.push_front(e);
        m_retry = 0;
    }

    // 53 02 carries speed and incline together, so it cannot be retained as
    // an independent incline-only action after motion is superseded.
    void cancelMotion() {
        for (size_t i = 0; i < m_queue.size();) {
            const auto &p = m_queue[i].payload;
            if (p.size() >= 2 && p[0] == CONTROL &&
                (p[1] == CONTROL_START || p[1] == CONTROL_TARGET ||
                 p[1] == FITSHOW_CONTROL_RESUME_V11)) {
                if (i == 0) m_retry = 0;
                m_queue.erase(m_queue.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }

    // Queue a Pause, replacing a pending one.
    void enqueuePause(bool merachT12, bool fsPauseV11 = false) {
        cancelPause();
        Entry e;
        e.payload = {CONTROL, fitshowStopCommand(true, merachT12, fsPauseV11)};
        e.info = "pause tape";
        e.pause = true;
        e.ladder = !merachT12 && !fsPauseV11;
        e.v11 = fsPauseV11 && !merachT12;
        m_queue.push_back(e);
    }

    void removeControl(uint8_t command) {
        for (size_t i = 0; i < m_queue.size();) {
            if (m_queue[i].payload.size() == 2 && m_queue[i].payload[0] == CONTROL &&
                m_queue[i].payload[1] == command) {
                if (i == 0) m_retry = 0;
                m_queue.erase(m_queue.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }

    // Remove a pending Pause (or its ladder) from the queue. Returns true if one was removed.
    bool cancelPause() {
        bool removed = false;
        for (size_t i = 0; i < m_queue.size();) {
            if (m_queue[i].pause || m_queue[i].pauseFallback) {
                if (i == 0)
                    m_retry = 0;
                m_queue.erase(m_queue.begin() + static_cast<std::ptrdiff_t>(i));
                removed = true;
            } else {
                ++i;
            }
        }
        return removed;
    }

    // The connection was lost: a status read before it says nothing about the treadmill now.
    void forgetStatus() {
        m_shortNormalRun = 0;
        m_startWritten = false;
        m_afterCountdown = false;
    }

    bool pausePending() const {
        for (const Entry &e : m_queue)
            if (e.pause)
                return true;
        return false;
    }

    bool isEmpty() const { return m_queue.empty(); }
    bool hasPendingMotionControl() const {
        for (const Entry &e : m_queue) {
            if (e.payload.size() >= 2 && e.payload[0] == CONTROL &&
                (e.payload[1] == CONTROL_START || e.payload[1] == CONTROL_TARGET ||
                 e.payload[1] == FITSHOW_CONTROL_STOP || e.payload[1] == FITSHOW_CONTROL_PAUSE ||
                 e.payload[1] == FITSHOW_CONTROL_PAUSE_V2 || e.payload[1] == FITSHOW_CONTROL_RESUME_V11))
                return true;
        }
        return false;
    }
    size_t size() const { return m_queue.size(); }
    const std::vector<uint8_t> &headPayload() const { return m_queue.front().payload; }

    bool headDispatched(uint8_t command) const {
        return !m_queue.empty() && m_queue.front().dispatched && m_queue.front().payload.size() >= 2 &&
               m_queue.front().payload[0] == CONTROL && m_queue.front().payload[1] == command;
    }

    bool headDispatchedWorkoutTarget() const {
        return !m_queue.empty() && m_queue.front().workoutTarget && m_queue.front().dispatched;
    }

    bool hasUndispatchedWorkoutTarget() const {
        for (const Entry &entry : m_queue)
            if (entry.workoutTarget && !entry.dispatched)
                return true;
        return false;
    }

    void noteDispatched(const uint8_t *payload, size_t len) {
        if (!m_queue.empty() && m_queue.front().payload.size() == len &&
            std::equal(m_queue.front().payload.begin(), m_queue.front().payload.end(), payload))
            m_queue.front().dispatched = true;
    }

    // A valid frame from the treadmill, without the 02 header, checksum and
    // 03 footer: body[0] is the command, body[1] its parameter.
    // Returns a log line when the frame completed a pending Pause, otherwise "".
    std::string onFrame(const uint8_t *body, size_t len) {
        if (len < 2)
            return std::string();
        const uint8_t cmd = body[0];
        const uint8_t par = body[1];
        const bool shortNormal = cmd == STATUS_POLL && par == STATUS_NORMAL && len == 2;
        if (cmd == STATUS_POLL) {
            m_shortNormalRun = shortNormal ? m_shortNormalRun + 1 : 0;
            // NORMAL right after a countdown is not idle: a T80 started from its
            // console sent NORMAL for 3.5 s between two countdowns (#4524).
            if (par == STATUS_START)
                m_afterCountdown = true;
            else if (par != STATUS_NORMAL)
                m_afterCountdown = false;
            // Only a status that shows the Start took effect clears the flag: a
            // late 04 (stopping) or an error may answer a poll sent before 53 01.
            if (par == STATUS_START || par == STATUS_RUNNING || par == FITSHOW_STATUS_PAUSED ||
                (par == FITSHOW_STATUS_PAUSED_SHORT && len == 2))
                m_startWritten = false;
        }
        if (m_queue.empty())
            return std::string();
        Entry &head = m_queue.front();

        if (cmd == STATUS_POLL) {
            // Only a status read after this Pause was written: count frames from
            // the second poll on, when the first poll after the write has gone
            // out, so a reply already in flight cannot complete the Pause. A
            // status never completes another command. Status 8 is known only
            // from the short frame 02 51 08 59 03.
            if (head.ladder && head.pollsSinceWrite >= 2) {
                if (par == FITSHOW_STATUS_PAUSED || (par == FITSHOW_STATUS_PAUSED_SHORT && len == 2)) {
                    const std::string line =
                        "FitShow Pause confirmed by status " + std::to_string(par) + " (" + head.info + ")";
                    removeHead();
                    return line;
                }
                if (shortNormal)
                    head.idleFrames++;
                else
                    head.otherStatusFrames++;
            }
            return std::string();
        }

        if (head.ladder) {
            // A late echo of a Pause step already written also completes the ladder.
            if (cmd == CONTROL &&
                ((par == FITSHOW_CONTROL_PAUSE && head.wrotePause06) ||
                 (par == FITSHOW_CONTROL_PAUSE_V2 && head.wrotePause0A))) {
                const std::string line = "FitShow Pause acknowledged (" + head.info + ")";
                removeHead();
                return line;
            }
            return std::string();
        }

        // A workout target shares 53 02 with bootstrap and other targets. A
        // short ACK cannot identify it. Never retry: the console target may
        // have changed while the motor was still accelerating. Even a
        // full echo cannot distinguish an older identical target (no sequence id).
        const bool workoutEchoMatches = !head.workoutTarget ||
            (head.dispatched && len == head.payload.size() &&
             std::equal(head.payload.begin(), head.payload.end(), body));
        if (head.payload.size() >= 2 && head.payload[0] == cmd && head.payload[1] == par &&
            workoutEchoMatches &&
            (!(head.v11 || (cmd == CONTROL && par == FITSHOW_CONTROL_RESUME_V11)) || head.dispatched))
            removeHead();
        return std::string();
    }

    Tick tick() {
        Tick t;
        if (!m_queue.empty() && m_retry >= TICKS_PER_COMMAND) {
            Entry &head = m_queue.front();
            const bool idle = head.ladder && head.payload[1] == FITSHOW_CONTROL_PAUSE && head.idleBeforeWrite &&
                              head.idleFrames >= IDLE_STATUS_FRAMES && head.otherStatusFrames == 0;
            if (!idle) {
                if (head.workoutTarget)
                    t.log.push_back("WARNING: startup workout target not acknowledged; delivery is unknown, not retrying (" + head.info + ")");
                else
                    t.log.push_back("WARNING: answer not received for command " + hex(head.payload) + " (" + head.info +
                                    ")");
            }
            if (idle) {
                t.log.push_back("FitShow treadmill idle (short status 0 before and after 53 06); Pause not needed, "
                                "no 53 0A or Stop");
                removeHead();
            } else if (head.ladder && head.payload[1] == FITSHOW_CONTROL_PAUSE) {
                head.payload[1] = FITSHOW_CONTROL_PAUSE_V2;
                head.info = "pause tape (53 0A)";
                m_retry = 0;
                t.log.push_back("FitShow Pause 53 06 not confirmed; trying 53 0A");
            } else if (head.ladder || head.v11) {
                head.payload[1] = FITSHOW_CONTROL_STOP;
                head.info = "stop tape (pause fallback)";
                head.pause = false;
                head.pauseFallback = true; // Start/Stop may supersede this fallback
                head.ladder = false;
                head.v11 = false;
                m_retry = 0;
                t.fellBackToStop = true;
                t.log.push_back("FitShow Pause not confirmed; falling back to Stop");
            } else {
                removeHead();
            }
        }

        if (m_queue.empty()) {
            t.action = Action::PollStatus;
            t.payload = {STATUS_POLL};
            return t;
        }

        Entry &head = m_queue.front();
        m_retry++;
        if (head.ladder) {
            if (m_retry == 1) {
                if (head.payload[1] == FITSHOW_CONTROL_PAUSE) {
                    head.wrotePause06 = true;
                    head.idleBeforeWrite =
                        m_shortNormalRun >= IDLE_STATUS_FRAMES && !m_startWritten && !m_afterCountdown;
                } else {
                    head.wrotePause0A = true;
                }
                head.pollsSinceWrite = 0;
                head.idleFrames = 0;
                head.otherStatusFrames = 0;
                t.action = Action::Write;
                t.payload = head.payload;
                t.info = head.info;
            } else {
                head.pollsSinceWrite++;
                t.action = Action::PollStatus;
                t.payload = {STATUS_POLL};
            }
        } else if ((head.workoutTarget && m_retry == 1) || (!head.workoutTarget && m_retry % 2)) {
            t.action = Action::Write;
            t.payload = head.payload;
            t.info = head.info;
            if (head.payload.size() >= 2 && head.payload[0] == CONTROL && head.payload[1] == CONTROL_START)
                m_startWritten = true; // a NORMAL status read before it no longer means idle
        }
        return t;
    }

    static std::string hex(const std::vector<uint8_t> &bytes) {
        static const char digits[] = "0123456789abcdef";
        std::string s;
        for (size_t i = 0; i < bytes.size(); ++i) {
            if (i)
                s += ' ';
            s += digits[bytes[i] >> 4];
            s += digits[bytes[i] & 0x0f];
        }
        return s;
    }

  private:
    struct Entry {
        std::vector<uint8_t> payload;
        std::string info;
        bool workoutTarget = false;
        bool pause = false;  // removed by cancelPause()
        bool pauseFallback = false;
        bool ladder = false; // standard Pause: status completes it, 53 0A and Stop on timeout
        bool v11 = false;    // ordinary three writes, then Stop if unconfirmed
        bool dispatched = false; // actual transport write, not enqueue or tick
        int pollsSinceWrite = 0; // ladder: status polls since the latest Pause write
        bool wrotePause06 = false;
        bool wrotePause0A = false;
        bool idleBeforeWrite = false; // ladder: short NORMAL run before 53 06, no Start since
        int idleFrames = 0;           // ladder: short NORMAL frames counted in the current step
        int otherStatusFrames = 0;    // ladder: any other status frames counted in the current step
    };

    void removeHead() {
        if (!m_queue.empty())
            m_queue.pop_front();
        m_retry = 0;
    }

    std::deque<Entry> m_queue;
    int m_retry = 0;
    int m_shortNormalRun = 0;             // 02 51 00 51 03 frames in a row, up to the latest status frame
    bool m_startWritten = false;          // 53 01 written, no status since that shows it took effect
    bool m_afterCountdown = false;        // status 2 (countdown), then only NORMAL
};

#endif // FITSHOWCOMMANDQUEUE_H
