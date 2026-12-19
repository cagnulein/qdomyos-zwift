#ifndef DOMYOSWRITEQUEUE_H
#define DOMYOSWRITEQUEUE_H

// A display item is a complete, not-yet-started frame. Its second fragment is
// converted to Command before the first fragment is sent and cannot be replaced.
enum class DomyosWriteKind { Command, Display, KeepAlive };

template <typename Queue, typename Request>
void enqueueDomyosWrite(Queue &queue, const Request &request) {
    if (request.kind != DomyosWriteKind::Command) {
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

template <typename Queue, typename Request>
void splitDomyosDisplayWrite(Queue &queue, Request &request) {
    if (request.kind != DomyosWriteKind::Display)
        return;
    Request tail = request;
    tail.data = request.data.mid(20);
    tail.wait_for_response = true;
    tail.kind = DomyosWriteKind::Command;
    queue.prepend(tail);
    request.data = request.data.left(20);
    request.wait_for_response = false;
}

#endif
