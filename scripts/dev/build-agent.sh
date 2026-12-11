#!/bin/bash
# Build agent: lets Claude (or anything that can write into this repo) ask
# your Mac to run one of a FIXED list of build tasks, and read the log back.
#
#   scripts/dev/build-agent.sh            run in a Terminal tab (Ctrl-C stops it)
#   scripts/dev/build-agent.sh --install  run at login (LaunchAgent), start now
#   scripts/dev/build-agent.sh --uninstall
#
# Protocol (all inside <repo>/.agent/, which git ignores):
#   requests/<id>.req   contains just a task name, e.g. "build-mac"
#   logs/<id>.log       the task's output
#   logs/<id>.done      exit code, written when it finishes
#   alive               updated every few seconds while the agent runs
# The request text is only ever compared against the task names below; it is
# never executed or passed to a shell.
set -u

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
AGENT="$REPO/.agent"
LABEL="com.toddbfisher.guitarspeech.build-agent"
PLIST="$HOME/Library/LaunchAgents/$LABEL.plist"
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

if [ "${1:-}" = "--install" ]; then
    mkdir -p "$HOME/Library/LaunchAgents" "$AGENT"
    cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>$LABEL</string>
  <key>ProgramArguments</key><array><string>/bin/bash</string><string>$REPO/scripts/dev/build-agent.sh</string></array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>StandardOutPath</key><string>$AGENT/agent.out</string>
  <key>StandardErrorPath</key><string>$AGENT/agent.out</string>
</dict></plist>
EOF
    launchctl bootout "gui/$(id -u)/$LABEL" 2>/dev/null
    launchctl bootstrap "gui/$(id -u)" "$PLIST" && echo "Build agent installed and running (log: $AGENT/agent.out)."
    exit $?
fi
if [ "${1:-}" = "--uninstall" ]; then
    launchctl bootout "gui/$(id -u)/$LABEL" 2>/dev/null
    rm -f "$PLIST"
    echo "Build agent removed."
    exit 0
fi

mkdir -p "$AGENT/requests" "$AGENT/logs"
cd "$REPO" || exit 1

standalone_app() {
    find "$REPO/build-mac" -path "*RelWithDebInfo/Standalone/Guitar Speech.app" -maxdepth 8 -type d 2>/dev/null | head -1
}

# Quit the Mac standalone by bundle id ("Guitar Speech" alone also matches the
# iPhone build installed on this Mac). Force-quit if it doesn't go in 5 s.
quit_app() {
    osascript -e 'tell application id "com.toddbfisher.guitarspeech" to quit' 2>/dev/null
    for _ in 1 2 3 4 5; do pgrep -f "Standalone/Guitar Speech.app/Contents/MacOS" >/dev/null || return 0; sleep 1; done
    pkill -f "Standalone/Guitar Speech.app/Contents/MacOS" && echo "Force-quit the old instance"
    return 0
}

run_task() {   # $1 = task name (already validated)
    case "$1" in
        configure-mac) cmake -S "$REPO" -B "$REPO/build-mac" ;;
        build-mac)     cmake --build "$REPO/build-mac" --config RelWithDebInfo \
                             --target guitar_dsp_app_Standalone guitar_dsp_app_AU -- -quiet ;;
        build-standalone) cmake --build "$REPO/build-mac" --config RelWithDebInfo \
                             --target guitar_dsp_app_Standalone -- -quiet ;;
        run-mac)       quit_app; sleep 1
                       app="$(standalone_app)"; [ -n "$app" ] || { echo "No built app yet: run build-mac"; return 1; }
                       echo "Opening $app"; open "$app" ;;
        quit-mac)      quit_app ;;
        configure-ios) cmake -S "$REPO" -B "$REPO/build-ios" ;;
        build-ios)     cmake --build "$REPO/build-ios" --config RelWithDebInfo \
                             --target guitar_dsp_app_Standalone -- -quiet -allowProvisioningUpdates ;;
        app-log)       f=$(ls -t "$HOME/Library/Logs/Guitar Speech/"*.log 2>/dev/null | head -1)
                       [ -n "$f" ] && { echo "$f"; tail -n 200 "$f"; } || echo "No app log found" ;;
        crash-log)     f=$(ls -t "$HOME/Library/Logs/DiagnosticReports/"Guitar*Spe*.ips 2>/dev/null | head -1)
                       [ -n "$f" ] || { echo "No crash report found"; return 0; }
                       echo "$f"; ls -l "$f"
                       python3 - "$f" <<'PY'
import json, sys
t = open(sys.argv[1]).read().split("\n", 1)
d = json.loads(t[1])
ex = d.get("exception", {}); print("exception:", ex.get("type"), ex.get("signal"), d.get("termination", {}).get("indicator"))
imgs = d.get("usedImages", [])
for th in d.get("threads", []):
    if th.get("triggered"):
        for fr in th.get("frames", [])[:40]:
            img = imgs[fr["imageIndex"]].get("name", "?") if fr.get("imageIndex", -1) < len(imgs) else "?"
            print(f'{img:28.28} {fr.get("symbol", "?")} +{fr.get("symbolLocation", 0)}  {fr.get("sourceFile", "")}:{fr.get("sourceLine", "")}')
PY
                       ;;
        ping)          echo "build agent OK: $(date)"; sw_vers; xcodebuild -version; cmake --version | head -1 ;;
        *)             echo "Unknown task"; return 64 ;;
    esac
}

echo "Build agent watching $AGENT/requests (repo $REPO). Ctrl-C to stop."
SELF="$REPO/scripts/dev/build-agent.sh"
SELF_SUM="$(cksum < "$SELF")"
while true; do
    # Picks up its own updates (new tasks) without a manual restart.
    if [ "$(cksum < "$SELF" 2>/dev/null)" != "$SELF_SUM" ] && bash -n "$SELF" 2>/dev/null; then
        echo "[$(date '+%H:%M:%S')] build agent updated: reloading"
        exec /bin/bash "$SELF"
    fi
    date +%s > "$AGENT/alive"
    for req in "$AGENT"/requests/*.req; do
        [ -e "$req" ] || continue
        id="$(basename "$req" .req)"
        case "$id" in *[!A-Za-z0-9_-]*) rm -f "$req"; continue ;; esac
        task="$(head -c 64 "$req" | tr -d '[:space:]')"
        rm -f "$req"
        case "$task" in
            configure-mac|build-mac|build-standalone|run-mac|quit-mac|configure-ios|build-ios|app-log|crash-log|ping) ;;
            *) echo "Refused unknown task '$task'" > "$AGENT/logs/$id.log"; echo 64 > "$AGENT/logs/$id.done"; continue ;;
        esac
        log="$AGENT/logs/$id.log"
        echo "[$(date '+%H:%M:%S')] $task" | tee -a "$AGENT/agent.out"
        { echo "== $task  $(date)"; run_task "$task"; } > "$log" 2>&1
        code=$?
        echo "== exit $code  $(date)" >> "$log"
        echo "$code" > "$AGENT/logs/$id.done"
        echo "[$(date '+%H:%M:%S')] $task -> exit $code" | tee -a "$AGENT/agent.out"
    done
    sleep 1
done
