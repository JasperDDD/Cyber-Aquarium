#!/usr/bin/env bash
# Load ESP-IDF v5.5.6 toolchain for Cyber Aquarium (ESP32-S3)
CYBER_AQUARIUM_SDK="${CYBER_AQUARIUM_SDK:-$HOME/.local/share/cyber-aquarium}"
if [ -n "${IDF_PATH:-}" ] && [ -f "$IDF_PATH/export.sh" ]; then
    unset PYTHONPATH
    . "$IDF_PATH/export.sh"
elif [ -f "$CYBER_AQUARIUM_SDK/esp-idf-v5.5.6/export.sh" ]; then
    export IDF_TOOLS_PATH="$CYBER_AQUARIUM_SDK/idf-tools"
    export PATH="$CYBER_AQUARIUM_SDK/host-tools/usr/bin:$PATH"
    unset PYTHONPATH
    . "$CYBER_AQUARIUM_SDK/esp-idf-v5.5.6/export.sh"
else
    echo "Error: ESP-IDF v5.5.x not found. Set IDF_PATH or CYBER_AQUARIUM_SDK." >&2
    return 1 2>/dev/null || exit 1
fi
