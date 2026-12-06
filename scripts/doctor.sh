#!/bin/sh
# Checks the tools, local configuration, serial port, and API that the demo needs.
# Expects API_URL and PORT from the Makefile.
api_url=${API_URL:-http://localhost:8080}
problems=0

ok() { printf '  ok    %s\n' "$1"; }
warn() { printf '  warn  %s\n' "$1"; }
fail() { printf '  FAIL  %s\n' "$1"; problems=$((problems + 1)); }

echo "Tools"
for tool in git docker make curl pio; do
  if command -v "$tool" >/dev/null 2>&1; then ok "$tool"; else fail "$tool is missing"; fi
done
for tool in go npm; do
  if command -v "$tool" >/dev/null 2>&1; then ok "$tool"; else warn "$tool is missing (needed only for make test and make lint)"; fi
done
if docker compose version >/dev/null 2>&1; then ok "docker compose"; else fail "docker compose is missing"; fi
if docker info >/dev/null 2>&1; then ok "Docker daemon"; else fail "Docker daemon is not reachable (is it running? is your user in the docker group?)"; fi

echo "Configuration"
if [ -f .env ]; then ok ".env"; else warn ".env is missing; Compose uses the defaults (API_TOKEN=dev-token)"; fi
secrets=firmware/wallace/secrets.h
lan_ip=$(scripts/lan-ip.sh 2>/dev/null)
if [ ! -f "$secrets" ]; then
  fail "$secrets is missing; run make wifi"
elif [ -n "$lan_ip" ] && ! grep -q "http://$lan_ip:8080" "$secrets"; then
  warn "$secrets points to $(sed -n 's/.*ApiBaseUrl\[\] = "\(.*\)";/\1/p' "$secrets"), but this computer is at $lan_ip; run make wifi"
else
  ok "$secrets"
fi

echo "ESP32 serial port"
if [ -n "${PORT:-}" ]; then
  ports=$PORT
else
  ports=$(ls /dev/ttyUSB* /dev/ttyACM* /dev/cu.usbserial* /dev/cu.SLAB_USBtoUART* /dev/cu.wchusbserial* 2>/dev/null)
fi
if [ -z "$ports" ]; then
  fail "no serial port found; check the USB cable"
fi
for port in $ports; do
  if [ -r "$port" ] && [ -w "$port" ]; then
    ok "$port"
  else
    fail "$port is not accessible; add your user to group $(stat -c %G "$port" 2>/dev/null || echo dialout) and log in again"
  fi
done

echo "API"
if curl -fsS --max-time 3 "$api_url/api/health/ready" >/dev/null 2>&1; then
  ok "$api_url/api/health/ready"
else
  fail "$api_url/api/health/ready does not respond; run make up"
fi

if [ "$problems" -gt 0 ]; then
  echo "$problems problem(s) found."
  exit 1
fi
echo "All checks passed."
