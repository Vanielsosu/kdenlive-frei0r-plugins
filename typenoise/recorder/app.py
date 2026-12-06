#!/usr/bin/env python3
"""GTK3 keyboard sample recorder GUI (SPEC 11.1).

Thin front-end around the headless engine in recorder/audio.py: a key
matrix on the left, status/level/buttons on the right, settings row at
the bottom. Progress is persisted in <output>/.recorder_state.json so
recording sessions can be resumed.

Only stdlib + PyGObject/GTK3 are used. `--check` builds every widget
without showing anything and prints `CHECK OK keys=<n> takes=<n>` for
headless CI verification.
"""
import argparse
import json
import math
import os
import subprocess
import sys
import threading

import gi

_HERE = os.path.dirname(os.path.abspath(__file__))
_REPO_ROOT = os.path.dirname(_HERE)
if _HERE not in sys.path:
    sys.path.insert(0, _HERE)

from audio import RecorderEngine  # noqa: E402  (after sys.path fix)

# Filled in by main() after argparse so --help/--version work without a
# display and before any gi.repository import.
Gtk = None
Gdk = None
GLib = None

APP_TITLE = "Keyboard Sample Recorder"
STATE_FILENAME = ".recorder_state.json"
COOLDOWN_MS = 350
GRID_COLS = 6

CSS = """
.cell {
    padding: 6px 10px;
    border: 1px solid #888;
    border-radius: 5px;
    background: #f6f5f4;
}
.cell label { font-size: 13px; }
.cell.current {
    background: #3584e4;
    border-color: #1c5db8;
    color: #ffffff;
}
.cell.done {
    background: #26a269;
    border-color: #1a7a4b;
    color: #ffffff;
}
.status { font-size: 16px; }
"""


def _preset_keys(name):
    letters = [chr(c) for c in range(ord("a"), ord("z") + 1)]
    digits = [str(d) for d in range(10)]
    if name == "letters":
        return letters
    if name == "alnum":
        return letters + digits
    if name == "full":
        return letters + digits + ["space", "enter", "backspace"]
    if name == "hello":
        return ["h", "e", "l", "o", "space"]
    raise ValueError("unknown preset: %s" % name)


def _default_keys():
    return _preset_keys("full")


def _escape(text):
    return (text.replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;"))


def _key_label(key):
    return key.upper() if len(key) == 1 else key.capitalize()


def _map_key(name):
    """Map a Gdk key name to a recorder token, or None."""
    if not name:
        return None
    if name == "space":
        return "space"
    if name in ("Return", "KP_Enter"):
        return "enter"
    if name == "BackSpace":
        return "backspace"
    if len(name) == 1:
        ch = name.lower()
        if ch.isalnum():
            return ch
    return None


def _parse_args(argv=None):
    parser = argparse.ArgumentParser(
        prog="recorder/app.py",
        description="Record mechanical-keyboard samples with your keyboard.")
    parser.add_argument("--output", default=None, metavar="DIR",
                        help="sample output directory (default: samples/ "
                             "in the repo root)")
    parser.add_argument("--keys", default=None, metavar="LIST",
                        help="comma-separated key list, e.g. 'h,e,l,o'")
    parser.add_argument("--preset", choices=["letters", "alnum", "full",
                                             "hello"], default=None,
                        help="key preset (ignored when --keys is given)")
    parser.add_argument("--takes", type=int, default=2, metavar="N",
                        help="takes per key, 1..9 (default: 2)")
    parser.add_argument("--pre-roll-ms", type=int, default=300,
                        metavar="MS", help="pre-roll ring buffer ms")
    parser.add_argument("--post-roll-ms", type=int, default=400,
                        metavar="MS", help="post-roll capture ms")
    parser.add_argument("--peak-dbfs", type=float, default=-3.0,
                        metavar="DB", help="normalize peak in dBFS")
    parser.add_argument("--pre-ms", type=int, default=15, metavar="MS",
                        help="keep this many ms before the click (default: 15)")
    parser.add_argument("--tail-ms", type=int, default=250, metavar="MS",
                        help="keep this many ms after the click for the "
                             "key-release and decay (default: 250)")
    parser.add_argument("--min-ms", type=int, default=200, metavar="MS",
                        help="minimum sample length in ms (default: 200)")
    parser.add_argument("--capture-cmd", default=None, metavar="CMD",
                        help="capture command (default: parec raw s16le)")
    parser.add_argument("--device", default=None, metavar="DEV",
                        help="capture device appended to the capture cmd")
    parser.add_argument("--pack-name", default="recorded", metavar="NAME",
                        help="name used by the Build pack button")
    parser.add_argument("--no-build-button", action="store_true",
                        help="hide the Build pack... button")
    parser.add_argument("--autostart", action="store_true",
                        help="start recording automatically once the "
                             "window is shown (same as pressing Start)")
    parser.add_argument("--check", action="store_true",
                        help="build widgets headlessly, print CHECK OK, exit")
    parser.add_argument("--version", action="version", version="1.0.0")
    args = parser.parse_args(argv)

    if not 1 <= args.takes <= 9:
        parser.error("--takes must be between 1 and 9")
    if args.keys is not None:
        keys = [k.strip() for k in args.keys.split(",") if k.strip()]
        if not keys:
            parser.error("--keys is empty")
    elif args.preset is not None:
        keys = _preset_keys(args.preset)
    else:
        keys = _default_keys()
    args.keys_list = keys

    if args.output is None:
        args.output = os.path.join(_REPO_ROOT, "samples")
    return args


class RecorderApp:
    """GTK3 window wiring the recorder engine to the UI."""

    def __init__(self, args):
        self.args = args
        self.keys = list(args.keys_list)
        self.takes = args.takes
        self.out_dir = os.path.abspath(args.output)
        self.done = {k: 0 for k in self.keys}
        self.key_index = 0
        self.take_index = 0          # 0-based, matches <key>_<take>.wav
        self.history = []            # [(key, take_index, path), ...]
        self.running = False
        self.saving = False
        self.cooling = False
        self.engine = RecorderEngine(
            capture_cmd=args.capture_cmd,
            ring_ms=args.pre_roll_ms,
            post_ms=args.post_roll_ms,
            peak_dbfs=args.peak_dbfs,
            pre_ms=args.pre_ms,
            tail_ms=args.tail_ms,
            min_ms=args.min_ms,
            device=args.device)

        self._build_window()
        self._build_left_pane()
        self._build_settings_row()
        self._refresh_cells()
        self._set_status(
            "Ready — press Start, then hit the highlighted key. "
            "Takes are numbered from 0.", markup=True)

    # -- construction -------------------------------------------------------
    def _build_window(self):
        self.window = Gtk.Window(title=APP_TITLE)
        self.window.set_default_size(1000, 640)
        header = Gtk.HeaderBar()
        header.set_title(APP_TITLE)
        header.set_show_close_button(True)
        self.window.set_titlebar(header)

        screen = Gdk.Screen.get_default()
        prov = Gtk.CssProvider()
        prov.load_from_data(CSS.encode("utf-8"))
        Gtk.StyleContext.add_provider_for_screen(
            screen, prov, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)

        self.root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        self.root.pack_start(self._build_paned(), True, True, 0)
        bar_frame = Gtk.Frame()
        self.status_bar = Gtk.Label(xalign=0.0)
        self.status_bar.set_ellipsize(3)  # PANGO_ELLIPSIZE_END
        bar_frame.add(self.status_bar)
        self.root.pack_start(bar_frame, False, False, 0)
        self.window.add(self.root)

        self.window.connect("key-press-event", self._on_key_press)
        self.window.connect("delete-event", self._on_delete)

    def _build_paned(self):
        paned = Gtk.Paned(orientation=Gtk.Orientation.HORIZONTAL)
        left_frame = Gtk.Frame(label="Keys")
        self.scroller = Gtk.ScrolledWindow()
        self.scroller.set_policy(Gtk.PolicyType.AUTOMATIC,
                                 Gtk.PolicyType.AUTOMATIC)
        self.grid = Gtk.Grid()
        self.grid.set_row_spacing(6)
        self.grid.set_column_spacing(6)
        self.scroller.add(self.grid)
        left_frame.add(self.scroller)
        paned.pack1(left_frame, False, False)

        right = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        self.status_label = Gtk.Label()
        self.status_label.set_line_wrap(True)
        self.status_label.set_justify(Gtk.Justification.CENTER)
        self.status_label.get_style_context().add_class("status")
        right.pack_start(self.status_label, False, False, 0)

        self.level_bar = Gtk.ProgressBar()
        self.level_bar.set_fraction(0.0)
        right.pack_start(self.level_bar, False, False, 0)

        btn_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
        self.toggle_btn = Gtk.ToggleButton(label="Start")
        self.toggle_btn.connect("toggled", self._on_toggle)
        btn_box.pack_start(self.toggle_btn, False, False, 0)
        for label, handler in (
                ("Redo last", self._on_redo),
                ("Skip key", self._on_skip),
                ("Delete last", self._on_delete_last),
                ("Open folder", self._on_open_folder)):
            b = Gtk.Button(label=label)
            b.connect("clicked", handler)
            btn_box.pack_start(b, False, False, 0)
        if not self.args.no_build_button:
            self.build_btn = Gtk.Button(label="Build pack…")
            self.build_btn.connect("clicked", self._on_build_pack)
            btn_box.pack_start(self.build_btn, False, False, 0)
        right.pack_start(btn_box, False, False, 0)
        paned.pack2(right, True, True)
        return paned

    def _build_left_pane(self):
        self.cells = {}
        for i, key in enumerate(self.keys):
            cell = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
            cell.get_style_context().add_class("cell")
            name = Gtk.Label(label=_key_label(key))
            sub = Gtk.Label(label="0/%d" % self.takes)
            cell.pack_start(name, False, False, 0)
            cell.pack_start(sub, False, False, 0)
            self.grid.attach(cell, i // GRID_COLS, i % GRID_COLS, 1, 1)
            self.cells[key] = (cell, sub)

    def _build_settings_row(self):
        frame = Gtk.Frame(label="Settings")
        row = Gtk.Grid()
        row.set_row_spacing(4)
        row.set_column_spacing(8)
        row.set_border_width(6)

        row.attach(Gtk.Label(label="Takes:"), 0, 0, 1, 1)
        self.takes_spin = Gtk.SpinButton.new_with_range(1, 9, 1)
        self.takes_spin.set_value(self.takes)
        self.takes_spin.connect("value-changed", self._on_takes_changed)
        row.attach(self.takes_spin, 1, 0, 1, 1)

        row.attach(Gtk.Label(label="Output:"), 2, 0, 1, 1)
        out_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        self.out_entry = Gtk.Entry()
        self.out_entry.set_text(self.out_dir)
        self.out_entry.set_width_chars(30)
        choose = Gtk.Button(label="Choose…")
        choose.connect("clicked", self._on_choose_output)
        out_box.pack_start(self.out_entry, True, True, 0)
        out_box.pack_start(choose, False, False, 0)
        row.attach(out_box, 3, 0, 1, 1)

        row.attach(Gtk.Label(label="Device:"), 4, 0, 1, 1)
        self.device_entry = Gtk.Entry()
        self.device_entry.set_width_chars(16)
        if self.args.device:
            self.device_entry.set_text(self.args.device)
        row.attach(self.device_entry, 5, 0, 1, 1)

        row.attach(Gtk.Label(label="Pack name:"), 6, 0, 1, 1)
        self.pack_entry = Gtk.Entry()
        self.pack_entry.set_width_chars(14)
        self.pack_entry.set_text(self.args.pack_name)
        row.attach(self.pack_entry, 7, 0, 1, 1)

        # Trim settings (SPEC 11.4): applied live to the engine, which is
        # already constructed with args.pre_ms/tail_ms/min_ms above.
        row.attach(Gtk.Label(label="Tail (ms):"), 0, 1, 1, 1)
        self.tail_spin = Gtk.SpinButton.new_with_range(20, 800, 10)
        self.tail_spin.set_value(self.args.tail_ms)
        self.tail_spin.connect("value-changed", self._on_tail_changed)
        row.attach(self.tail_spin, 1, 1, 1, 1)

        row.attach(Gtk.Label(label="Min (ms):"), 2, 1, 1, 1)
        self.min_spin = Gtk.SpinButton.new_with_range(50, 1000, 25)
        self.min_spin.set_value(self.args.min_ms)
        self.min_spin.connect("value-changed", self._on_min_changed)
        row.attach(self.min_spin, 3, 1, 1, 1)

        frame.add(row)
        self.root.pack_start(frame, False, False, 0)

    # -- status / cells ------------------------------------------------------
    def _set_status(self, text, markup=False):
        body = text if markup else _escape(text)
        self.status_label.set_markup("<b>%s</b>" % body)
        self.status_bar.set_text(text)

    def _current_key(self):
        if 0 <= self.key_index < len(self.keys):
            key = self.keys[self.key_index]
            if self.done.get(key, 0) < self.takes:
                return key
        return None

    def _refresh_cells(self):
        current = self._current_key()
        for key, (cell, sub) in self.cells.items():
            ctx = cell.get_style_context()
            count = self.done.get(key, 0)
            sub.set_text("%d/%d" % (count, self.takes))
            if key == current:
                ctx.add_class("current")
            else:
                ctx.remove_class("current")
            if count >= self.takes:
                ctx.add_class("done")
            else:
                ctx.remove_class("done")

    def _update_target_status(self):
        key = self._current_key()
        if key is None:
            self._set_status("All keys complete — build the pack or "
                             "record again.", markup=True)
            return
        self._set_status(
            "Press %s now — take %d/%d (takes numbered from 0)"
            % (_key_label(key), self.take_index + 1, self.takes),
            markup=True)

    # -- state persistence ---------------------------------------------------
    def _state_path(self):
        return os.path.join(self.out_dir, STATE_FILENAME)

    def _save_state(self):
        try:
            os.makedirs(self.out_dir, exist_ok=True)
            data = {"keys": self.keys, "takes": self.takes,
                    "key_index": self.key_index,
                    "take_index": self.take_index, "done": self.done}
            with open(self._state_path(), "w", encoding="utf-8") as fh:
                json.dump(data, fh, ensure_ascii=False, indent=1)
        except OSError:
            pass  # persistence is best-effort

    def _load_state(self):
        """Resume a previous session when the state file is compatible."""
        try:
            with open(self._state_path(), encoding="utf-8") as fh:
                data = json.load(fh)
        except (OSError, ValueError):
            return False
        if not isinstance(data, dict):
            return False
        keys = data.get("keys")
        takes = data.get("takes")
        done = data.get("done")
        if (not isinstance(keys, list) or keys != self.keys
                or not isinstance(takes, int) or takes != self.takes
                or not isinstance(done, dict)):
            return False
        try:
            key_index = int(data.get("key_index", 0))
            take_index = int(data.get("take_index", 0))
        except (TypeError, ValueError):
            return False
        if not (0 <= key_index < len(self.keys)):
            return False
        self.done = {k: 0 for k in self.keys}
        for k, v in done.items():
            if k in self.done and isinstance(v, int) and 0 <= v <= takes:
                self.done[k] = v
        self.key_index = key_index
        self.take_index = max(0, min(take_index, takes - 1))
        return True

    # -- engine control ------------------------------------------------------
    def _on_toggle(self, button):
        if button.get_active():
            self._start()
        else:
            self._pause()

    def _start(self):
        try:
            os.makedirs(self.out_dir, exist_ok=True)
        except OSError as exc:
            self._set_status("Cannot create output dir %s: %s"
                             % (self.out_dir, exc))
            self.toggle_btn.set_active(False)
            return
        resumed = self._load_state()
        if not resumed:
            self.done = {k: 0 for k in self.keys}
            self.key_index = 0
            self.take_index = 0
        try:
            self.engine.start()
        except Exception as exc:
            self._set_status("Capture failed to start: %s" % exc)
            self.toggle_btn.set_active(False)
            return
        self.running = True
        self.toggle_btn.set_label("Pause")
        self._advance_to_incomplete()
        if resumed:
            self._set_status("Resumed session — " + self._target_text(),
                             markup=True)
        else:
            self._update_target_status()
        GLib.timeout_add(100, self._tick_level)

    def _pause(self):
        self.running = False
        self.engine.stop()
        self.level_bar.set_fraction(0.0)
        self.toggle_btn.set_active(False)
        self.toggle_btn.set_label("Start")
        self._set_status("Paused — press Start to continue.", markup=True)

    def _advance_to_incomplete(self):
        """Move key_index/take_index to the first incomplete slot."""
        n = len(self.keys)
        for step in range(n * self.takes + 1):
            if (0 <= self.key_index < n
                    and self.done[self.keys[self.key_index]] < self.takes):
                return
            self._advance_one()

    def _advance_one(self):
        self.take_index += 1
        if self.take_index >= self.takes:
            self.take_index = 0
            self.key_index += 1
            if self.key_index >= len(self.keys):
                self.key_index = len(self.keys) - 1

    def _target_text(self):
        key = self._current_key()
        if key is None:
            return "all keys complete"
        return ("Press %s now — take %d/%d (takes numbered from 0)"
                % (_key_label(key), self.take_index + 1, self.takes))

    def _tick_level(self):
        if not self.running:
            return False
        try:
            level = self.engine.level()
        except Exception:
            level = 0.0
        self.level_bar.set_fraction(max(0.0, min(1.0, level)))
        return True

    # -- key handling --------------------------------------------------------
    def _on_key_press(self, window, event):
        name = Gdk.keyval_name(event.keyval)
        if name == "Escape":
            if self.running:
                self.toggle_btn.set_active(False)  # -> pause
            return True
        if name == "F5":
            self._on_redo(None)
            return True
        if name == "F6":
            self._on_skip(None)
            return True
        mods = event.state & (Gdk.ModifierType.CONTROL_MASK
                              | Gdk.ModifierType.MOD1_MASK
                              | Gdk.ModifierType.SUPER_MASK)
        if mods:
            return False
        token = _map_key(name)
        if token is None:
            return False
        if not self.running or self.saving or self.cooling:
            return False
        if token != self._current_key():
            return False
        self._trigger()
        return True

    def _trigger(self):
        key = self._current_key()
        if key is None:
            return
        if not self.engine.trigger():
            self._set_status("Capture not running — press Start first.")
            return
        self.saving = True
        self._set_status("Listening…", markup=True)
        path = os.path.join(self.out_dir, "%s_%d.wav" % (key, self.take_index))
        worker = threading.Thread(target=self._save_worker,
                                  args=(path,), daemon=True,
                                  name="recorder-save")
        worker.start()

    def _save_worker(self, path):
        """Runs off the GTK thread: blocking save, then idle_add back."""
        try:
            ok = self.engine.save_sample(path)
        except Exception:
            ok = False
        GLib.idle_add(self._on_saved, bool(ok), path)

    def _on_saved(self, ok, path):
        self.saving = False
        key = self.keys[self.key_index] if 0 <= self.key_index < len(self.keys) else None
        take = self.take_index
        if not ok:
            self._set_status("Nothing captured, try again")
            return False
        peak = self.engine.stats.get("last_peak", 0.0)
        db = -60.0 if peak <= 0.0 else 20.0 * math.log10(peak)
        self.history.append((key, take, path))
        self.done[key] = min(self.takes, self.done.get(key, 0) + 1)
        self._set_status("Saved %s take %d (peak %.1f dBFS)"
                         % (_key_label(key), take, db))
        if self.done[key] >= self.takes:
            self.key_index += 1
            self.take_index = 0
        else:
            self.take_index += 1
        self._advance_to_incomplete()
        self._save_state()
        self._refresh_cells()
        if self._current_key() is not None:
            self._update_target_status()
        else:
            self._set_status("All keys complete — build the pack or "
                             "record again.", markup=True)
        # 350 ms cooldown before the next trigger is accepted.
        self.cooling = True
        GLib.timeout_add(COOLDOWN_MS, self._end_cooldown)
        return False

    def _end_cooldown(self):
        self.cooling = False
        return False

    # -- buttons -------------------------------------------------------------
    def _on_redo(self, _button):
        if not self.history:
            self._set_status("Nothing to redo yet.")
            return
        key, take, path = self.history.pop()
        try:
            if os.path.exists(path):
                os.remove(path)
        except OSError as exc:
            self._set_status("Could not delete %s: %s" % (path, exc))
            return
        self.done[key] = max(0, self.done.get(key, 0) - 1)
        self.key_index = self.keys.index(key)
        self.take_index = take
        self._save_state()
        self._refresh_cells()
        self._update_target_status()

    def _on_skip(self, _button):
        if self._current_key() is None:
            return
        self.key_index += 1
        self.take_index = 0
        self._advance_to_incomplete()
        self._save_state()
        self._refresh_cells()
        self._update_target_status()

    def _on_delete_last(self, _button):
        if not self.history:
            self._set_status("Nothing to delete yet.")
            return
        key, take, path = self.history.pop()
        try:
            if os.path.exists(path):
                os.remove(path)
        except OSError as exc:
            self._set_status("Could not delete %s: %s" % (path, exc))
            return
        self.done[key] = max(0, self.done.get(key, 0) - 1)
        self.key_index = self.keys.index(key)
        self.take_index = take
        self._save_state()
        self._refresh_cells()
        self._update_target_status()

    def _on_open_folder(self, _button):
        try:
            os.makedirs(self.out_dir, exist_ok=True)
            subprocess.Popen(["xdg-open", self.out_dir])
        except Exception as exc:
            self._set_status("Could not open folder: %s" % exc)

    def _on_build_pack(self, _button):
        pack_name = self.pack_entry.get_text().strip() or "recorded"
        out_dir = os.path.abspath(self.out_entry.get_text().strip()
                                  or self.out_dir)
        pack_dir = os.path.join(os.path.dirname(os.path.normpath(out_dir)),
                                pack_name)
        script = os.path.join(_REPO_ROOT, "tools", "build_pack.py")
        cmd = [sys.executable, script, "--input", out_dir,
               "--output", pack_dir, "--name", pack_name]
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  timeout=300)
        except Exception as exc:
            self._show_dialog(Gtk.MessageType.ERROR, "Build pack failed",
                              str(exc))
            return
        if proc.returncode == 0:
            self._set_status("Pack built: %s" % pack_dir)
            self._show_dialog(Gtk.MessageType.INFO, "Build pack",
                              "Pack written to:\n%s\n\n%s"
                              % (pack_dir, (proc.stdout or "").strip()))
        else:
            self._set_status("Build pack failed (exit %d)"
                             % proc.returncode)
            self._show_dialog(
                Gtk.MessageType.ERROR, "Build pack failed",
                (proc.stderr or proc.stdout or "no output").strip())

    def _show_dialog(self, msg_type, title, text):
        dialog = Gtk.MessageDialog(transient_for=self.window,
                                   modal=True, message_type=msg_type,
                                   buttons=Gtk.ButtonsType.OK,
                                   text=title)
        dialog.format_secondary_text(text)
        dialog.run()
        dialog.destroy()

    def _on_takes_changed(self, spin):
        value = int(spin.get_value())
        if value != self.takes and not self.running:
            self.takes = value
            for key in self.cells:
                self.done.setdefault(key, 0)
            self._refresh_cells()
            self._update_target_status()

    def _on_tail_changed(self, spin):
        self.engine.tail_ms = int(spin.get_value())

    def _on_min_changed(self, spin):
        self.engine.min_ms = int(spin.get_value())

    def _on_choose_output(self, _button):
        dialog = Gtk.FileChooserDialog(
            title="Choose output folder", parent=self.window,
            action=Gtk.FileChooserAction.SELECT_FOLDER)
        dialog.add_buttons(Gtk.STOCK_CANCEL, Gtk.ResponseType.CANCEL,
                           Gtk.STOCK_OPEN, Gtk.ResponseType.OK)
        if os.path.isdir(self.out_dir):
            dialog.set_current_folder(self.out_dir)
        response = dialog.run()
        folder = dialog.get_filename() if response == Gtk.ResponseType.OK \
            else None
        dialog.destroy()
        if folder:
            self.out_entry.set_text(folder)
            self.out_dir = os.path.abspath(folder)

    # -- shutdown ------------------------------------------------------------
    def _on_delete(self, _window, _event):
        self._shutdown()
        return False  # let GTK destroy the window -> main_quit

    def _shutdown(self):
        try:
            self.engine.close()
        except Exception:
            pass
        self._save_state()


def _run_check(args):
    """Build all widgets without showing them; used by CI headlessly."""
    ok, err = Gtk.init_check([])
    if not ok:
        sys.stderr.write("no display\n")
        return 1
    try:
        app = RecorderApp(args)
    except Exception as exc:
        sys.stderr.write("widget build failed: %s\n" % exc)
        return 1
    del app  # never shown, engine never started
    print("CHECK OK keys=%d takes=%d" % (len(args.keys_list), args.takes))
    return 0


def main(argv=None):
    global Gtk, Gdk, GLib
    args = _parse_args(argv)

    gi.require_version("Gtk", "3.0")
    gi.require_version("Gdk", "3.0")
    from gi.repository import Gtk as _Gtk, Gdk as _Gdk, GLib as _GLib
    Gtk, Gdk, GLib = _Gtk, _Gdk, _GLib

    if args.check:
        return _run_check(args)

    app = RecorderApp(args)
    app.window.show_all()
    if args.autostart:
        # Same code path as clicking the Start toggle button.
        GLib.idle_add(app.toggle_btn.set_active, True)
    try:
        Gtk.main()
    except KeyboardInterrupt:
        pass
    finally:
        app._shutdown()
    return 0


if __name__ == "__main__":
    sys.exit(main())
