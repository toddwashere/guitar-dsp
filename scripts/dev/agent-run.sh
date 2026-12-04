#!/bin/bash
# Ask the Mac build agent (scripts/dev/build-agent.sh) to run a task and wait.
#   scripts/dev/agent-run.sh build-mac [max-seconds]
# Prints the log; exit code = the task's. Exit 3 = still running (call
# scripts/dev/agent-run.sh --wait <id> to keep waiting), 4 = agent not running.
REPO="$(cd "$(dirname "$0")/../.." && pwd)"; A="$REPO/.agent"
max="${2:-170}"
if [ "$1" = "--wait" ]; then id="$2"; max="${3:-170}"; else
    alive=$(cat "$A/alive" 2>/dev/null || echo 0)
    if [ $(( $(date +%s) - alive )) -gt 10 ]; then echo "Build agent isn't running on the Mac (start scripts/dev/build-agent.sh)"; exit 4; fi
    id="$(date +%s)-$RANDOM"; mkdir -p "$A/requests"; echo "$1" > "$A/requests/$id.req"
fi
for ((i = 0; i < max; i += 2)); do
    if [ -f "$A/logs/$id.done" ]; then
        if [ "$(wc -l < "$A/logs/$id.log")" -gt 120 ]; then
            grep -E "error|warning: .*src/|BUILD (SUCCEEDED|FAILED)|== " "$A/logs/$id.log" | tail -60
        else cat "$A/logs/$id.log"; fi
        exit "$(cat "$A/logs/$id.done")"
    fi
    sleep 2
done
echo "Still running: scripts/dev/agent-run.sh --wait $id"; exit 3
