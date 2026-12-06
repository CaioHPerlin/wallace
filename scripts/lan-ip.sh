#!/bin/sh
# Prints this computer's LAN IPv4 address, the one the ESP32 must use to reach the API.
case "$(uname -s)" in
  Darwin)
    for interface in en0 en1 en2; do
      ipconfig getifaddr "$interface" 2>/dev/null && exit 0
    done
    ;;
  *)
    ip -4 route get 1.1.1.1 2>/dev/null | sed -n 's/.* src \([0-9.]*\).*/\1/p' | grep . && exit 0
    ;;
esac
echo "Could not detect the LAN IP address. Set API_HOST=<address>." >&2
exit 1
