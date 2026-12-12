#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^std::atomic<LONG> pendingSequence/,/^bool installUiPass/{ /^bool installUiPass/!p; }' ../src/radio-trial/MetadataUiPass.h > "$tmp/refresh-under-test.h"
g++ -std=c++17 -I"$tmp" Refresh.cpp -o "$tmp/test"
"$tmp/test"
