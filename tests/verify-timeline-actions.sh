#!/usr/bin/env bash
# Optional Linux native contract test. Uses the real peer's reader header;
# Qt is required only by this explicit test, not by the Framerot plugin.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
peer="$(realpath "${1:?Pass Timeline checkout}")"
module="$(realpath "${2:?Pass built framerot module}")"
work="$(mktemp -d /tmp/framerot-timeline-actions.XXXXXX)"
trap 'rm -rf -- "$work"' EXIT
c++ -std=c++17 -fPIC -O2 -pthread -DMOSH_TIMELINE_CONSUMER_TEST \
    -I"$peer/src" "$repo/tests/test-mosh-obs.cpp" \
    -DHAVE_OBSCONFIG_H -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --cflags --libs Qt6Core) $(pkg-config --libs libobs) -o "$work/probe"
xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 \
    timeout 30 "$work/probe" "$module" "$repo"
