#!/bin/sh
# Writes firmware/wallace/secrets.h. Reads SSID, PASSWORD, API_HOST, and API_TOKEN from the
# environment and prompts for missing Wi-Fi values; the password prompt does not echo.
set -eu

output=firmware/wallace/secrets.h
ssid=${SSID:-}
token=${API_TOKEN:-dev-token}
host=${API_HOST:-}

if [ -z "$host" ]; then
  host=$(scripts/lan-ip.sh)
fi

if [ -z "$ssid" ]; then
  printf 'Wi-Fi SSID (2.4 GHz): '
  IFS= read -r ssid
fi
if [ -z "$ssid" ]; then
  echo "The SSID cannot be empty." >&2
  exit 1
fi

# An explicitly empty PASSWORD selects an open network without prompting.
if [ -n "${PASSWORD+set}" ]; then
  password=$PASSWORD
else
  printf 'Wi-Fi password: '
  trap 'stty echo 2>/dev/null || true' EXIT
  trap 'exit 130' INT TERM
  stty -echo 2>/dev/null || true
  IFS= read -r password
  stty echo 2>/dev/null || true
  printf '\n'
fi

c_string() {
  printf '%s' "$1" | sed 's/[\\"]/\\&/g'
}

umask 077
cat > "$output" <<SECRETS
#pragma once

constexpr char WifiSsid[] = "$(c_string "$ssid")";
constexpr char WifiPassword[] = "$(c_string "$password")";
constexpr char ApiBaseUrl[] = "http://$(c_string "$host"):8080";
constexpr char ApiToken[] = "$(c_string "$token")";
SECRETS

echo "Wrote $output"
echo "  Wi-Fi network: $ssid"
echo "  API URL:       http://$host:8080"
