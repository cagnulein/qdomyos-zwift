package org.afferfree.protocol;

import java.io.Closeable;
import java.io.IOException;

/** One exclusively opened serial stream. Reads can return any fragment, zero on timeout. */
public interface Transport extends Closeable {
    void write(byte[] request) throws IOException;
    int read(byte[] buffer, int timeoutMs) throws IOException;
}
