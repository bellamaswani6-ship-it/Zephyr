#!/bin/sh
# Control-room viewer: prints every alert as it arrives.
#   ./watch_alerts.sh                      (anonymous broker)
#   ./watch_alerts.sh control <password>   (secure broker)
HOST=${HOST:-localhost}
if [ -n "$1" ]; then
  exec mosquitto_sub -h "$HOST" -t 'campus/+/+/alert' -v -q 1 -u "$1" -P "$2"
else
  exec mosquitto_sub -h "$HOST" -t 'campus/+/+/alert' -v -q 1
fi
