#!/bin/bash
#
# test-asan.sh
#
# Runs scripts/test-malformed.py against the sanitizer build (satpi-asan) and checks the logs
# afterwards, so there is no need to watch two terminals:
#
#   1. (with --build) builds it: make asan LIBDVBCSA=yes SIMU=yes
#   2. starts satpi-asan in the background (ASan and UBSan reports go to log files)
#   3. runs scripts/test-malformed.py (with --stop, so SatPI ends with a STOP)
#   4. searches the logs for the reports of the sanitizers
#
# Usage:   scripts/test-asan.sh [--build] [--no-ts] [--no-oscam] [--with-settings] [--with-ssdp]
#                                [options of test-malformed.py]
#
# It always uses these options for the test script: --ts --oscam --oscam-ip 127.0.0.1
# --no-ssdp --no-settings. Options that you add are added to these (when an option is given
# twice, the last one counts, so for example --seed N or --ts-count N work). Use --no-ts or
# --no-oscam to leave out the TS data or the fake OSCam server, and --with-settings to also
# test the settings (posts wrong numbers in every number input; SatPI uses its own data
# directory below /tmp here, and the settings are restored), and --with-ssdp to also send
# malformed SSDP messages (multicast; they are sent from 127.0.0.1 so they stay on this
# machine, give --iface <address> to use another network card, the last --iface counts).
# Without --with-ssdp nothing is sent to the network. The HTTP port is 8875 and
# the RTSP port 8554. The logs are in a directory
# below /tmp (the name is shown at the end), the exit code is 0 only when all tests passed,
# SatPI stopped by itself and the logs have no report of AddressSanitizer or UBSan.
# A report of LeakSanitizer (memory that is not freed at the exit) is shown, but is no failure.
#
# Run it from the directory of the repository. Not for a SatPI on a box, only for the build
# on this machine (the simulated frontends of SIMU=yes).

set -u

HTTP_PORT=8875
RTSP_PORT=8554
BUILD=no
TS=yes
OSCAM=yes
SETTINGS=no
SSDP=no
EXTRA=()

for argument in "$@"; do
	case "$argument" in
		--build) BUILD=yes ;;
		--no-ts) TS=no ;;
		--no-oscam) OSCAM=no ;;
		--with-settings) SETTINGS=yes ;;
		--with-ssdp) SSDP=yes ;;
		*) EXTRA+=("$argument") ;;
	esac
done

# The options of the test script: the standard ones, then the ones that were given
ARGS=(--oscam-ip 127.0.0.1)
if [ "$SSDP" = no ]; then
	ARGS+=(--no-ssdp)
else
	# The messages stay on this machine, unless another --iface is given later
	ARGS+=(--iface 127.0.0.1)
fi
if [ "$SETTINGS" = no ]; then
	ARGS+=(--no-settings)
fi
if [ "$TS" = yes ]; then
	ARGS+=(--ts)
fi
if [ "$OSCAM" = yes ]; then
	ARGS+=(--oscam)
fi
ARGS+=(${EXTRA[@]+"${EXTRA[@]}"})

if [ ! -f scripts/test-malformed.py ]; then
	echo "Run this from the directory of the repository (scripts/test-malformed.py not found)"
	exit 2
fi

if [ "$BUILD" = yes ]; then
	make asan LIBDVBCSA=yes SIMU=yes || exit 2
fi
if [ ! -x ./satpi-asan ]; then
	echo "./satpi-asan not found, build it first: make asan LIBDVBCSA=yes SIMU=yes (or use --build)"
	exit 2
fi

DIR=$(mktemp -d /tmp/satpi-asan-test.XXXXXX)
DATA="$DIR/data"
mkdir -p "$DATA"

# Reports of ASan and UBSan go to files (<name>.<pid>), the normal log of SatPI to satpi.log
export ASAN_OPTIONS="allow_user_segv_handler=0:log_path=$DIR/asan"
export UBSAN_OPTIONS="print_stacktrace=1:log_path=$DIR/ubsan"

./satpi-asan --http-path ./web --app-data-path "$DATA" --no-daemon \
	--rtsp-port "$RTSP_PORT" > "$DIR/satpi.log" 2>&1 &
SATPI_PID=$!

# Wait (at most 30 seconds) until SatPI answers
STARTED=no
for _ in $(seq 1 30); do
	if ! kill -0 "$SATPI_PID" 2>/dev/null; then
		break
	fi
	if python3 -c "import urllib.request,sys; urllib.request.urlopen('http://127.0.0.1:$HTTP_PORT/SatPI.xml', timeout=2)" 2>/dev/null; then
		STARTED=yes
		break
	fi
	sleep 1
done
if [ "$STARTED" != yes ]; then
	echo "satpi-asan did not start, see $DIR/satpi.log"
	tail -n 20 "$DIR/satpi.log"
	kill "$SATPI_PID" 2>/dev/null
	exit 2
fi

python3 scripts/test-malformed.py --host 127.0.0.1 --http-port "$HTTP_PORT" \
	--rtsp-port "$RTSP_PORT" --stop "${ARGS[@]}" 2>&1 | tee "$DIR/test.log"
TEST_STATUS=${PIPESTATUS[0]}

# SatPI should be gone after the STOP (give it a moment, then end it)
for _ in $(seq 1 10); do
	kill -0 "$SATPI_PID" 2>/dev/null || break
	sleep 1
done
if kill -0 "$SATPI_PID" 2>/dev/null; then
	echo "SatPI is still running after the STOP, ending it"
	kill -TERM "$SATPI_PID" 2>/dev/null
	sleep 2
	kill -KILL "$SATPI_PID" 2>/dev/null
fi
wait "$SATPI_PID" 2>/dev/null
SATPI_STATUS=$?

echo
echo "==== Reports of the sanitizers ===="
FAILED=0

# The reports of AddressSanitizer and UBSan (not the leaks)
# ('AddressSanitizer:' also finds 'AddressSanitizer: CHECK failed', which has no 'ERROR:' in front)
ERRORS=$(grep -hE "AddressSanitizer:|runtime error:|ThreadSanitizer:|SEGV on unknown address|SUMMARY: (Address|Undefined)" \
	"$DIR"/satpi.log "$DIR"/asan.* "$DIR"/ubsan.* 2>/dev/null)
if [ -n "$ERRORS" ]; then
	echo "$ERRORS" | sort | uniq -c | sort -rn | head -n 40
	FAILED=1
else
	echo "No report of AddressSanitizer or UBSan"
fi

# Messages of SatPI itself that mean that something is wrong with a thread: a thread that did not
# stop in time (it was cancelled), or an exception that was not handled
THREADS=$(grep -hE "!!TIMEOUT!!|Catched an exception|Caught an Exception" "$DIR"/satpi.log 2>/dev/null)
if [ -n "$THREADS" ]; then
	echo
	echo "Problem with a thread in satpi.log:"
	echo "$THREADS" | sed -e 's/^.*\] //' | sort | uniq -c | sort -rn | head -n 10
	FAILED=1
else
	echo "No thread that did not stop in time, no unhandled exception"
fi

# With --with-ssdp: did SatPI get any of the SSDP messages? Most malformed messages are ignored
# without a log line, but a few valid ones are answered or noted. When there is no line at all,
# the messages did not arrive (multicast does not work over 127.0.0.1, use --iface with the
# address of a network card) and the SSDP tests did not test anything.
if [ "$SSDP" = yes ]; then
	SSDP_LINES=$(grep -cE "tries to discover|Found SAT>IP Server|clashing DEVICEID|Error while processing a message" "$DIR"/satpi.log 2>/dev/null)
	if [ "${SSDP_LINES:-0}" -eq 0 ]; then
		echo
		echo "WARNING: SatPI did not log any SSDP message, so the SSDP tests probably did not arrive."
		echo "         Multicast does not work over 127.0.0.1 here: run again with --iface <address of a network card>"
	else
		echo "SSDP messages arrived at SatPI ($SSDP_LINES lines in satpi.log)"
	fi
fi

# Leaks are a different thing: shown, but no failure
if grep -qE "LeakSanitizer|SUMMARY: .*Sanitizer: .* leak" "$DIR"/satpi.log "$DIR"/asan.* 2>/dev/null; then
	echo
	echo "Note: LeakSanitizer reports memory that is not freed at the exit (no failure):"
	grep -hE "SUMMARY: .*leak" "$DIR"/satpi.log "$DIR"/asan.* 2>/dev/null | sort | uniq -c
fi

echo
echo "Exit code of the test script: $TEST_STATUS, exit code of satpi-asan: $SATPI_STATUS"
if [ "$TEST_STATUS" -ne 0 ]; then
	FAILED=1
fi
# 0 is a clean stop; 23 is the exit code of LeakSanitizer (leaks only), not an error here
if [ "$SATPI_STATUS" -ne 0 ] && [ "$SATPI_STATUS" -ne 23 ]; then
	FAILED=1
fi

# An exit code that is not 0 without a report of a sanitizer: show what there is, to find the reason
if [ "$SATPI_STATUS" -ne 0 ]; then
	echo
	echo "==== satpi-asan ended with exit code $SATPI_STATUS, the end of satpi.log ===="
	tail -n 25 "$DIR/satpi.log"
	echo
	echo "Files in $DIR:"
	ls -l "$DIR"
fi

echo "Logs: $DIR (satpi.log, test.log, asan.*, ubsan.*)"
if [ "$FAILED" -eq 0 ]; then
	echo "RESULT: OK"
else
	echo "RESULT: FAILED, see the lines above and the logs"
fi
exit "$FAILED"
