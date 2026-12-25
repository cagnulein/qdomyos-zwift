#!/usr/bin/env python3
import unittest
from android_lan_beacon_loss import has_beacon_outage

MARKER = "QZ_LAN_PHASE initial"
BEACON = "wpa_supplicant: wlan0: CTRL-EVENT-BEACON-LOSS"
DISCONNECT = "wpa_supplicant: wlan0: CTRL-EVENT-DISCONNECTED reason=4 locally_generated=1"
DESTROY = "Netd : Destroyed 32 sockets on 10.0.2.16 in 535us"


class BeaconOutageTest(unittest.TestCase):
    def test_confirmed_outage(self):
        self.assertTrue(has_beacon_outage([MARKER, BEACON, DISCONNECT, DESTROY], MARKER))

    def test_old_outage_does_not_authorize_retry(self):
        self.assertFalse(has_beacon_outage([BEACON, DISCONNECT, DESTROY, MARKER], MARKER))

    def test_beacon_warning_without_socket_destruction(self):
        self.assertFalse(has_beacon_outage([MARKER, BEACON, DISCONNECT], MARKER))

    def test_unrelated_socket_destruction(self):
        self.assertFalse(has_beacon_outage([MARKER, DESTROY], MARKER))

    def test_intentional_disconnect(self):
        intentional = DISCONNECT.replace("reason=4", "reason=3")
        self.assertFalse(has_beacon_outage([MARKER, BEACON, intentional, DESTROY], MARKER))

    def test_missing_marker(self):
        self.assertFalse(has_beacon_outage([BEACON, DISCONNECT, DESTROY], MARKER))

    def test_evidence_must_be_in_order(self):
        self.assertFalse(has_beacon_outage([MARKER, DESTROY, DISCONNECT, BEACON], MARKER))


if __name__ == "__main__":
    unittest.main()
