#!/bin/bash
# Host simulation of the ESP8266 + a real Mosquitto broker. Needs: gcc, mosquitto, mosquitto-clients.
#   ./run_sim.sh            run all scenarios
set -u
HERE=$(cd "$(dirname "$0")" && pwd); SRC="$HERE/../../src"; B=/tmp/esp_sim_build
rm -rf $B; mkdir -p $B

# usart.c talks to real registers; redirect only the two data-register accesses to the fake UART
sed -e 's|u->port->DR = (uint8_t)c;|sim_uart_tx((uint8_t)c);|' \
    -e 's|uint8_t b = (uint8_t)p->DR;|uint8_t b = sim_uart_rx_dr();|' "$SRC/usart.c" > $B/usart_sim.c
grep -q sim_uart_tx $B/usart_sim.c && grep -q sim_uart_rx_dr $B/usart_sim.c || { echo "sed patch failed"; exit 2; }
gcc -D_GNU_SOURCE -w -g -I"$HERE/stubs" -I"$SRC" -include "$HERE/sim_proto.h" -o $B/sim \
    "$HERE/sim_esp8266.c" $B/usart_sim.c "$SRC/esp8266_at.c" "$SRC/app_mqtt.c" "$SRC/mqtt_session.c" \
    "$SRC/mqtt_packet.c" "$SRC/at_ipd.c" "$SRC/alert_format.c" -lpthread || exit 2

pkill -x mosquitto 2>/dev/null; sleep 0.3
printf 'listener 1883 127.0.0.1\nallow_anonymous true\nuser root\n' > $B/m.conf
mosquitto -c $B/m.conf > $B/broker.log 2>&1 &
sleep 1

run() {  # name, expect_delivered(0/1), messages_expected, args...
  local name="$1" expect="$2" nmsg="$3"; shift 3
  echo; echo "================ $name"
  rm -f $B/sub.out
  mosquitto_sub -h 127.0.0.1 -t 'campus/#' -v -C $nmsg -W 25 > $B/sub.out 2>&1 &
  local sp=$!; sleep 0.4
  timeout 90 $B/sim "$@"; local rc=$?
  sleep 0.7
  if [ -s $B/sub.out ] && ! grep -q Timed $B/sub.out && [ "$(wc -l < $B/sub.out)" -ge "$nmsg" ]; then
    echo "BROKER SUBSCRIBER GOT:"; sed 's/^/    /' $B/sub.out; got=1
  else echo "BROKER SUBSCRIBER GOT: nothing (or fewer than $nmsg)"; got=0; fi
  kill $sp 2>/dev/null; wait $sp 2>/dev/null
  if [ "$expect" = "1" ] && [ $rc -eq 0 ] && [ $got -eq 1 ]; then echo ">>> PASS"; PASS=$((PASS+1))
  elif [ "$expect" = "0" ] && [ $rc -ne 0 ] && [ $got -eq 0 ]; then echo ">>> PASS (failed as expected, reason logged above)"; PASS=$((PASS+1))
  else echo ">>> FAIL"; FAIL=$((FAIL+1)); fi
}
PASS=0; FAIL=0
run "1. everything correct, TWO alerts in a row (module 115200)"  1 2 --count 2 --esp-baud 115200 --fw-baud 115200
run "2. firmware set to 9600 but module runs 115200 (auto-detect)"  1 1 --esp-baud 115200 --fw-baud 9600
run "3. firmware 115200 but module runs 9600 (auto-detect)"         1 1 --esp-baud 9600   --fw-baud 115200
run "4. wrong Wi-Fi password"                                       0 1 --esp-pass WRONG
run "5. broker not running (CIPSTART fails)"                        0 1 --broker-port 1999
run "6. module silent / unknown speed (4800)"                       0 1 --esp-baud 4800
pkill -x mosquitto 2>/dev/null
echo; echo "SIMULATION: $PASS passed, $FAIL failed"; [ $FAIL -eq 0 ]
