#!/usr/bin/env python3
"""The app against a stand-in for the control-surface service (opsld).

    tests/surfaces.py path/to/lxr

Runs lxr on SDL's dummy video and audio drivers, speaks the app protocol to it
on a socket of the test's own, and checks what it says and does; SIGTERM then
quits it. No device is opened and nothing of the user's is read.
"""
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import time

APP = os.path.abspath(sys.argv[1])


def check(ok, what):
    if not ok:
        sys.exit("surfaces: " + what)


def run(folder, settings=None, serve=None):
    """lxr until `serve`, given the listening socket, returns (else 2 s)."""
    home = os.path.join(folder, "home")
    config = os.path.join(home, ".config", "lxr")
    os.makedirs(config, exist_ok=True)
    with open(os.path.join(config, "settings.json"), "w") as f:
        json.dump(settings or {}, f)
    path = os.path.join(folder, "s")
    if os.path.exists(path):
        os.unlink(path)
    listener = socket.socket(socket.AF_UNIX)
    listener.bind(path)
    listener.listen(1)
    env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=os.path.join(home, ".config"),
               XDG_DATA_HOME=os.path.join(home, ".local", "share"), OPSL_SOCKET=path,
               SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", AUDIODEV="null")
    log = os.path.join(folder, "log")
    with open(log, "w") as out:
        app = subprocess.Popen([APP, "--new", "--session", os.path.join(folder, "session.lxr")],
                               env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            if serve:
                serve(listener)
            else:
                time.sleep(2)
            app.send_signal(signal.SIGTERM)
            app.wait(timeout=30)
            listener.setblocking(False)
            try:
                listener.accept()[0].close()
                connected = True
            except BlockingIOError:
                connected = False
        finally:
            if app.poll() is None:
                app.kill()
                app.wait()
            listener.close()
    with open(log) as f:
        said = f.read()
    check(app.returncode == 0, "lxr failed (%s):\n%s" % (app.returncode, said))
    return said, connected


class App:
    """The connection lxr made, and what it has said of itself."""

    def __init__(self, listener):
        listener.settimeout(15)
        self.conn, _ = listener.accept()
        self.conn.settimeout(5)
        self.lines = self.conn.makefile("r", encoding="utf-8")
        self.state, self.voices = {}, []

    def send(self, **message):
        self.conn.sendall((json.dumps(message) + "\n").encode())

    def read(self):
        message = json.loads(self.lines.readline())
        if message["type"] == "state":
            self.state.update(message)
            if "voices" in message:
                self.voices = message["voices"]
            for voice in message.get("voice", []):
                self.voices[voice["index"]] = voice
        return message

    def until(self, done, what):
        end = time.monotonic() + 5
        while time.monotonic() < end:
            try:
                self.read()
            except (socket.timeout, ValueError):
                break
            if done():
                return
        sys.exit("surfaces: no " + what + ": " + json.dumps([self.state, self.voices])[:2000])


def serve(listener):
    app = App(listener)
    hello = app.read()
    check((hello["type"], hello["app"], hello["role"]) == ("hello", "lxr", "drum"), "hello: %s" % hello)
    app.send(type="welcome", protocol=1, service="test")
    app.send(type="active", active=True)
    app.until(lambda: app.voices and "tempo" in app.state, "state")
    check(len(app.voices) == 7, "7 voices")
    check(sorted(app.state["features"]) == sorted(
        ["erase", "clear_all", "copy", "patterns", "length", "swing", "tempo", "level", "favourites", "views"]),
        "features: %s" % app.state["features"])
    favourites = app.voices[0]["favourites"][:3]  # the mixer's Volume is the second of that name
    check(favourites == ["volume.2", "coarse", "decay"], "favourites: %s" % favourites)
    check(app.state["patterns"] == 16 and app.state["pattern"] == 0, "patterns: %s" % app.state)

    tempo = app.state["tempo"]
    app.send(type="action", action="tempo", delta=3)
    app.until(lambda: app.state["tempo"] != tempo, "tempo nudged")
    level = app.voices[0]["level"]
    app.send(type="action", action="level", voice=0, delta=-5)
    app.until(lambda: app.voices[0]["level"] != level, "level nudged")
    was = app.voices[1]["steps"][3]
    now = "." if was == "x" else "x"
    app.send(type="action", action="set_step", voice=1, step=3, on=now == "x")
    app.until(lambda: app.voices[1]["steps"][3] == now, "step set")
    app.send(type="action", action="set_length", voice=1, steps=12)
    app.until(lambda: len(app.voices[1]["steps"]) == 12, "length set")
    app.send(type="action", action="mute", voice=3, on=True)
    app.until(lambda: app.voices[3]["mute"] is True, "mute")
    app.send(type="action", action="pattern", index=2)
    app.until(lambda: app.state["pattern"] == 2, "pattern")
    app.send(type="action", action="play", on=True)
    app.until(lambda: app.state["playing"] is True, "play")


with tempfile.TemporaryDirectory() as folder:
    run(folder, serve=serve)

    # "surfaces": false, or its old name, keeps the app off the service.
    for off in ({"surfaces": False}, {"mikro": False}):
        _, connected = run(folder, settings=off)
        check(not connected, "connected with %s" % off)

    # A button mapping where they used to be is said to be ignored.
    old = os.path.join(folder, "home", ".config", "lxr", "old.layout.json")
    with open(old, "w") as f:
        f.write("{}")
    said, _ = run(folder)
    check("old.layout.json is no longer read" in said, "no word of the old mapping:\n" + said)

print("surfaces: ok")
