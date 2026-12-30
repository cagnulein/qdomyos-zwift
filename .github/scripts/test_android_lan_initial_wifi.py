#!/usr/bin/env python3
"""Exercise the actual shell recovery with simulated Android commands."""
import pathlib
import subprocess
import tempfile
import unittest

HELPER = pathlib.Path(__file__).with_name("android_lan_initial_wifi.sh")

class InitialWifiTest(unittest.TestCase):
    def run_case(self, mode):
        with tempfile.TemporaryDirectory() as work:
            script = r'''
set -euo pipefail
source "$1"
MODE="$2"
WORK="$3"
SERVER=server CLIENT=client SERVER_IP=oldserver CLIENT_IP=oldclient
calls=0
wait_peer_route() {
  echo "route $*" >> "$WORK/events"
  calls=$((calls+1))
  case "$MODE" in
    healthy) return 0 ;;
    persistent) return 1 ;;
    *) (( calls > 1 )) ;;
  esac
}
timeout() {
  echo "command $*" >> "$WORK/events"
  [[ "$MODE" != commandfail ]]
}
sleep() { :; }
wait_wifi() {
  [[ "$MODE" != noip ]] || return 1
  if [[ "$MODE" == duplicate ]]; then echo same; else echo "new$1"; fi
}
initial_wifi_preflight
echo "after $SERVER_IP $CLIENT_IP" >> "$WORK/events"
'''
            result = subprocess.run(["bash", "-c", script, "_", str(HELPER), mode, work], capture_output=True, text=True)
            events = pathlib.Path(work, "events").read_text()
            return result.returncode, events

    def test_healthy_does_not_reset_wifi(self):
        rc, events = self.run_case("healthy")
        self.assertEqual(rc, 0)
        self.assertNotIn("command", events)

    def test_recovery_rechecks_both_routes_with_new_addresses(self):
        rc, events = self.run_case("recover")
        self.assertEqual(rc, 0)
        self.assertIn("route client newserver newclient initial-wifi-recovery", events)
        self.assertIn("route server newclient newserver initial-wifi-recovery", events)
        self.assertEqual(events.count("shell svc wifi disable"), 2)
        self.assertEqual(events.count("shell svc wifi enable"), 2)

    def test_persistent_failure_is_fatal_without_second_reset(self):
        rc, events = self.run_case("persistent")
        self.assertNotEqual(rc, 0)
        self.assertNotIn("after ", events)
        self.assertEqual(events.count("shell svc wifi disable"), 2)

    def test_invalid_recovery_is_fatal(self):
        for mode in ("noip", "duplicate", "commandfail"):
            with self.subTest(mode=mode):
                rc, events = self.run_case(mode)
                self.assertNotEqual(rc, 0)
                self.assertNotIn("initial-wifi-recovery", events)
                self.assertNotIn("after ", events)

if __name__ == "__main__":
    unittest.main()
