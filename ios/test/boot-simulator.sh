#!/bin/bash
# Start the simulator with this ID and wait until it is up. On GitHub's Macs one sometimes freezes while
# it starts, so give up after 6 minutes (it takes 1 to 3) and try again, 3 times in all.

limit() { perl -e 'alarm shift; exec @ARGV or exit 127' "$@"; }      # macOS has no timeout command

for try in 1 2 3; do
  limit 360 xcrun simctl bootstatus "$1" -b && exit
  echo "::warning::simulator did not start, try $try"
  limit 60 xcrun simctl shutdown "$1"
  killall -9 com.apple.CoreSimulator.CoreSimulatorService
  sleep 10
done
exit 1
