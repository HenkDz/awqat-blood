"""Exercise real update processes against a local HTTP server."""
import ctypes as c
from ctypes import wintypes as w
from datetime import datetime, timezone
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import time
import winreg

user = c.WinDLL("user32", use_last_error=True)
user.GetPropW.argtypes = [w.HWND, w.LPCWSTR]
user.GetPropW.restype = w.HANDLE
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user.SendMessageW.argtypes = user.PostMessageW.argtypes
user.IsWindowVisible.argtypes = [w.HWND]
user.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
kernel = c.WinDLL("kernel32", use_last_error=True)
kernel.OpenProcess.argtypes = [w.DWORD, w.BOOL, w.DWORD]
kernel.OpenProcess.restype = w.HANDLE
kernel.QueryFullProcessImageNameW.argtypes = [w.HANDLE, w.DWORD, w.LPWSTR, c.POINTER(w.DWORD)]
kernel.CloseHandle.argtypes = [w.HANDLE]
walk = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def image(pid):
    handle = kernel.OpenProcess(0x1000, False, pid)
    if not handle:
        return None
    try:
        path = c.create_unicode_buffer(32768)
        size = w.DWORD(len(path))
        if kernel.QueryFullProcessImageNameW(handle, 0, path, c.byref(size)):
            return Path(path.value)
    finally:
        kernel.CloseHandle(handle)


def window(pid=None, prop=None, folder=None, kind="Host"):
    found = []

    @walk
    def visit(hwnd, _):
        name = c.create_unicode_buffer(128)
        user.GetClassNameW(w.HWND(hwnd), name, len(name))
        process = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(process))
        if name.value == f"AwqatBlood.{kind}" and (pid is None or process.value == pid):
            if prop is not None and not user.GetPropW(hwnd, prop):
                return True
            if folder is not None:
                path = image(process.value)
                if path is None or path.parent != folder:
                    return True
            found.append(hwnd)
        return True

    user.EnumWindows(visit, 0)
    return found[0] if found else None


def wait(check):
    until = time.monotonic() + 24
    while time.monotonic() < until:
        result = check()
        if result:
            return result
        time.sleep(.06)
    raise AssertionError("Timed out waiting for update state")


def visible_card(folder):
    card = window(folder=folder, kind="Reminder")
    return card if card and user.IsWindowVisible(card) else None


baseline, candidate, followup, scratch = (Path(arg).resolve() for arg in sys.argv[1:5])
first_build = candidate.read_bytes()
first_digest = hashlib.sha256(first_build).hexdigest()
baseline_hash = hashlib.sha256(baseline.read_bytes()).hexdigest()

def startup_setting():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Run") as key:
            return winreg.QueryValueEx(key, "AwqatBlood")
    except FileNotFoundError:
        return None

handoff_cases = {
    f"handoff-{offset}-{state}": (offset, state)
    for offset in (-600, -60, 0, 300)
    for state in (("open", "dismissed") if offset < 0 else ("open", "snoozed", "dismissed"))
}
at = int(datetime(2027, 1, 21, 16, 30, tzinfo=timezone.utc).timestamp()) + 11644473600
for case in ("wrong checksum", "broken download", "failed start", "success", "first setup", *handoff_cases):
    target_version, new, digest = "v0.1.6", first_build, first_digest
    handoff = handoff_cases.get(case)
    seen = []

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            assert self.headers["User-Agent"] == "Awqat"
            assert not self.headers.get("Cookie") and not self.headers.get("Authorization")
            seen.append(self.path)
            if self.path.endswith("/latest"):
                data = json.dumps(dict(tag_name=target_version, draft=False, prerelease=False, body="A local test release.",
                    assets=[dict(name="Awqat.exe", state="uploaded", size=len(new), digest="sha256:" + digest),
                            dict(name="Awqat.exe.sha256", state="uploaded")])).encode()
            elif self.path.endswith("/Awqat.exe.sha256"):
                data = (("0" * 64 if case == "wrong checksum" else digest) + "  Awqat.exe\n").encode()
            elif self.path.endswith("/Awqat.exe"):
                data = new
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data[:1024] if data == new and case == "broken download" else data)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        folder = scratch / case
        folder.mkdir(parents=True, exist_ok=True)
        profile = folder / "AwqatBlood"
        profile.mkdir(exist_ok=True)
        config = profile / "settings.ini"
        original_config = "[Awqat]\r\nPlace=London\r\n[Window]\r\nPlacement=120 120 760 560 96 0\r\n".encode("utf-16")
        config.write_bytes(original_config)
        startup_before = startup_setting()
        target = folder / "Awqat.exe"
        shutil.copyfile(baseline, target)
        env = dict(os.environ, AWQAT_TEST_PORT=str(server.server_port), LOCALAPPDATA=str(folder))
        if case == "failed start":
            env["AWQAT_TEST_FAIL_START"] = "1"
        if case == "success":
            env["AWQAT_TEST_CLOCK"] = str(at - 300)
        if handoff:
            env["AWQAT_TEST_CLOCK"] = str(at + min(-1, handoff[0]))
        preview = "en-dark-setup-test" if case == "first setup" else "en-dark-prefs-test"
        old = subprocess.Popen([str(target.resolve()), "--preview", preview], env=env)
        test_key = fr"Software\AwqatBlood\UpdateTests\{old.pid}"
        try:
            hwnd = wait(lambda: window(old.pid))
            if case == "success":
                card = wait(lambda: window(old.pid, "EarlyMinutes", kind="Reminder"))
                assert user.SendMessageW(card, 0x0111, 301, 0) == 0
                state = config.with_suffix(".ini.reminders").read_text().splitlines()
                assert any(line.startswith("4=") and int(line[2:]) & 2 for line in state), state
            if handoff:
                offset, state = handoff
                if offset >= 0:
                    # Cross the prayer boundary exactly, then advance to the desired offset.
                    user.SendMessageW(hwnd, 0x800A, 4, at)
                    if offset:
                        user.SendMessageW(hwnd, 0x800A, 4, at + offset)
                card = wait(lambda: visible_card(folder))
                if state != "open":
                    user.SendMessageW(card, 0x0111, 302 if state == "snoozed" else 301, 0)
                    assert not visible_card(folder)
            user.PostMessageW(hwnd, 0x8015, 0, 0)
            wait(lambda: window(old.pid, "UpdateOffered"))
            assert len(seen) == 1, seen
            user.PostMessageW(hwnd, 0x8015, 1, 0)
            if handoff or case == "first setup":
                restarted = wait(lambda: window(prop="UpdateReady", folder=folder))
                assert old.wait(timeout=6) == 0
                assert hashlib.sha256(target.read_bytes()).hexdigest() == digest
                if handoff:
                    offset, state = handoff
                    # A synchronous read after the restart's initial tick and layout.
                    user.SendMessageW(restarted, 0x800A, 4, at + offset)
                    if state == "open":
                        card = wait(lambda: visible_card(folder))
                        assert bool(user.GetPropW(card,"EarlyMinutes")) == (offset < 0)
                    else:
                        assert not visible_card(folder), f"{case} reappeared too soon"
                        if state == "snoozed":
                            user.SendMessageW(restarted, 0x800A, 4, at + offset + 300)
                            user.SendMessageW(restarted, 0x800A, 3, 0)
                            wait(lambda: visible_card(folder))
            elif case == "success":
                restarted = wait(lambda: window(prop="UpdateReady", folder=folder))
                assert old.wait(timeout=6) == 0
                assert hashlib.sha256(target.read_bytes()).hexdigest() == digest
                with winreg.CreateKey(winreg.HKEY_CURRENT_USER, test_key) as key:
                    winreg.SetValueEx(key, "AwqatBlood", 0, winreg.REG_SZ, "stale.exe")
                    assert user.SendMessageW(restarted, 0x8015, 2, old.pid)
                    try:
                        winreg.QueryValueEx(key, "AwqatBlood")
                    except FileNotFoundError:
                        pass
                    else:
                        raise AssertionError("Disabling startup left the registry value behind")
                    assert user.SendMessageW(restarted, 0x8015, 3, old.pid)
                    assert winreg.QueryValueEx(key, "AwqatBlood") == (f'"{target}"', winreg.REG_SZ)

                    # Let the first updated process fetch and install the second build itself.
                    new = followup.read_bytes()
                    digest = hashlib.sha256(new).hexdigest()
                    card = window(folder=folder, prop="EarlyMinutes", kind="Reminder")
                    assert not card or not user.IsWindowVisible(card)
                    target_version = "v0.1.7"
                    user.PostMessageW(restarted, 0x8015, 0, 0)
                    wait(lambda: user.GetPropW(restarted, "UpdateOffered"))
                    user.PostMessageW(restarted, 0x8015, 1, 0)
                    wait(lambda: not user.GetPropW(restarted, "UpdateReady"))
                    final = wait(lambda: window(prop="UpdateReady", folder=folder))
                    card = window(folder=folder, prop="EarlyMinutes", kind="Reminder")
                    assert not card or not user.IsWindowVisible(w.HWND(card))
                    assert hashlib.sha256(target.read_bytes()).hexdigest() == digest
                    assert user.SendMessageW(final, 0x8015, 2, old.pid)
                    assert user.SendMessageW(final, 0x8015, 3, old.pid)
                    assert winreg.QueryValueEx(key, "AwqatBlood") == (f'"{target}"', winreg.REG_SZ)
            else:
                wait(lambda: window(old.pid, "UpdateFailed"))
                assert old.poll() is None
                assert hashlib.sha256(target.read_bytes()).hexdigest() == baseline_hash
                if case == "wrong checksum":
                    assert len(seen) == 2, seen
            assert config.read_bytes() == original_config
            assert startup_setting() == startup_before
            print("Update passed:", case, flush=True)
        finally:
            hwnd = window(prop="UpdateReady", folder=folder)
            if hwnd:
                user.PostMessageW(hwnd, 0x0010, 0, 0)
                wait(lambda: not user.GetPropW(hwnd, "UpdateReady"))
            if case == "success":
                try:
                    winreg.DeleteKey(winreg.HKEY_CURRENT_USER, test_key)
                except FileNotFoundError:
                    pass
            if old.poll() is None:
                hwnd = window(old.pid)
                if hwnd:
                    user.PostMessageW(hwnd, 0x0010, 0, 0)
                try:
                    old.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    old.terminate()
                    old.wait(timeout=5)
            server.shutdown()
