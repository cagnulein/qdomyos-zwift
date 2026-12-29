package org.cagnulen.qdomyoszwift;

/** Resolving an endpoint reserves its provider even when the client lacks permission. */
enum AfferFreeEndpoint {
    EQUIPMENT, USB, SHARED;

    static AfferFreeEndpoint select(boolean equipment, boolean usb, boolean shared,
            AfferFreeEndpoint previous) {
        if (equipment && usb) return previous == EQUIPMENT ? USB : EQUIPMENT;
        if (equipment) return EQUIPMENT;
        if (usb) return USB;
        return shared ? SHARED : null;
    }
}
