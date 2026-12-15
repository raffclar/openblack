# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Runs the web page in a Firefox of this computer, for tests. It uses its own profile and stops only its own Firefox.

Usage: python -I firefox-run.py <firefox.exe> <url> <seconds> <output folder> --profile <folder> [options]
  --profile <folder>       the profile folder of this run. The script makes it when it is not there. Never give the
                           profile of a person: the script writes its own preferences into the folder.
  --port <number>          the Marionette port of this Firefox (default 28741). The WebDriver BiDi port is one more.
  --game-folder <folder>   give this folder to the file input of the page (#folder-input) through WebDriver BiDi.
                           Firefox 161 refuses a folder there ("Is directory"). Then put the game data into the
                           private storage of the page with firefox-copy/setup.html, and click #use-copy and #play.
  --node <node.exe>        the node of the BiDi helper firefox-set-folder.mjs (default: node of the path)
  --click <selector>       click this element once it is enabled. Give it more than one time for more clicks, in
                           order (for example #use-copy, then #play: the page reads the copy of the game data that a
                           setup page wrote into the private storage of the page)
  --size <width>x<height>  the size of the window in CSS pixels (default 1280x1024)
  --headed                 open a window. The default is a headless Firefox, which never takes the focus. A
                           headless Firefox has no GPU process, thus no WebGPU: a WebGPU run needs --headed.
  --window <x>,<y>,<w>,<h> with --headed, the place and size of the outer window. The default is out of the screen
                           (x 6000), with the size of --size, so that the window does not cover the work of a person.
                           Firefox starts minimized and the script then shows the window at this place without
                           activation, thus the window of the person keeps the keyboard.
  --shots <count>          the number of screenshots of the page (default 1, at the end)
  --shot-every <seconds>   the time between two screenshots (default 1)
  --wait-log <text>        end the run as soon as the game log has this text (the seconds are the longest wait)
  --actions <file.json>    after the clicks, send these steps. The file is a list of steps, each with "at" (the seconds
                           after the last click) and one of: "perform" (a list of WebDriver input sources for the
                           command WebDriver:PerformActions, such as a pointer that moves and clicks; Firefox gives
                           the page trusted events), "release" (true: release all the keys and buttons), or "eval"
                           (a script for the page; its value goes to the output)
  --mark <text>            write the time (seconds after the last click) when the game log first has this text, in
                           firefox.json; you can give more
  --gecko-profile <file>   record a profile of all the Firefox processes (Gecko profiler, JavaScript and native
                           stacks of the main, worker, WebGL and GPU threads) from before the clicks to the end, and
                           write it to this file (the JSON of the Gecko profiler, for profiler.firefox.com)
  --game-pictures <prefix> at the end, copy the pictures of the game whose name starts with this text from the private
                           storage of the page (openblack/Profiles) to <output folder>/pictures
  --eval <expression>      at the end, print the value of this expression on the page
  --chrome-eval <code>     at the end, print the value of this script body in the chrome context of Firefox
  --pref <name>=<value>    one more preference of the profile (true, false, a number or a text); you can give more

The script writes these files in the output folder:
- console.log: the errors and warnings of the browser for the page and its workers, each with its source: script
  errors, content policy errors and uncaptured WebGPU errors. The console.log() calls of the page are not in it (they
  stay in the content process); the game log is in page-log.txt.
- page-log.txt: the game log of the page.
- shot-NNN.png: the screenshots of the page. A WebGPU or WebGL canvas that a worker draws can be black in a Firefox
  screenshot; the pictures of the game (--screenshot-frame) show the true picture.
- firefox.json: the version of Firefox, the process numbers of the run (with the child processes, for a GPU memory
  sample), the size of the page and the times of --mark.

The script stops the Firefox that it started: first with a request to quit, then by the process numbers of its own
profile. It never stops another Firefox.
"""

import base64
import ctypes
import ctypes.wintypes
import json
import os
import socket
import subprocess
import sys
import time


def option(name, default=None):
    if name in sys.argv:
        return sys.argv[sys.argv.index(name) + 1]
    return default


def flag(name):
    return name in sys.argv


# The preferences of the test profile: no first-run pages, no updates and no reports to Mozilla
k_Preferences = {
    "browser.shell.checkDefaultBrowser": False,
    "browser.aboutwelcome.enabled": False,
    "browser.startup.homepage_override.mstone": "ignore",
    "browser.startup.page": 0,
    "startup.homepage_welcome_url": "",
    "startup.homepage_welcome_url.additional": "",
    "datareporting.policy.dataSubmissionEnabled": False,
    "datareporting.healthreport.uploadEnabled": False,
    "toolkit.telemetry.reportingpolicy.firstRun": False,
    "app.update.disabledForTesting": True,
    "browser.sessionstore.resume_from_crash": False,
    "dom.webgpu.enabled": True,
    "dom.disable_open_during_load": False,
    # A window that other windows cover keeps its display frames, so that the game does not stop.
    "widget.windows.window_occlusion_tracking.enabled": False,
}


class Marionette:
    """A small client of the Marionette protocol of Firefox."""

    def __init__(self, port):
        self.sock = None
        deadline = time.time() + 60
        while time.time() < deadline:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port), timeout=600)
                break
            except OSError:
                time.sleep(0.5)
        if self.sock is None:
            raise RuntimeError("Marionette does not answer")
        self.next_id = 0
        self.receive()

    def receive(self):
        length = b""
        while not length.endswith(b":"):
            part = self.sock.recv(1)
            if not part:
                raise RuntimeError("Marionette closed the connection")
            length += part
        size = int(length[:-1])
        data = b""
        while len(data) < size:
            data += self.sock.recv(size - len(data))
        return json.loads(data)

    def send(self, name, params=None):
        self.next_id += 1
        body = json.dumps([0, self.next_id, name, params or {}]).encode()
        self.sock.sendall(str(len(body)).encode() + b":" + body)
        answer = self.receive()
        if answer[2] is not None:
            raise RuntimeError(f"{name}: {answer[2]}")
        return answer[3]

    def script(self, code, args=None, asynchronous=False):
        name = "WebDriver:ExecuteAsyncScript" if asynchronous else "WebDriver:ExecuteScript"
        return self.send(name, {"script": code, "args": args or [], "scriptTimeout": 600000}).get("value")


def profile_processes(profile):
    """The process numbers of the firefox.exe processes whose command line has this profile folder."""
    query = (
        "Get-CimInstance Win32_Process -Filter \"Name = 'firefox.exe'\" | "
        "Where-Object { $_.CommandLine -and $_.CommandLine.ToLower().Contains('"
        + profile.lower().replace("'", "''")
        + "') } | ForEach-Object { $_.ProcessId }"
    )
    found = subprocess.run(["powershell", "-NoProfile", "-Command", query], capture_output=True, text=True)
    return [int(line) for line in found.stdout.split() if line.strip().isdigit()]


class WindowPlacement(ctypes.Structure):
    _fields_ = [
        ("length", ctypes.c_uint),
        ("flags", ctypes.c_uint),
        ("showCmd", ctypes.c_uint),
        ("ptMinPosition", ctypes.wintypes.POINT),
        ("ptMaxPosition", ctypes.wintypes.POINT),
        ("rcNormalPosition", ctypes.wintypes.RECT),
    ]


def place_without_activation(pids, x, y, w, h):
    """Show the minimized Firefox windows of these processes at this place, and do not activate them."""
    user32 = ctypes.windll.user32
    found = []

    def visit(hwnd, _):
        pid = ctypes.wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        name = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(hwnd, name, 64)
        if pid.value in pids and name.value == "MozillaWindowClass" and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    callback = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.wintypes.HWND, ctypes.wintypes.LPARAM)(visit)
    user32.EnumWindows(callback, 0)
    k_ShowNoActivate = 4
    for hwnd in found:
        placement = WindowPlacement()
        placement.length = ctypes.sizeof(WindowPlacement)
        user32.GetWindowPlacement(hwnd, ctypes.byref(placement))
        placement.showCmd = k_ShowNoActivate
        placement.rcNormalPosition = ctypes.wintypes.RECT(x, y, x + w, y + h)
        user32.SetWindowPlacement(hwnd, ctypes.byref(placement))
        # The placement keeps a window on a screen. This move puts it out of the screen, with no activation.
        k_NoZOrderNoActivate = 0x0004 | 0x0010
        user32.SetWindowPos(hwnd, None, x, y, w, h, k_NoZOrderNoActivate)
    return len(found)


def child_processes(parents):
    """The process numbers of the child processes of these processes (the content and GPU processes of Firefox)."""
    query = "Get-CimInstance Win32_Process | ForEach-Object { \"$($_.ProcessId) $($_.ParentProcessId)\" }"
    found = subprocess.run(["powershell", "-NoProfile", "-Command", query], capture_output=True, text=True)
    children = []
    for line in found.stdout.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[1].isdigit() and int(parts[1]) in parents:
            children.append(int(parts[0]))
    return children


def write_preferences(profile):
    os.makedirs(profile, exist_ok=True)
    lines = [f'user_pref("marionette.port", {int(option("--port", "28741"))});']
    preferences = dict(k_Preferences)
    for index, word in enumerate(sys.argv):
        if word == "--pref" and index + 1 < len(sys.argv):
            name, value = sys.argv[index + 1].split("=", 1)
            preferences[name] = (
                json.loads(value) if value in ("true", "false") or value.lstrip("-").isdigit() else value
            )
    lines += [f"user_pref({json.dumps(name)}, {json.dumps(value)});" for name, value in preferences.items()]
    with open(os.path.join(profile, "user.js"), "w", encoding="utf-8") as file:
        file.write("\n".join(lines) + "\n")


# The script that collects the console messages of all the pages and workers, in the chrome context of Firefox
k_ConsoleScript = """
const since = arguments[0];
const lines = [];
for (const m of Services.console.getMessageArray() ?? []) {
  if (!(m instanceof Ci.nsIScriptError) || m.timeStamp < since) continue;
  const level = (m.flags & Ci.nsIScriptError.warningFlag) ? 'warning' : ((m.flags & Ci.nsIScriptError.infoFlag) ? 'info' : 'error');
  lines.push(`[browser ${level} ${m.category}] ${m.errorMessage} <${m.sourceName}:${m.lineNumber}>`);
}
return lines;
"""

# The script that reads the pictures of the game from the private storage of the page
k_PictureNamesScript = """
const [prefix, done] = [arguments[0], arguments[arguments.length - 1]];
(async () => {
  const root = await navigator.storage.getDirectory();
  const folder = await (await root.getDirectoryHandle('openblack')).getDirectoryHandle('Profiles');
  const names = [];
  for await (const [name, handle] of folder.entries()) {
    if (handle.kind === 'file' && name.startsWith(prefix)) names.push(name);
  }
  done(names.sort());
})().catch((error) => done({ error: String(error) }));
"""

k_PictureScript = """
const [name, done] = [arguments[0], arguments[arguments.length - 1]];
(async () => {
  const root = await navigator.storage.getDirectory();
  const folder = await (await root.getDirectoryHandle('openblack')).getDirectoryHandle('Profiles');
  const bytes = new Uint8Array(await (await (await folder.getFileHandle(name)).getFile()).arrayBuffer());
  let text = '';
  for (let i = 0; i < bytes.length; i += 32768) text += String.fromCharCode(...bytes.subarray(i, i + 32768));
  done(btoa(text));
})().catch((error) => done({ error: String(error) }));
"""


def main():
    firefox, url, seconds, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
    profile = os.path.abspath(option("--profile", ""))
    if not option("--profile"):
        sys.exit("firefox-run: give --profile <folder>")
    os.makedirs(out, exist_ok=True)
    write_preferences(profile)
    width, height = (int(n) for n in option("--size", "1280x1024").split("x"))
    environment = dict(os.environ, MOZ_REMOTE_ALLOW_SYSTEM_ACCESS="1")
    arguments = [
        firefox,
        "-no-remote",
        "-wait-for-browser",
        "-marionette",
        "-remote-allow-system-access",
        "--remote-debugging-port",
        str(int(option("--port", "28741")) + 1),
        "-profile",
        profile,
        f"--window-size={width},{height}",
    ]
    if not flag("--headed"):
        arguments.append("-headless")
    version = subprocess.run([firefox, "--version"], capture_output=True, text=True).stdout.strip()
    startup = None
    if flag("--headed"):
        # Firefox starts minimized and does not take the keyboard from the window of the person
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 7
    since = int(time.time() * 1000)
    started = subprocess.Popen(arguments, env=environment, startupinfo=startup)
    record = {"version": version, "launcher": started.pid, "profile": profile}
    console_lines = []
    try:
        game_folder = option("--game-folder")
        if game_folder:
            # Marionette cannot give a folder to an input. The BiDi helper opens the page and gives the folder first,
            # because Firefox has one WebDriver session at a time.
            helper = os.path.join(os.path.dirname(os.path.abspath(__file__)), "firefox-set-folder.mjs")
            given = None
            for _ in range(60):
                given = subprocess.run(
                    [
                        option("--node", "node"),
                        helper,
                        str(int(option("--port", "28741")) + 1),
                        url,
                        os.path.abspath(game_folder),
                    ],
                    capture_output=True,
                    text=True,
                    timeout=180,
                )
                if "BiDi does not answer" not in given.stdout + given.stderr:
                    break
                time.sleep(0.5)
            print("firefox-run: " + (given.stdout.strip() or given.stderr.strip()[-300:]), flush=True)
            if given.returncode != 0:
                raise RuntimeError("the page did not get the game folder")
        client = Marionette(int(option("--port", "28741")))
        client.send("WebDriver:NewSession", {"capabilities": {"alwaysMatch": {"strictFileInteractability": False}}})
        record["processes"] = profile_processes(profile)
        if flag("--headed"):
            x, y, w, h = (int(n) for n in option("--window", f"6000,100,{width},{height}").split(","))
            record["windows_placed"] = place_without_activation(set(record["processes"]), x, y, w, h)
        if not game_folder:
            client.send("WebDriver:Navigate", {"url": url})
        started_at = time.time()
        gecko_profile = option("--gecko-profile")
        if gecko_profile:
            client.send("Marionette:SetContext", {"value": "chrome"})
            client.script(
                "Services.profiler.StartProfiler(1 << 26, 1, ['js', 'stackwalk', 'cpu', 'ipcmessages'], "
                "['GeckoMain', 'DOM Worker', 'WebGL', 'Canvas', 'Renderer', 'Compositor', 'Wgpu', 'CanvasRenderer']);"
                " return true;"
            )
            client.send("Marionette:SetContext", {"value": "content"})
        for click in [sys.argv[i + 1] for i, word in enumerate(sys.argv[:-1]) if word == "--click"]:
            for _ in range(1200):
                ready = client.script(
                    "const e = document.querySelector(arguments[0]); return !!e && !e.disabled && !e.hidden;", [click]
                )
                if ready:
                    break
                time.sleep(0.25)
            element = client.send("WebDriver:FindElement", {"using": "css selector", "value": click})
            reference = element["value"] if "value" in element else element
            client.send("WebDriver:ElementClick", {"id": next(iter(reference.values()))})
            print(f"firefox-run: clicked {click} after {time.time() - started_at:.1f} s", flush=True)
        shots = int(option("--shots", "1"))
        shot_every = float(option("--shot-every", "1"))
        wait_log = option("--wait-log")
        end = started_at + seconds
        first_shot = end - shot_every * (shots - 1)
        taken = 0
        marks = [sys.argv[i + 1] for i, word in enumerate(sys.argv[:-1]) if word == "--mark"]
        record["marks"] = {}
        clicked_at = time.time()
        steps = json.load(open(option("--actions"), encoding="utf-8")) if option("--actions") else []
        while True:
            now = time.time()
            while steps and now - clicked_at >= steps[0]["at"]:
                step = steps.pop(0)
                if "perform" in step:
                    client.send("WebDriver:PerformActions", {"actions": step["perform"]})
                if step.get("release"):
                    client.send("WebDriver:ReleaseActions")
                if "eval" in step:
                    print(
                        f"step {step['at']}: "
                        + json.dumps(client.script("return eval(arguments[0]);", [step["eval"]])),
                        flush=True,
                    )
            text = client.script("return globalThis.openblackLogText?.() ?? '';") or "" if (marks or wait_log) else ""
            for mark in marks:
                if mark not in record["marks"] and mark in text:
                    record["marks"][mark] = round(now - clicked_at, 2)
                    print(f"firefox-run: '{mark}' after {now - clicked_at:.1f} s", flush=True)
            if wait_log and wait_log in text:
                print(f"firefox-run: the log has '{wait_log}' after {now - started_at:.1f} s", flush=True)
                break
            if now >= first_shot + taken * shot_every and taken < shots - 1:
                picture = client.send("WebDriver:TakeScreenshot", {"full": False})["value"]
                with open(os.path.join(out, f"shot-{taken:03d}.png"), "wb") as file:
                    file.write(base64.b64decode(picture))
                taken += 1
            if now >= end:
                break
            time.sleep(0.25)
        picture = client.send("WebDriver:TakeScreenshot", {"full": False})["value"]
        with open(os.path.join(out, f"shot-{taken:03d}.png"), "wb") as file:
            file.write(base64.b64decode(picture))
        record["seconds"] = round(time.time() - started_at, 1)
        record["viewport"] = client.script("return [innerWidth, innerHeight, devicePixelRatio];")
        log_text = client.script(
            "return globalThis.openblackLogText?.() ?? document.getElementById('log')?.textContent ?? '';"
        )
        with open(os.path.join(out, "page-log.txt"), "w", encoding="utf-8") as file:
            file.write(log_text or "")
        if gecko_profile:
            client.send("Marionette:SetContext", {"value": "chrome"})
            client.script(
                "const [path, done] = [arguments[0], arguments[arguments.length - 1]];"
                " Services.profiler.Pause();"
                " Services.profiler.dumpProfileToFileAsync(path).then(() => { Services.profiler.StopProfiler(); done(true); },"
                " (e) => done(String(e)));",
                [os.path.abspath(gecko_profile)],
                asynchronous=True,
            )
            client.send("Marionette:SetContext", {"value": "content"})
            print(f"firefox-run: profile in {gecko_profile}", flush=True)
        prefix = option("--game-pictures")
        if prefix:
            names = client.script(k_PictureNamesScript, [prefix], asynchronous=True)
            if isinstance(names, dict):
                print(f"firefox-run: no game pictures: {names['error']}", flush=True)
            else:
                os.makedirs(os.path.join(out, "pictures"), exist_ok=True)
                for name in names:
                    data = client.script(k_PictureScript, [name], asynchronous=True)
                    if isinstance(data, str):
                        with open(os.path.join(out, "pictures", name), "wb") as file:
                            file.write(base64.b64decode(data))
                print(f"firefox-run: {len(names)} game pictures", flush=True)
        if option("--eval"):
            print("eval: " + json.dumps(client.script("return eval(arguments[0]);", [option("--eval")])), flush=True)
        record["children"] = child_processes([pid for pid in record.get("processes", [])])
        client.send("Marionette:SetContext", {"value": "chrome"})
        if option("--chrome-eval"):
            print("chrome-eval: " + json.dumps(client.script(option("--chrome-eval"))), flush=True)
        console_lines = client.script(k_ConsoleScript, [since]) or []
        try:
            client.send("Marionette:Quit", {"flags": ["eForceQuit"]})
        except (RuntimeError, OSError):
            pass
    finally:
        with open(os.path.join(out, "console.log"), "w", encoding="utf-8") as file:
            file.write("\n".join(console_lines) + ("\n" if console_lines else ""))
        try:
            started.wait(timeout=20)
        except subprocess.TimeoutExpired:
            pass
        left = profile_processes(profile)
        for pid in left:
            subprocess.run(["taskkill", "/PID", str(pid), "/T", "/F"], capture_output=True)
        record["stopped_by_number"] = left
        with open(os.path.join(out, "firefox.json"), "w", encoding="utf-8") as file:
            json.dump(record, file, indent=1)
    print(f"firefox-run: {version}, {len(console_lines)} console lines, {record.get('seconds')} s", flush=True)


if __name__ == "__main__":
    main()
