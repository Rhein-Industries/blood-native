"""Drives the packaged app of main.blood in a window: desktop.py FOLDER_OF_THE_APP HOME."""
import os, pathlib, subprocess, sys, time
from common import Home, expect, fail, shown, until

app, home = pathlib.Path(sys.argv[1]), Home(sys.argv[2])
program = next(p for p in app.iterdir() if p.is_file() and os.access(p, os.X_OK))
shown.append(lambda: "app.log:\n" + home.log())


def start(**more):
    """Starts the app somewhere else than where it is, as a desktop does: nobody sees its errors, unless `err` says so."""
    err = more.pop("err", subprocess.DEVNULL)
    p = subprocess.Popen([program], cwd="/", env={**home.env, **more}, stdout=subprocess.DEVNULL, stderr=err)
    found = []

    def there():
        if p.poll() is not None: fail(f"the app ended with {p.returncode}")
        found[:] = subprocess.run(["xdotool", "search", "--onlyvisible", "--pid", str(p.pid)], capture_output=True, text=True).stdout.split()
        return found

    until("a window", there)
    time.sleep(1.5)
    p.window = found[-1]
    return p


def key(p, *names):
    subprocess.run(["xdotool", "windowfocus", "--sync", p.window], check=False)
    for n in names:
        subprocess.run(["xdotool", "key", n], check=True)
        time.sleep(0.3)


def ends(p, code):
    try: got = p.wait(20)
    except subprocess.TimeoutExpired: fail("the app did not end")
    expect(f"the app ended with {got} and not {code}", got == code)


# It knows itself, and the desktop knows its window by its id.
one = start()
about = subprocess.run(["xprop", "-id", one.window, "WM_CLASS"], capture_output=True, text=True).stdout
expect(f"the window is called {about}", '"com.acme.keeper"' in about)
until("the first line", lambda: "INFO  app: start count=0 version=2.3.4 build=7 last=\"no crash\"" in home.log())
expect("a detail was kept", "a detail" not in home.log())

# Values are written while it runs, and a shipped file is read wherever the app is.
key(one, "u", "u")
until("the count on the disk", lambda: home.kept().get("count") == "2")
key(one, "r")
until("the file", lambda: 'WARN  reader: read text="hello from a file"' in home.log())
key(one, "m")
until("the missing file", lambda: 'read text="there is no such file"' in home.log())

# A second one hears what the first one keeps.
two = start(BLOOD_LOG="debug")
until("the second start", lambda: "DEBUG app: a detail" in home.log())
expect("the second one took the first one for a crash", 'count=2 version=2.3.4 build=7 last="no crash"' in home.log())
expect(f"notes: {home.notes()}", len(home.notes()) == 2)
key(one, "t")
until("the theme in both", lambda: home.log().count("theme now=dark") == 2)
key(two, "q")
ends(two, 0)

# A mistake ends the first one. Its reason is in the file at once, although nobody saw it.
key(one, "x")
ends(one, 101)
last = home.log().rstrip().splitlines()[-1]
expect(f"the last line is {last}", last.startswith("blood trap: bounds_check"))
expect("the note of the crash is gone", home.notes() == [f"run-{one.pid}"])

# The next one knows of it, has all values, and ends well. Its errors go to a file that somebody reads, and into the log.
errors = home.folder / "errors"
three = start(err=errors.open("w"))
until("the crash", lambda: 'count=2 version=2.3.4 build=7 last="crash <blood trap: bounds_check' in home.log())
expect("no warning about it", "WARN  app.run: the last run did not come to its end: blood trap: bounds_check" in home.log())
key(three, "u")
key(three, "x")
ends(three, 101)
until("the reason on standard error", lambda: "blood trap: bounds_check" in errors.read_text())
expect("lines on standard error: " + errors.read_text(), "INFO app: up count=3" in errors.read_text())
until("the reason in the log", lambda: home.log().rstrip().splitlines()[-1].startswith("blood trap: bounds_check"))
until("the end of the process that copies", lambda: subprocess.run(["pgrep", "-f", str(program)], capture_output=True).returncode != 0)

# One that somebody ends from outside says nothing.
four = start()
until("the fourth start", lambda: home.log().count("INFO  app: start") == 4)
four.kill()
four.wait()
five = start()
until("the fifth start", lambda: home.log().count("INFO  app: start") == 5)
expect("a reason that was none", 'last="crash <>"' in home.log().splitlines()[-1] or 'last="crash <>"' in home.log())
key(five, "q")
ends(five, 0)
expect(f"notes left behind: {home.notes()}", home.notes() == [])
expect("the changes were not put into the file", not (home.data / "storage.log").exists() and home.kept() == {"count": "3", "theme": "dark"})
