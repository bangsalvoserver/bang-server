#!/bin/bash
set -euo pipefail

BUILD_PATH="${1:?Usage: $0 <build_path>}"

SERVER_PATH="/usr/local/bin/bangserver"
GAME_DIR="/usr/local/lib/bangserver/games"

# Install the game module first.
GAME_FILE="$GAME_DIR/libbanggame-$(date +%Y%m%d%H%M%S%N).so"
TEMP_FILE="${GAME_FILE}.tmp"

echo "Installing game module..."
sudo mkdir -p "$GAME_DIR"
sudo install -m 755 "$BUILD_PATH/libbanggame.so" "$TEMP_FILE"
sudo mv "$TEMP_FILE" "$GAME_FILE"

# Keep only the 10 most recent versioned game modules.
echo "Cleaning up old game modules (keeping the 10 most recent)..."
while IFS= read -r OLD_GAME_FILE; do
    [ -n "$OLD_GAME_FILE" ] || continue
    echo "Removing old game module: $OLD_GAME_FILE"
    sudo rm -f -- "$GAME_DIR/$OLD_GAME_FILE"
done < <(find "$GAME_DIR" -maxdepth 1 -type f -name 'libbanggame-*.so' -printf '%f\n' | sort -r | tail -n +11)

# Restart only if the binary differs from the installed one or the service is down.
if ! cmp -s "$BUILD_PATH/bangserver" "$SERVER_PATH"; then
    echo "Server update detected. Installing bangserver..."
    sudo install -m 755 "$BUILD_PATH/bangserver" "$SERVER_PATH"

    echo "Restarting bangserver service..."
    sudo service bangserver restart
elif ! systemctl is-active --quiet bangserver; then
    echo "bangserver is not running. Starting it..."
    sudo service bangserver restart
else
    echo "Server unchanged. Notifying bangserver..."
    sudo systemctl kill --kill-who=main --signal=SIGUSR1 bangserver
fi

echo "Deploy completed."