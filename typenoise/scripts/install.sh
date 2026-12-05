#!/usr/bin/env bash
# Install typenoise MLT producer + Kdenlive "Typing Sound" wrapper, user-local, no root.
set -e

cd "$(dirname "$0")/.."
echo "[install] building..."
make -s

# 1) MLT module dir: symlink farm of stock modules + our producer as an installed copy.
MLT_HOME="$HOME/.local/lib/mlt-7"
mkdir -p "$MLT_HOME"
for f in /usr/lib/mlt-7/*.so; do
    ln -sfn "$f" "$MLT_HOME/$(basename "$f")"
done
install -m 644 "$PWD/build/libmlttypenoise.so" "$MLT_HOME/libmlttypenoise.so"
echo "[install] MLT module farm ready: $MLT_HOME"

# 2) Kdenlive generator XML.
KDENLIVE_DATA="$HOME/.local/share/kdenlive"
mkdir -p "$KDENLIVE_DATA/generators"
cp xml/typenoise.xml "$KDENLIVE_DATA/generators/typenoise.xml"
echo "[install] generator XML: $KDENLIVE_DATA/generators/typenoise.xml"

# 3) Sample pack directory (never overwrite user packs).
mkdir -p "$KDENLIVE_DATA/typing-sound"

# 4) Launcher.
BIN="$HOME/.local/bin"
mkdir -p "$BIN"
cat > "$BIN/kdenlive-typenoise" <<'EOF'
#!/usr/bin/env bash
# Launch Kdenlive with the user-local MLT producer repository that contains typenoise.
export MLT_REPOSITORY="$HOME/.local/lib/mlt-7"
exec /usr/bin/kdenlive "$@"
EOF
chmod 755 "$BIN/kdenlive-typenoise"
echo "[install] launcher: $BIN/kdenlive-typenoise"

# 5) Desktop wrapper generated from the system desktop file.
APPS="$HOME/.local/share/applications"
mkdir -p "$APPS"
DESK="$APPS/org.kde.kdenlive-typenoise.desktop"
SRC_DESK="/usr/share/applications/org.kde.kdenlive.desktop"
sed -e 's|^Exec=.*|Exec=kdenlive-typenoise %U|' \
    -e 's|^Name=Kdenlive$|Name=Kdenlive (Typing Sound)|' \
    -e '/^TryExec=/d' "$SRC_DESK" > "$DESK"
if [ ! -s "$DESK" ]; then
    # Fallback minimal desktop entry if the system file was missing/empty.
    cat > "$DESK" <<'EOF'
[Desktop Entry]
Type=Application
Name=Kdenlive (Typing Sound)
Exec=kdenlive-typenoise %U
Icon=kdenlive
Terminal=false
NoDisplay=false
EOF
fi
if grep -q '^NoDisplay=true' "$DESK"; then
    sed -i 's|^NoDisplay=true$|NoDisplay=false|' "$DESK"
elif ! grep -q '^NoDisplay=' "$DESK"; then
    printf 'NoDisplay=false\n' >> "$DESK"
fi
chmod 644 "$DESK"
echo "[install] desktop entry: $DESK"

# 6) Keyboard sample recorder: launcher wrapper + desktop entry.
RECORD_BIN="$BIN/kdenlive-record-samples"
cat > "$RECORD_BIN" <<EOF
#!/usr/bin/env bash
exec python3 "$PWD/recorder/app.py" "\$@"
EOF
chmod 755 "$RECORD_BIN"
echo "[install] recorder launcher: $RECORD_BIN"

REC_DESK="$APPS/org.kde.kdenlive-record-samples.desktop"
cat > "$REC_DESK" <<'EOF'
[Desktop Entry]
Type=Application
Name=Kdenlive Keyboard Sample Recorder
Comment=Record mechanical-keyboard samples for the Typing Sound generator
Exec=kdenlive-record-samples
Terminal=false
Categories=AudioVideo;
EOF
chmod 644 "$REC_DESK"
echo "[install] recorder desktop entry: $REC_DESK"

cat <<EOF

=== Typing Sound installed ===

Launch Kdenlive with the custom producer via either:
  * the command:            kdenlive-typenoise
  * the application menu:   "Kdenlive (Typing Sound)"

Record keyboard samples via either:
  * the command:            kdenlive-record-samples
  * the application menu:   "Kdenlive Keyboard Sample Recorder"

Generator XML:  $KDENLIVE_DATA/generators/typenoise.xml
In Kdenlive add it via:  Add Media -> Generators -> Typing Sound

Recorded keyboard sample packs go into:
  ~/.local/share/kdenlive/typing-sound/<pack>/
(without a pack the generator synthesizes click sounds).

NOTE: Kdenlive must be started through the launcher (kdenlive-typenoise)
or the "Kdenlive (Typing Sound)" menu entry. A plain 'kdenlive' start
will NOT see the custom typenoise producer, because MLT_REPOSITORY is
only set by the wrapper.
EOF
