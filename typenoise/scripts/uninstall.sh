#!/usr/bin/env bash
# Remove user-local typenoise install; keep the symlink farm and system modules.
set -e

rm -f "$HOME/.local/share/kdenlive/generators/typenoise.xml"
rm -f "$HOME/.local/bin/kdenlive-typenoise"
rm -f "$HOME/.local/share/applications/org.kde.kdenlive-typenoise.desktop"
rm -f "$HOME/.local/bin/kdenlive-record-samples"
rm -f "$HOME/.local/share/applications/org.kde.kdenlive-record-samples.desktop"
rm -f "$HOME/.local/lib/mlt-7/libmlttypenoise.so"

# Remove the sample-pack dir only if it is empty (user packs are kept).
rmdir "$HOME/.local/share/kdenlive/typing-sound" 2>/dev/null || true

echo "Uninstalled."
if [ -d "$HOME/.local/share/kdenlive/typing-sound" ]; then
    echo "Note: installed sample packs were left in place at ~/.local/share/kdenlive/typing-sound/"
fi
