#!/usr/bin/env bash
# Web Server Health & UI Validation Script for cpa-remote.
# Usage: scripts/web_health.sh [host_or_ip] [--ap]

set -euo pipefail

AP_MODE=0
HOST_ARG=""

for arg in "$@"; do
  case "$arg" in
    --ap)
      AP_MODE=1
      ;;
    -h|--help)
      echo "Usage: $0 [host_or_ip] [--ap]"
      exit 0
      ;;
    *)
      if [ -z "$HOST_ARG" ]; then
        HOST_ARG="$arg"
      else
        echo "Error: unexpected argument: $arg" >&2
        exit 2
      fi
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

ENV_DEVICE_IP=""
ENV_FILE="$REPO_ROOT/.env"
if [ -f "$ENV_FILE" ]; then
  ENV_DEVICE_IP="$(grep '^CPA_DEVICE_IP=' "$ENV_FILE" | head -n 1 | cut -d '=' -f2- | tr -d '"' | tr -d "'" | tr -d '\r' || true)"
fi

if [ -n "$HOST_ARG" ]; then
  TARGET="$HOST_ARG"
elif [ "$AP_MODE" -eq 1 ]; then
  TARGET="192.168.4.1"
elif [ -n "${CPA_DEVICE_IP:-}" ]; then
  TARGET="$CPA_DEVICE_IP"
elif [ -n "$ENV_DEVICE_IP" ]; then
  TARGET="$ENV_DEVICE_IP"
else
  TARGET="cpa-remote.local"
fi

# Strip optional scheme and trailing slash for uniform http:// URL construction.
TARGET="${TARGET#http://}"
TARGET="${TARGET#https://}"
TARGET="${TARGET%/}"

if [ "$TARGET" = "192.168.4.1" ]; then
  AP_MODE=1
fi

if [ "$AP_MODE" -eq 1 ]; then
  MODE_LABEL="AP"
  ENDPOINTS=("/" "/update")
else
  MODE_LABEL="STA"
  ENDPOINTS=("/" "/remote" "/integrations" "/wifi" "/config" "/config/files" "/update" "/api/status" "/api/devices")
fi

echo "Testing cpa-remote ($MODE_LABEL mode) at http://$TARGET"
echo ""

FAILS=0
for ENDPOINT in "${ENDPOINTS[@]}"; do
  printf "GET %s ... " "$ENDPOINT"
  HTTP_CODE="$(curl -sS -o /dev/null -w "%{http_code}" -m 5 "http://${TARGET}${ENDPOINT}" 2>/dev/null || echo "000")"
  if [ "$HTTP_CODE" = "200" ]; then
    echo "OK (200)"
  else
    echo "FAILED (HTTP $HTTP_CODE)"
    FAILS=$((FAILS + 1))
  fi
done

echo ""
if [ "$FAILS" -eq 0 ]; then
  echo "SUCCESS: All ${#ENDPOINTS[@]} web endpoints responded with HTTP 200."
  exit 0
else
  echo "FAILED: $FAILS endpoint(s) failed." >&2
  exit 1
fi
