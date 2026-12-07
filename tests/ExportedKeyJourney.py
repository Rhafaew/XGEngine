"""Windows: exercise the exported integration fixture through its own window and save menu."""
import ctypes as ct
from ctypes import wintypes as win
import json
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import time
from contextlib import contextmanager

ui = ct.WinDLL("user32", use_last_error=True)
callback = ct.WINFUNCTYPE(win.BOOL, win.HWND, win.LPARAM)
ui.EnumWindows.argtypes = [callback, win.LPARAM]
ui.PostMessageW.argtypes = [win.HWND, win.UINT, win.WPARAM, win.LPARAM]
ui.SendMessageTimeoutW.argtypes = [win.HWND, win.UINT, win.WPARAM, win.LPARAM,
                                   win.UINT, win.UINT, ct.POINTER(ct.c_size_t)]


def wait_for(read, seconds=10):
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        result = read()
        if result:
            return result
        time.sleep(.05)
    raise RuntimeError(f"Tempo esgotado: {read.__name__}")


@contextmanager
def launch(package, saves):
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    process = subprocess.Popen([package / "Jogar.exe", "--saves-dir", saves],
                               cwd=package, startupinfo=startup)
    title = json.loads((package / "game.json").read_text(encoding="utf8"))["title"]
    handles = []

    @callback
    def visit(hwnd, _):
        owner = win.DWORD()
        ui.GetWindowThreadProcessId(hwnd, ct.byref(owner))
        name = ct.create_unicode_buffer(128)
        ui.GetWindowTextW(hwnd, name, len(name))
        if owner.value == process.pid and name.value == title:
            handles.append(hwnd)
        return True

    def find_window():
        ui.EnumWindows(visit, 0)
        return handles

    try:
        hwnd = wait_for(find_window)[0]
        time.sleep(3)
        ui.PostMessageW(hwnd, 7, 0, 0)  # Give the isolated game its focus event.
        yield hwnd
        ui.PostMessageW(hwnd, 0x10, 0, 0)
        if process.wait(10):
            raise RuntimeError("Runtime encerrou com erro.")
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(10)


def key(hwnd, vk):
    scan = ui.MapVirtualKeyW(vk, 0) << 16
    if vk == 40:  # Extended Down key
        scan |= 1 << 24
    for message, flags in [(0x100, 0), (0x101, 0xC0000000)]:
        if not ui.PostMessageW(hwnd, message, vk, flags | scan | 1):
            raise ct.WinError(ct.get_last_error())
        time.sleep(.10)


def option(hwnd, row):
    for _ in range(row):
        key(hwnd, 40)
    key(hwnd, 13)


def run(source, root):
    root.mkdir(parents=True, exist_ok=False)
    package = root / "Instalacao inicial"
    shutil.copytree(source, package)
    saves = root / "Partidas"
    def saved(count):
        def read_slots():
            files = list(saves.rglob("*.json"))
            return [json.loads(path.read_text(encoding="utf8")) for path in files] if len(files) == count else None
        return wait_for(read_slots)

    with launch(package, saves) as hwnd:
        key(hwnd, 27)
        time.sleep(.6)
        key(hwnd, 67)  # First person faces the portal directly.
        key(hwnd, 70)
        time.sleep(.5)
        key(hwnd, 27)
        option(hwnd, 2)
        locked, = saved(1)
        assert not locked["camera"]["third_person"] and "Praia" in locked["current_scene"] and not any(locked["slots"]), locked["current_scene"]
        assert not locked["visits"][locked["current_scene"]]["behaviors"]["praia-portal"]["on"]
        key(hwnd, 27)
        key(hwnd, 67)  # Shoulder view aims at the key.
        key(hwnd, 70)
        delays = []
        def probe():
            while not stop.is_set():
                start = time.perf_counter()
                if not ui.SendMessageTimeoutW(hwnd, 0, 0, 0, 2, 3000, None):
                    delays.append(float("inf"))
                    return
                delays.append((time.perf_counter() - start) * 1000)
                stop.wait(.002)
        stop = threading.Event()
        thread = threading.Thread(target=probe)
        thread.start()
        try:
            key(hwnd, 70)
            time.sleep(.55)
        finally:
            stop.set()
            thread.join()
        assert delays and max(delays) < 3000, "Janela nao respondeu."
        key(hwnd, 27)
        option(hwnd, 3)
        forest = next(s for s in saved(2) if "Floresta" in s["current_scene"])
        assert any(i and i.get("definition") == "chave_porto" for i in forest["slots"])
    moved = root / "Instalacao movida"
    package.rename(moved)
    with launch(moved, saves) as hwnd:
        key(hwnd, 27)
        key(hwnd, 27)  # Reopen with the first menu row selected.
        option(hwnd, 4)
        key(hwnd, 13)  # Most recent save, in the forest.
        time.sleep(.6)
        key(hwnd, 27)
        option(hwnd, 3)
        copies = [s for s in saved(3) if s["current_scene"] == forest["current_scene"]]
        assert len(copies) == 2 and all(s["slots"] == forest["slots"] for s in copies)
        for s in copies:
            assert all(abs(x-y)<.04 for x,y in zip(s["player"]["position"],forest["player"]["position"]))
    print(json.dumps({"samples": len(delays), "max_window_ms": round(max(delays), 2),
                      "loaded_scene": forest["current_scene"], "package": str(moved)}, ensure_ascii=True))


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
