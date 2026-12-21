#!/bin/bash
# Run the Linux (Pi-equivalent) build on a virtual display and take
# screenshots. Usage, inside the container with the source at /src:
#   run-shot.sh <out-dir> [xdotool steps...]
# Each step is "key:<keys>", "type:<text>", "click:<x>,<y>", "sleep:<sec>"
# "xdo:<xdotool args>" or "shot:<name>" (saves <out-dir>/<name>.png).
set -e
out="$1"; shift
mkdir -p "$out"
(cd /src/build-pi && make install >/dev/null 2>&1)

export DISPLAY=:99
Xvfb :99 -screen 0 1440x900x24 >/dev/null 2>&1 &
sleep 1
fluxbox >/dev/null 2>&1 &
sleep 1
# FIXTURES=1: preload test routes/tracks (imported from navobj.xml on first run)
if [ -n "$FIXTURES" ]; then
  mkdir -p ~/.opencpn && cp /src/docker-pi/fixtures/navobj.xml ~/.opencpn/
fi
# TOUCH=1: start with the touch-friendly layout
if [ -n "$TOUCH" ]; then
  mkdir -p ~/.opencpn && printf '[Settings]\nMobileTouch=1\n' > ~/.opencpn/opencpn.conf
fi
# CHARTS=1: three nested MBTiles test charts, so the chart bar has a stack
if [ -n "$CHARTS" ]; then
  python3 /src/docker-pi/fixtures/make_charts.py ~/charts
  mkdir -p ~/.opencpn
  printf '[ChartDirectories]\nChartDir1=/root/charts^\n' >> ~/.opencpn/opencpn.conf
fi
# GPS=1: a simulated GPS (UDP NMEA on port 10110) sailing the test route
if [ -n "$GPS" ]; then
  mkdir -p ~/.opencpn
  printf '[Settings/NMEADataSource]\nDataConnections=1;1;0.0.0.0;10110;0;;4800;1;0;0;;0;;0;0;0;0;1;FakeGPS;0;;0;0;;0\n' >> ~/.opencpn/opencpn.conf
  python3 /src/docker-pi/fixtures/fake_gps.py > /dev/null 2>&1 &
fi
# The welcome tour would cover the chart in every (always first-run) test;
# TOUR=1 to see it.
[ -z "$TOUR" ] && export NORCPN_NO_TOUR=1
# PYPILOT=1: run a simulated pypilot server on localhost:23322
if [ -n "$PYPILOT" ]; then
  python3 /src/docker-pi/fixtures/fake_pypilot.py > "$out/pypilot.log" 2>&1 &
fi
opencpn > "$out/opencpn.log" 2>&1 &
sleep 20

for step in "$@"; do
  case "$step" in
    key:*)   xdotool key --clearmodifiers ${step#key:} ;;
    type:*)  xdotool type --delay 60 "${step#type:}" ;;
    click:*) xy=${step#click:}; xdotool mousemove ${xy%,*} ${xy#*,} click 1 ;;
    sleep:*) sleep ${step#sleep:} ;;
    xdo:*)   xdotool ${step#xdo:} || true ;;
    shot:*)  import -window root "$out/${step#shot:}.png" ;;
  esac
  sleep 1
done
cp ~/.opencpn/opencpn.log "$out/app.log" 2>/dev/null || true
