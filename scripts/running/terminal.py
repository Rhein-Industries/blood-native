"""Drives the app of main.blood in a terminal: terminal.py PROGRAM HOME."""
import fcntl, os, pty, struct, subprocess, sys, termios, threading, time
from common import Home, expect, fail, shown, until

program, home = sys.argv[1], Home(sys.argv[2])
shown.append(lambda: "app.log:\n" + home.log())


def start():
    main, side = pty.openpty()
    fcntl.ioctl(side, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
    p = subprocess.Popen([program], cwd="/", env={**home.env, "TERM": "xterm-256color"}, stdin=side, stdout=side, stderr=side, start_new_session=True)
    os.close(side)
    p.main, p.seen = main, b""

    def read():
        while True:
            try: part = os.read(main, 65536)
            except OSError: return
            if not part: return
            p.seen += part

    threading.Thread(target=read, daemon=True).start()
    until("the first picture", lambda: b"count" in p.seen)
    time.sleep(0.5)
    return p


def key(p, text):
    os.write(p.main, text.encode())
    time.sleep(0.3)


def ends(p, code):
    try: got = p.wait(20)
    except subprocess.TimeoutExpired: fail("the app did not end")
    expect(f"the app ended with {got} and not {code}", got == code)


one = start()
until("the first line", lambda: "INFO  app: start count=0 version=2.3.4 build=7" in home.log())
key(one, "u")
until("the count on the disk", lambda: home.kept().get("count") == "1")
key(one, "r")
until("the file", lambda: "text=\"hello from a file\"" in home.log())
until("the file on the screen", lambda: b"hello from a file" in one.seen or b"hello" in one.seen)
two = start()
key(two, "t")
until("the theme in both", lambda: home.log().count("theme now=dark") == 2)
key(two, "q")
ends(two, 0)
key(one, "x")
ends(one, 101)
until("the reason", lambda: "\nblood trap: bounds_check" in home.log())
until("the reason on the screen", lambda: b"blood trap: bounds_check" in one.seen)
three = start()
until("the crash", lambda: "last=\"crash <blood trap: bounds_check" in home.log())
key(three, "q")
ends(three, 0)
expect(f"notes left behind: {home.notes()}", home.notes() == [])
expect(f"kept: {home.kept()}", home.kept() == {"count": "1", "theme": "dark"})
