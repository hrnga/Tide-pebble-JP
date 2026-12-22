#!/usr/bin/env bash
# Build Tide Pebble JP and run it on the Pebble Time 2 (emery) emulator.
# Usage: scripts/emulator.sh          build, install and stream logs
#        scripts/emulator.sh logs     stream logs only
set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${1:-}" != "logs" ]; then
  pebble build
  pebble install --emulator emery
fi
pebble logs --emulator emery
