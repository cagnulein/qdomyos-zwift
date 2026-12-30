#ifndef DOMYOSWRITEQUEUE_H
#define DOMYOSWRITEQUEUE_H

// A display item is a complete, not-yet-started frame. Its second fragment is
// converted to Command before the first fragment is sent and cannot be replaced.
enum class DomyosWriteKind { Command, Display, DistanceDisplay, SplitCommand };

inline bool isDomyosDisplayWrite(DomyosWriteKind kind) {
    return kind == DomyosWriteKind::Display || kind == DomyosWriteKind::DistanceDisplay;
}

template <typename Queue, typename Request>
void enqueueDomyosWrite(Queue &queue, const Request &request) {
    if (isDomyosDisplayWrite(request.kind)) {
        auto it = queue.begin();
        while (it != queue.end()) {
            if (it->kind == request.kind)
                it = queue.erase(it);
            else
                ++it;
        }
    }
    queue.enqueue(request);
}

// BLE completion and treadmill response are independent events. Never advance
// on a timeout while Qt still owns the preceding write.
class DomyosWriteGate {
public:
    void begin(bool responseRequired) {
        transportPending = true;
        waitResponse = responseRequired;
        responseReceived = false;
    }
    void reset() { transportPending = waitResponse = responseReceived = false; }
    bool response() {
        responseReceived = true;
        return !transportPending && waitResponse;
    }
    bool acknowledged() {
        transportPending = false;
        return !waitResponse || responseReceived;
    }
    bool timeoutMayAdvance() const { return !transportPending; }
    bool isTransportPending() const { return transportPending; }
private:
    bool transportPending = false;
    bool waitResponse = false;
    bool responseReceived = false;
};

// Cursor for the bike's grouped startup sequence. A timeout retries the
// complete group; cancellation never drops a partly submitted group's tail.
class DomyosInitProgress {
public:
    void reset() { groupIndex = fragmentIndex = 0; cancelled = false; }
    void cancel() { cancelled = true; }
    int group() const { return groupIndex; }
    int fragment() const { return fragmentIndex; }
    bool shouldAbort() const { return cancelled && fragmentIndex == 0; }
    bool done(int groupCount) const { return groupIndex >= groupCount; }
    void finishFragment(bool success, int groupSize) {
        if (success) {
            if (++fragmentIndex >= groupSize) {
                fragmentIndex = 0;
                ++groupIndex;
            }
        } else {
            fragmentIndex = 0;
        }
    }
private:
    int groupIndex = 0;
    int fragmentIndex = 0;
    bool cancelled = false;
};

template <typename Queue, typename Request>
void splitDomyosDisplayWrite(Queue &queue, Request &request) {
    if (!isDomyosDisplayWrite(request.kind) && request.kind != DomyosWriteKind::SplitCommand)
        return;
    Request tail = request;
    tail.data = request.data.mid(20);
    tail.wait_for_response = isDomyosDisplayWrite(request.kind) || request.wait_for_response;
    tail.kind = DomyosWriteKind::Command;
    queue.prepend(tail);
    request.data = request.data.left(20);
    request.wait_for_response = false;
}

#endif
