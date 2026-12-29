package org.afferfree.protocol;

import java.io.IOException;
import java.net.SocketTimeoutException;
import java.util.concurrent.TimeUnit;
import java.util.function.LongSupplier;

/** A single request and its complete reply, with one deadline across fragmented reads. */
final class Exchange {
    private Exchange() {}

    static byte[] request(Transport port, byte[] request, int size, int timeoutMs, LongSupplier now)
            throws IOException {
        port.write(request);
        byte[] response = new byte[size];
        if (size == 0) return response;
        byte[] part = new byte[256];
        long until = now.getAsLong() + TimeUnit.MILLISECONDS.toNanos(timeoutMs);
        int done = 0;
        while (done < size) {
            long left = until - now.getAsLong();
            int n = left <= 0 ? 0 : port.read(part, (int) Math.max(1, TimeUnit.NANOSECONDS.toMillis(left)));
            if (n <= 0) throw new SocketTimeoutException("Read " + done + " of " + size + " bytes");
            if (n > part.length || n > size - done) throw new IOException("Oversized controller reply");
            System.arraycopy(part, 0, response, done, n);
            done += n;
        }
        return response;
    }
}
