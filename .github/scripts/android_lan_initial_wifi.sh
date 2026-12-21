#!/usr/bin/env bash
# Initial emulator infrastructure only. Never use this after QZ starts.
initial_peer_routes() {
  local phase="$1"
  wait_peer_route "$CLIENT" "$SERVER_IP" "$CLIENT_IP" "$phase" || return 1
  wait_peer_route "$SERVER" "$CLIENT_IP" "$SERVER_IP" "$phase" || return 1
}
initial_wifi_preflight() {
  local serial
  if initial_peer_routes initial; then return 0; fi
  echo "INFRASTRUCTURE: initial peer route unavailable; one Wi-Fi recovery"
  for serial in "$SERVER" "$CLIENT"; do
    timeout 10 adb -s "$serial" shell ip addr > "$WORK/$serial-before-recovery-addresses.txt" 2>&1 || true
    timeout 10 adb -s "$serial" shell ip route show table all > "$WORK/$serial-before-recovery-routes.txt" 2>&1 || true
    timeout 10 adb -s "$serial" shell svc wifi disable || return 1
  done
  sleep 5
  for serial in "$SERVER" "$CLIENT"; do
    timeout 10 adb -s "$serial" shell svc wifi enable || return 1
  done
  SERVER_IP=$(wait_wifi "$SERVER") || return 1
  CLIENT_IP=$(wait_wifi "$CLIENT") || return 1
  if [[ "$SERVER_IP" == "$CLIENT_IP" ]]; then
    echo "INFRASTRUCTURE_PREFLIGHT_FAIL: shared Wi-Fi requires distinct addresses"
    return 1
  fi
  initial_peer_routes initial-wifi-recovery || return 1
}
