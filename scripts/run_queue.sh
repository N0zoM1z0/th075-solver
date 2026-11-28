#!/bin/sh
# Run training configs one after another, optionally after another run has
# published, then run comparison specs. Keeps to one training job at a time
# (the 16-core budget). Usage:
#   scripts/run_queue.sh [--after RUN_CONSOLE_LOG] config... [-- comparison...]
set -u
cd "$(dirname "$0")/.."
PY=.venv/bin/python
if [ "${1:-}" = "--after" ]; then
    log=$2; shift 2
    echo "[queue] waiting for $log to publish"
    until grep -qE "published|Traceback|stopped:" "$log" 2>/dev/null; do sleep 30; done
    while pgrep -f "th075rl.train" >/dev/null; do sleep 10; done
fi
mode=train
for item in "$@"; do
    if [ "$item" = "--" ]; then mode=compare; continue; fi
    stamp=$(date +%H:%M:%S)
    if [ $mode = train ]; then
        echo "[queue $stamp] train $item"
        $PY -m th075rl.train "$item" > "runs/queue-$(basename "$item" .toml).console.log" 2>&1
    else
        echo "[queue $stamp] compare $item"
        $PY -m th075rl.compare "$item" > "runs/queue-$(basename "$item" .toml).console.log" 2>&1
    fi
    echo "[queue $(date +%H:%M:%S)] done $item (exit $?)"
done
echo "[queue] finished"
