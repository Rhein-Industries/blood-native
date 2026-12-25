"""Plays the desktop for the app of main.blood and compares what each side hears.

The services are small stand-ins on a bus of their own, so nothing here depends on the desktop it runs
on. Run it with run.sh, which starts the bus and a screen.
"""

import ctypes
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time

import gi

from gi.repository import Gio, GLib

APP, HOME = sys.argv[1], sys.argv[2]
ID = "org.example.Checks"
failed = 0
passed = 0
trouble = []


def check(name, ok, got=""):
    global failed, passed
    print(("ok    " if ok else "FAIL  ") + name + ("" if ok else f"\n  got  {got}"), flush=True)
    failed += not ok
    passed += bool(ok)


def settle(ms=100):
    loop = GLib.MainLoop()
    GLib.timeout_add(ms, loop.quit)
    loop.run()


def until(what, seconds=8.0):
    """Lets the bus work until `what` returns something."""
    end = time.monotonic() + seconds
    while True:
        got = what()
        if got or time.monotonic() > end:
            return got
        settle(20)


bus = Gio.bus_get_sync(Gio.BusType.SESSION)


class Service:
    """An object on the bus whose calls are kept in `calls` and answered by `answers`."""

    def __init__(self, name, path, xml, answers, properties=None):
        self.name, self.path, self.calls = name, path, []
        self.answers, self.properties = answers, properties or {}
        node = Gio.DBusNodeInfo.new_for_xml(f"<node>{xml}</node>")
        self.interfaces = [i.name for i in node.interfaces]
        for interface in node.interfaces:
            bus.register_object(path, interface, self.on_call, self.on_get, None)
        self.owner = 0
        self.slow = 0

    def on_call(self, _bus, sender, _path, _interface, method, args, call):
        self.calls.append((method, args.unpack()))
        answer = self.answers.get(method)
        if self.slow:
            settle(self.slow)
        got = answer(*args.unpack()) if callable(answer) else answer
        if isinstance(got, Exception):
            call.return_dbus_error("org.example.Error.Refused", str(got))
        elif got is not None and got.get_type_string() == "(h)":
            files = Gio.UnixFDList.new()
            self.lock, theirs = os.pipe()
            files.append(theirs)
            os.close(theirs)
            call.return_value_with_unix_fd_list(got, files)
        else:
            call.return_value(got)

    def on_get(self, _bus, _sender, _path, _interface, name):
        return self.properties[name]

    def start(self, name=None):
        there = []
        self.owner = Gio.bus_own_name_on_connection(bus, name or self.name, 0, lambda *_: there.append(1), None)
        until(lambda: there)

    def stop(self):
        Gio.bus_unown_name(self.owner)
        settle(150)

    def last(self, method):
        return next((args for name, args in reversed(self.calls) if name == method), None)

    def count(self, method):
        return sum(name == method for name, _ in self.calls)

    def signal(self, name, args, path=None, interface=None):
        bus.emit_signal(None, path or self.path, interface or self.interfaces[0], name, args)


def method(name, ins, outs=""):
    args = "".join(f'<arg type="{t}" direction="in"/>' for t in ins) + "".join(f'<arg type="{t}" direction="out"/>' for t in outs)
    return f'<method name="{name}">{args}</method>'


numbers = iter(range(1, 1000))
notices = Service(
    "org.freedesktop.Notifications",
    "/org/freedesktop/Notifications",
    '<interface name="org.freedesktop.Notifications">'
    + method("GetCapabilities", [], ["as"])
    + method("Notify", ["s", "u", "s", "s", "s", "as", "a{sv}", "i"], ["u"])
    + method("CloseNotification", ["u"])
    + method("GetServerInformation", [], ["s", "s", "s", "s"])
    + "</interface>",
    {
        "GetCapabilities": GLib.Variant("(as)", (["actions", "body-markup"],)),
        "GetServerInformation": GLib.Variant("(ssss)", ("Stand-in", "", "", "1.2")),
        "Notify": lambda *a: GLib.Variant("(u)", (a[1] or next(numbers),)),
    },
)
watcher = Service(
    "org.kde.StatusNotifierWatcher",
    "/StatusNotifierWatcher",
    '<interface name="org.kde.StatusNotifierWatcher">' + method("RegisterStatusNotifierItem", ["s"]) + "</interface>",
    {},
)
registrar = Service(
    "com.canonical.AppMenu.Registrar",
    "/com/canonical/AppMenu/Registrar",
    '<interface name="com.canonical.AppMenu.Registrar">'
    + method("RegisterWindow", ["u", "o"])
    + method("UnregisterWindow", ["u"])
    + "</interface>",
    {},
)
saver = Service(
    "org.freedesktop.ScreenSaver",
    "/org/freedesktop/ScreenSaver",
    '<interface name="org.freedesktop.ScreenSaver">' + method("Inhibit", ["s", "s"], ["u"]) + method("UnInhibit", ["u"]) + "</interface>",
    {"Inhibit": GLib.Variant("(u)", (77,))},
)
# On the system bus in real life. run.sh says that both are this one.
login = Service(
    "org.freedesktop.login1",
    "/org/freedesktop/login1",
    '<interface name="org.freedesktop.login1.Manager">' + method("Inhibit", ["s", "s", "s", "s"], ["h"]) + "</interface>",
    {"Inhibit": GLib.Variant("(h)", (0,))},
)
files = Service(
    "org.freedesktop.FileManager1",
    "/org/freedesktop/FileManager1",
    '<interface name="org.freedesktop.FileManager1">' + method("ShowItems", ["as", "s"]) + method("ShowFolders", ["as", "s"]) + "</interface>",
    {},
)


class Portal(Service):
    """Global shortcuts, and keeping the computer awake."""

    def __init__(self):
        self.refuses = False
        self.hangs = False
        self.sessions = []
        super().__init__(
            "org.freedesktop.portal.Desktop",
            "/org/freedesktop/portal/desktop",
            '<interface name="org.freedesktop.portal.GlobalShortcuts">'
            + method("CreateSession", ["a{sv}"], ["o"])
            + method("BindShortcuts", ["o", "a(sa{sv})", "s", "a{sv}"], ["o"])
            + '</interface><interface name="org.freedesktop.host.portal.Registry">'
            + method("Register", ["s", "a{sv}"])
            + '</interface><interface name="org.freedesktop.portal.Inhibit">'
            + method("Inhibit", ["s", "u", "a{sv}"], ["o"])
            + '</interface><interface name="org.freedesktop.portal.Screenshot">'
            + method("PickColor", ["s", "a{sv}"], ["o"])
            + "</interface>",
            {},
        )
        self.color = (0.0, 0.5, 1.0)

    def on_call(self, _bus, sender, _path, _interface, name, args, call):
        got = args.unpack()
        self.calls.append((name, got))
        if name == "Register":
            settle(150)
            self.calls.append(("Registered", ()))
            return call.return_value(None)
        options = got[-1]
        # Requests are named by whoever asks, sessions too.
        base = "/org/freedesktop/portal/desktop"
        client = sender[1:].replace(".", "_")
        request = f"{base}/request/{client}/{options.get('handle_token', 'inhibit')}"
        call.return_value(GLib.Variant("(o)", (request,)))
        if name == "Inhibit":
            closing = Gio.DBusNodeInfo.new_for_xml('<node><interface name="org.freedesktop.portal.Request"><method name="Close"/></interface></node>')
            self.held = bus.register_object(request, closing.interfaces[0], self.on_close, None, None)
            return None
        results, code = {}, 0
        if name == "PickColor":
            if self.hangs:
                return None
            if self.color:
                results["color"] = GLib.Variant("(ddd)", self.color)
            else:
                code = 1
        elif name == "CreateSession":
            session = f"{base}/session/{client}/{options['session_handle_token']}"
            self.sessions.append(session)
            closing = Gio.DBusNodeInfo.new_for_xml('<node><interface name="org.freedesktop.portal.Session"><method name="Close"/></interface></node>')
            bus.register_object(session, closing.interfaces[0], self.on_close, None, None)
            results["session_handle"] = GLib.Variant("s", session)
        elif self.hangs:
            return None
        elif self.refuses:
            code = 1
        else:
            given = [(i, {"trigger_description": GLib.Variant("s", f"Press {o['preferred_trigger']}")}) for i, o in got[1]]
            results["shortcuts"] = GLib.Variant("a(sa{sv})", given)
        bus.emit_signal(sender, request, "org.freedesktop.portal.Request", "Response", GLib.Variant("(ua{sv})", (code, results)))

    def on_close(self, _bus, _sender, path, _interface, _method, _args, call):
        self.calls.append(("Close", path))
        call.return_value(None)


portal = Portal()


class Look:
    """The theme that the desktop says to use, in the way X11 has for it, and who has the keyboard."""

    def __init__(self):
        self.x = ctypes.CDLL("libX11.so.6")
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.display = ctypes.c_void_p(self.x.XOpenDisplay(None))
        self.serial = 0
        self.x.XDefaultRootWindow.restype = self.x.XCreateSimpleWindow.restype = self.x.XInternAtom.restype = ctypes.c_ulong
        root = ctypes.c_ulong(self.x.XDefaultRootWindow(self.display))
        self.window = ctypes.c_ulong(self.x.XCreateSimpleWindow(self.display, root, 0, 0, 1, 1, 0, 0, 0))
        self.set("Adwaita")
        self.x.XSetSelectionOwner(self.display, self.atom("_XSETTINGS_S0"), self.window, 0)
        self.x.XSync(self.display, 0)

    def atom(self, name):
        return ctypes.c_ulong(self.x.XInternAtom(self.display, name.encode(), 0))

    def away(self):
        """Takes the keyboard from every window."""
        self.x.XSetInputFocus(self.display, 0, 0, 0)
        self.x.XSync(self.display, 0)

    def set(self, theme):
        self.serial += 1
        name, value = b"Net/ThemeName", theme.encode()
        pad = lambda text: text + bytes(-len(text) % 4)
        one = struct.pack("<BBH", 1, 0, len(name)) + pad(name) + struct.pack("<II", self.serial, len(value)) + pad(value)
        data = struct.pack("<BBHII", 0, 0, 0, self.serial, 1) + one
        name = self.atom("_XSETTINGS_SETTINGS")
        self.x.XChangeProperty(self.display, self.window, name, name, 8, 0, data, len(data))
        self.x.XSync(self.display, 0)


look = Look()


class App:
    """The app, and what it heard."""

    def __init__(self, *args, program=APP):
        self.lines, self.read = [], 0
        self.window, self.displays, self.log = [], [], []
        self.process = subprocess.Popen([program, *args], stderr=subprocess.PIPE, text=True, cwd=HOME)
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        for line in self.process.stderr:
            # These come by themselves, whenever something happens to the window.
            if line.startswith(("Event.Window", "Event.Displays")):
                (self.window if line.startswith("Event.W") else self.displays).append(re.sub(r"(\d)\.0\b", r"\1", line.rstrip("\n")))
            elif line.startswith("system: "):
                self.log.append(line.rstrip("\n"))
            elif line.startswith("Event."):
                self.lines.append(line.rstrip("\n").removeprefix("Event."))
            elif re.search("CRITICAL|Sanitizer|runtime error", line):
                trouble.append(line)

    def ask(self, *args, cwd=HOME):
        """Starts the app again, which hands its arguments to this one."""
        self.read = len(self.lines)
        again = subprocess.Popen([APP, *args], cwd=cwd, stderr=subprocess.PIPE)
        until(lambda: again.poll() is not None)
        return again.returncode

    def hears(self, pattern, seconds=8.0):
        """The first new line with `pattern`."""
        return until(lambda: next((line for line in self.lines[self.read :] if re.search(pattern, line)), None), seconds)

    def answer(self, tag, *args):
        """Asks, and returns the answer with this tag."""
        self.ask(*args)
        return self.hears(rf'^(?!NoticePressed|MenuChosen)\w+ \{{ tag: {tag}\b') or "nothing"

    def answers(self, tag, count, *args):
        """Asks for something that asks the desktop `count` times, and returns all answers with this tag."""
        self.ask(*args)
        got = lambda: [line for line in self.lines[self.read :] if re.search(rf"^\w+ \{{ tag: {tag}\b", line)]
        until(lambda: len(got()) >= count)
        settle(300)
        return got()


def key(*names):
    subprocess.run(["xdotool", "key", *names], check=True)
    settle(300)


def windows(of=ID):
    out = subprocess.run(["xdotool", "search", "--onlyvisible", "--class", of], capture_output=True, text=True).stdout
    return out.split()


def get(name, path, interface, wanted):
    got = bus.call_sync(name, path, "org.freedesktop.DBus.Properties", "Get", GLib.Variant("(ss)", (interface, wanted)), None, 0, 3000)
    return got.unpack()[0]


def call(name, path, interface, wanted, args=None, wait=3000):
    """Calls without blocking this loop, for calls that wait for the app."""
    got = []

    def then(source, result):
        try:
            answer = source.call_finish(result)
            got.append(answer.unpack() if answer else ())
        except GLib.Error as e:
            got.append(e)

    bus.call(name, path, interface, wanted, args, None, 0, wait, None, then)
    until(lambda: got)
    return got[0] if got else None


# --- Starting ---

data, config = f"{HOME}/.local/share", f"{HOME}/.config"
open(f"{HOME}/a b.note", "w").write("note")
open(f"{HOME}/plain.txt", "w").write("text")
# A copy, for an update to replace.
installed = f"{HOME}/program/checks & more"
os.makedirs(f"{HOME}/program")
shutil.copy(APP, installed)
# Someone who keeps settings elsewhere, with a default app that is gone.
os.makedirs(f"{HOME}/dotfiles")
os.makedirs(config, exist_ok=True)
open(f"{HOME}/dotfiles/mimeapps.list", "w").write("[Default Applications]\nx-scheme-handler/checks=gone.desktop\n")
os.symlink(f"{HOME}/dotfiles/mimeapps.list", f"{config}/mimeapps.list")
app = App("checks://first", "a b.note", "plain.txt", program=installed)
check("links and files of the first start are heard", app.hears("^Link { 0: checks://first }") and app.hears("^Open { 0: .*/a b.note }"), app.lines)
check("there is one window", until(lambda: len(windows()) == 1), windows())
entry = open(f"{data}/applications/{ID}.desktop").read()
check("the desktop entry opens links and files", "MimeType=x-scheme-handler/checks;text/x-note;\n" in entry and " %U\n" in entry, entry)
check("the app opens its scheme", f"x-scheme-handler/checks={ID}.desktop" in open(f"{config}/mimeapps.list").read())
check("through the link to the settings", os.path.islink(f"{config}/mimeapps.list"))
# GIO only hears of changes to the file itself, and more are to come.
shutil.copy(f"{HOME}/dotfiles/mimeapps.list", f"{config}/mimeapps.real")
os.replace(f"{config}/mimeapps.real", f"{config}/mimeapps.list")
info = Gio.AppInfo.get_default_for_type("x-scheme-handler/checks", False)
check("GLib finds the app for the scheme", info and info.get_id() == f"{ID}.desktop", info)

status = app.ask("--second", "checks://again", "a b.note", cwd=HOME)
check("a second start ends at once", status == 0, status)
line = app.hears("^Launched") or ""
check("its arguments and folder arrive", "args: [--second," in line and HOME in line, line)
check("and its links and files", app.hears("^Link { 0: checks://again }") and app.hears("^Open "), app.lines[app.read :])
check("there is still one window", len(windows()) == 1, windows())
check("which hears that the user wanted it back", any(line == "Reopened" for line in app.lines), app.lines)
if info:
    app.read = len(app.lines)
    info.launch_uris(["checks://from-the-desktop"], None)
    check("the desktop opens a link with the app", app.hears("^Link { 0: checks://from-the-desktop }"), app.lines[app.read :])

# --- Notifications ---

check("an app hears that notifications do not show", app.answer("may", "may-notify", "may") == "MayNotify { tag: may, permission: NotificationPermission.Unavailable }", app.lines[-1:])
check("no notifications without a service", "shows no notifications, reason: Refusal.Unavailable" in app.answer("mail", "notify", "mail", "New mail"), app.lines[-1:])
check("which the log has too", "system: `mail` failed (unavailable): this desktop shows no notifications" in app.log, app.log)
notices.start()
check("and that they do", app.answer("may", "may-notify", "may") == "MayNotify { tag: may, permission: NotificationPermission.Granted }", app.lines[-1:])
check("a notification is shown", app.answer("mail", "notify", "mail", "New <mail>", "From <Ann> & Bob", "Read", "Default") == 'Done { tag: mail }', app.lines[-1:])
name, replaces, icon, title, body, actions, hints, wait = notices.last("Notify")
check("with its title and an escaped text", (name, title, body) == ("Checks & more", "New <mail>", "From &lt;Ann&gt; &amp; Bob"), (name, title, body))
check("with its buttons", actions == ["default", "", "-read", "Read", "-default", "Default"], actions)
check("with the app's entry", hints.get("desktop-entry") == ID, hints)
app.read = len(app.lines)
notices.signal("ActivationToken", GLib.Variant("(us)", (1, "token")))
notices.signal("ActionInvoked", GLib.Variant("(us)", (1, "default")))
check("a press is heard", app.hears(r'^NoticePressed \{ tag: mail, button:  \}'), app.lines[-2:])
notices.signal("ActionInvoked", GLib.Variant("(us)", (1, "-default")))
check("a button is heard by its id", app.hears(r'^NoticePressed \{ tag: mail, button: default \}'), app.lines[-2:])
app.answer("mail", "notify", "mail", "Two mails")
check("the same tag takes its place", notices.last("Notify")[1] == 1, notices.last("Notify"))
app.read = len(app.lines)
notices.signal("ActionInvoked", GLib.Variant("(us)", (999, "default")))
notices.signal("NotificationClosed", GLib.Variant("(uu)", (1, 2)))
check("closing it is heard", app.hears("^NoticeClosed"), app.lines[-2:])
check("presses on others' notifications are not", not any("NoticePressed" in l for l in app.lines[app.read :]), app.lines[app.read :])
app.answer("a", "notify", "a", "A")
app.answer("b", "notify", "b", "B")
app.answer("a", "withdraw", "a")
check("one is taken back", notices.last("CloseNotification") == (2,), notices.last("CloseNotification"))
app.answer("all", "withdraw-all", "all")
check("and then the rest", until(lambda: notices.last("CloseNotification") == (3,)), notices.last("CloseNotification"))
app.answer("mail", "picture-note", "mail", "/tmp/a.png")
check("a picture goes with it", notices.last("Notify")[6].get("image-path") == "/tmp/a.png", notices.last("Notify"))
for what in ("name", "about"):
    check(f"Linux has no `{what}` and says so", "Refusal.Unavailable" in app.answer("no", what, "no"), app.lines[-1:])
badges = []
bus.signal_subscribe(None, "com.canonical.Unity.LauncherEntry", "Update", None, None, 0, lambda *a: badges.append(a[5].unpack()))
# A sound as `appdata.Notification` has it: a path among what comes with the program.
os.makedirs(f"{HOME}/program/sounds", exist_ok=True)
open(f"{HOME}/program/sounds/ding.oga", "w").write("ding")
for said, hint in (
    ("asset:/sounds/ding.oga", ("sound-file", f"{HOME}/program/sounds/ding.oga")),
    ("sounds/ding.oga", ("sound-file", f"{HOME}/program/sounds/ding.oga")),
    ("asset:sounds/gone.oga", None),
    ("message-new-instant", ("sound-name", "message-new-instant")),
    (f"{HOME}/elsewhere.oga", ("sound-file", f"{HOME}/elsewhere.oga")),
):
    app.answer("s", "sound", "s", said)
    hints = notices.last("Notify")[6]
    got = [(k, v) for k, v in hints.items() if k.startswith("sound")]
    check(f"the sound `{said.replace(HOME, '~')}` reaches the desktop as it takes it", got == ([hint] if hint else []), got)
app.answer("badge", "badge", "12")
until(lambda: badges)
check("the icon gets a number", badges and badges[0] == (f"application://{ID}.desktop", {"count": 12, "count-visible": True}), badges)

def on_icon(*args):
    """What a dock hears of the app's icon when the app asks for `args`."""
    badges.clear()
    app.answer("icon", *args)
    until(lambda: badges)
    return badges and badges[-1][1]


check("it shows progress", on_icon("progress", "icon", "0.4") == {"progress": 0.4, "progress-visible": True}, badges)
check("of an unknown share too", on_icon("progress", "icon", "unknown") == {"progress": 0, "progress-visible": True}, badges)
check("and no more than all of it", on_icon("progress", "icon", "7") == {"progress": 1, "progress-visible": True}, badges)
check("until there is none", on_icon("progress", "icon", "off") == {"progress": 0, "progress-visible": False}, badges)
subprocess.run(["xdotool", "windowfocus", "--sync", windows()[0]])
settle(300)
check("a window with the keyboard does not call", on_icon("attention", "icon") == {"urgent": False}, badges)
# Starting the app again gives its window the keyboard, and so does a press on a notification. One on a
# button leaves it alone.
app.answer("call", "notify", "call", "A call", "", "Later")
look.away()
settle(300)
badges.clear()
notices.signal("ActionInvoked", GLib.Variant("(us)", (next(numbers) - 1, "-later")))
check("another does", until(lambda: badges) and badges == [(f"application://{ID}.desktop", {"urgent": True})], badges)
badges.clear()
subprocess.run(["xdotool", "windowfocus", "--sync", windows()[0]])
check("until the person comes", until(lambda: badges) and badges[-1][1] == {"urgent": False}, badges)

# --- The tray icon ---

check("no tray icon without a panel", "no panel shows tray icons" in app.answer("tray", "tray", "tray", "mail-unread", "3"), app.lines[-1:])
watcher.start()
check("a panel that starts gets it", until(lambda: watcher.last("RegisterStatusNotifierItem")), watcher.calls)
item = watcher.last("RegisterStatusNotifierItem")[0]
ITEM, MENU = "org.kde.StatusNotifierItem", "com.canonical.dbusmenu"


def shown(wanted):
    return get(item, "/StatusNotifierItem", ITEM, wanted)


check("and no guide for the width of the title, which changes", shown("XAyatanaLabelGuide") == "", shown("XAyatanaLabelGuide"))
check("with its icon, title and tooltip", (shown("IconName"), shown("XAyatanaLabel"), shown("ToolTip")[2], shown("Id")) == ("mail-unread", "3", "Checks & more", ID), shown("ToolTip"))
check("a click opens the menu", shown("ItemIsMenu") and shown("Menu") == "/MenuBar", shown("Menu"))
check("which a panel that only clicks learns", isinstance(call(item, "/StatusNotifierItem", ITEM, "Activate", GLib.Variant("(ii)", (0, 0))), GLib.Error))


def layout():
    return bus.call_sync(item, "/MenuBar", MENU, "GetLayout", GLib.Variant("(iias)", (0, -1, [])), None, 0, 3000).unpack()


revision, root = layout()
labels = [child[1].get("label", child[1].get("type")) for child in root[2]]
check("the menu has its items", labels == ["Show the__window", "separator", "Status", "Loud", "Never", "Opened 0 times", "Quit"], labels)
by_label = {child[1].get("label"): child for child in root[2]}
check("with shortcuts", by_label["Show the__window"][1]["shortcut"] == [["Control", "Shift", "o"]], by_label["Show the__window"])
online = by_label["Status"][2][0]
check("with marks", (online[1]["toggle-type"], online[1]["toggle-state"], by_label["Loud"][1]["toggle-type"]) == ("radio", 1, "checkmark"), online)
check("and what cannot be chosen", by_label["Never"][1]["enabled"] is False and by_label["Opened 0 times"][1]["enabled"] is False)


def click(number):
    app.read = len(app.lines)
    call(item, "/MenuBar", MENU, "Event", GLib.Variant("(isvu)", (number, "clicked", GLib.Variant("s", ""), 0)))


click(by_label["Status"][2][1][0])
check("choosing an item is heard", app.hears(r'^MenuChosen \{ tag: tray, id: off, role: Option.None'), app.lines[-1:])
app.ask("unsaved", "on")
settle(300)
click(by_label["Quit"][0])
check("a standard item by its role", app.hears(r'^MenuChosen \{ tag: tray, id: , role: Option.Some { value: .*Quit'), app.lines[-1:])
check("and the system asks the app to quit", app.hears(r"^MayEnd \{ why: Leave.Quit \}"), app.lines[app.read :])
app.ask("stay")
app.ask("unsaved", "off")
settle(300)
click(by_label["Never"][0])
settle(200)
check("a disabled one is not", len(app.lines) == app.read, app.lines[app.read :])
changed = []
bus.signal_subscribe(None, None, None, None, None, 0, lambda *a: changed.append((a[4], a[5].unpack())) if a[3] in (ITEM, MENU) else None)
check("a change is answered at once", app.answer("tray", "tray", "tray", "", "4", "opening") == 'Done { tag: tray }', app.lines[-1:])
until(lambda: len(changed) >= 2)
names = [name for name, _ in changed]
check("the panel hears what changed", names.count("NewIcon") == 1 and ("XAyatanaNewLabel", ("4", "")) in changed and "LayoutUpdated" not in names, changed)
again = call(item, "/MenuBar", MENU, "AboutToShow", GLib.Variant("(i)", (0,)))
check("the app changes a menu before it opens", again == (True,), again)
revision, root = layout()
check("and the panel gets the new one", "Opened 1 times" in str(root) and by_label["Show the__window"][0] == root[2][0][0], root)
app.answer("tray", "tray", "tray", "/nowhere.png", "")
check("an icon that is not there is refused", "Failed" in app.lines[-1], app.lines[-1])
picture = f"{HOME}/icon.png"
subprocess.run([sys.executable, "-c", f"""
import gi
gi.require_version('GdkPixbuf', '2.0')
from gi.repository import GdkPixbuf
p = GdkPixbuf.Pixbuf.new(0, True, 8, 64, 64); p.fill(0x2060ff80); p.savev({picture!r}, 'png', [], [])
"""], check=True)
app.answer("tray", "tray", "tray", picture, "", "clicks")
pixels = shown("IconPixmap")
check("a picture goes out as pixels", [p[0] for p in pixels] == [16, 22, 24, 32, 48] and bytes(pixels[0][2][:4]) == b"\x80\x20\x60\xff", [p[:2] for p in pixels])
changed.clear()
app.answer("tray", "tray", "tray", picture, "9", "clicks")
until(lambda: changed)
check("and is not sent again when it stays", [name for name, _ in changed] == ["XAyatanaNewLabel"], changed)
wide = f"{HOME}/wide.svg"
open(wide, "w").write('<svg xmlns="http://www.w3.org/2000/svg" width="32" height="8"><rect width="32" height="8" fill="#c00000"/></svg>')
app.answer("tray", "tray", "tray", wide, "")


def pixel(x, y):
    side, _, data = shown("IconPixmap")[3]
    return bytes(data[(y * side + x) * 4 :][:4]).hex()


check("a shape is black on a light panel, in the middle of a square", (shown("IconPixmap")[3][:2], pixel(16, 16), pixel(16, 4)) == ((32, 32), "ff000000", "00000000"), (pixel(16, 16), pixel(16, 4)))
changed.clear()
look.set("Adwaita-dark")
check("and turns white on a dark one", until(lambda: "NewIcon" in [name for name, _ in changed]) and pixel(16, 16) == "ffffffff", (changed, pixel(16, 16)))
look.set("Adwaita")
app.answer("tray", "tray", "tray", picture, "", "clicks")
app.read = len(app.lines)
call(item, "/StatusNotifierItem", ITEM, "ProvideXdgActivationToken", GLib.Variant("(s)", ("t",)))
call(item, "/StatusNotifierItem", ITEM, "Activate", GLib.Variant("(ii)", (0, 0)))
check("an icon that takes clicks tells the app", app.hears(r'^TrayClicked \{ tag: tray, at: Option.None \}'), app.lines[-1:])
app.read = len(app.lines)
call(item, "/StatusNotifierItem", ITEM, "Activate", GLib.Variant("(ii)", (700, 12)))
check("and where, if the panel says it", app.hears(r'^TrayClicked .*Rect \{ x: 700.0, y: 12.0, w: 0.0, h: 0.0 \}'), app.lines[-1:])
app.answer("tray", "no-tray", "tray")
there = bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner", GLib.Variant("(s)", (item,)), None, 0, 3000).unpack()[0]
check("taking it away takes it off the bus", not there)
got = app.answers("two", 2, "at-once", "two", "tray")
check("two requests at once get two answers", got == ["Done { tag: two }"] * 2, got)
item = watcher.last("RegisterStatusNotifierItem")[0]
check("and the last one counts", shown("IconName") == "mail-read", shown("IconName"))
app.answer("two", "no-tray", "two")
got = app.answers("off", 2, "at-once", "off", "tray-off")
check("so do an icon and its end", sorted(got) == ["Done { tag: off }", "Failed { tag: off, why: the app took the icon away, reason: Refusal.Withdrawn }"], got)
app.answer("tray", "tray", "tray", "mail-unread", "", "opening")
item = watcher.last("RegisterStatusNotifierItem")[0]
_, root = layout()
submenu = next(child[0] for child in root[2] if child[1].get("label") == "Status")
told = {}
for number in (0, submenu):
    bus.call(item, "/MenuBar", MENU, "AboutToShow", GLib.Variant("(i)", (number,)), None, 0, 3000, None, lambda b, r, n: told.update({n: b.call_finish(r).unpack()[0]}), number)
until(lambda: len(told) == 2)
check("a submenu that opens does not answer for the whole menu", told.get(0), told)
began = time.monotonic()
app.answer("tray", "huge-tray", "tray", "4000")
_, root = layout()
took = time.monotonic() - began
check("a menu of 4000 items goes out in time", len(root[2]) == 4000 and took < 4, (len(root[2]), took))
click(root[2][3999][0])
check("and its last one can be chosen", app.hears("^MenuChosen { tag: tray, id: 3999,"), app.lines[-1:])
app.answer("tray", "no-tray", "tray")

# --- The menu bar ---

check("no menu bar where the desktop has none", "no menu bar" in app.answer("bar", "menu-bar", "bar"), app.lines[-1:])
registrar.start()
check("else the desktop shows the menus", "Done" in app.answer("bar", "menu-bar", "bar") and int(windows()[0]) == registrar.last("RegisterWindow")[0], registrar.calls)
count = registrar.count("RegisterWindow")
registrar.stop()
registrar.start()
check("a panel that starts again gets them again", until(lambda: registrar.count("RegisterWindow") > count), registrar.calls)
check("until the app takes them away", "Done" in app.answer("bar", "no-menu-bar", "bar") and until(lambda: registrar.last("UnregisterWindow")), registrar.calls)
registrar.slow = 300
got = app.answers("bars", 2, "at-once", "bars", "bar")
check("two menu bars at once get two answers", got == ["Done { tag: bars }"] * 2, got)
registrar.stop()
app.answer("bars", "no-menu-bar", "bars")
got = app.answers("bars", 2, "at-once", "bars", "bar")
check("also where there is none", len(got) == 2 and all("no menu bar" in one for one in got), got)

# --- Keeping awake ---

check("nothing keeps the screen on without a service", "can keep the screen on" in app.answer("film", "awake", "film", "screen"), app.lines[-1:])
saver.start()
login.start()
check("the screen saver does", "Done" in app.answer("film", "awake", "film", "screen", "computer"), app.lines[-1:])
check("and logind against sleep", saver.last("Inhibit") == ("Checks & more", "Playing") and login.last("Inhibit") == ("sleep", "Checks & more", "Playing", "block"), login.calls)
os.set_blocking(login.lock, False)
try:
    os.read(login.lock, 1)
    check("the lock is held", False)
except BlockingIOError:
    check("the lock is held", True)
app.answer("film", "sleep", "film")
check("letting go gives both back", until(lambda: saver.last("UnInhibit") == (77,)) and os.read(login.lock, 1) == b"", saver.calls)
got = app.answers("two", 2, "at-once", "two", "awake")
check("asked for twice it is held once, with two answers", got == ["Done { tag: two }"] * 2 and saver.count("Inhibit") - saver.count("UnInhibit") == 1, (got, saver.calls))
app.answer("two", "sleep", "two")
got = app.answers("two", 2, "at-once", "two", "awake-off")
check("and let go at once", sorted(got) == ["Done { tag: two }", "Failed { tag: two, why: the app no longer wants it, reason: Refusal.Withdrawn }"], got)
check("nothing is still held", until(lambda: saver.count("Inhibit") == saver.count("UnInhibit")), saver.calls)
check("no shortcuts without a portal", "gives no app shortcuts" in app.answer("find", "shortcut", "find", "ctrl+shift+k", "Find"), app.lines[-1:])
portal.start()
check("the portal comes first", "Done" in app.answer("film", "awake", "film", "screen", "computer") and portal.last("Inhibit")[1] == 12, portal.calls)
app.answer("film", "sleep", "film")
check("and hears the end", until(lambda: portal.last("Close")), portal.calls)

# --- Shortcuts everywhere ---

line = app.answer("find", "shortcut", "find", "ctrl+shift+k", "Find a note")
check("the portal binds a shortcut", line == 'ShortcutReady { tag: find, keys: Press CTRL+SHIFT+k }', line)
check("and is told what for, and by whom", portal.last("BindShortcuts")[1][0][1]["description"] == "Find a note" and (portal.last("Register") or [""])[0] == ID, portal.calls)
names = [name for name, _ in portal.calls]
check("which it heard first", names.index("Registered") < names.index("CreateSession"), names)
app.read = len(app.lines)
first = portal.sessions[-1]
portal.signal("Activated", GLib.Variant("(osta{sv})", ("/another/session", "find", 0, {})))
portal.signal("Activated", GLib.Variant("(osta{sv})", (first, "find", 0, {})))
check("a press is heard", app.hears(r'^ShortcutPressed \{ tag: find \}'), app.lines[-1:])
settle(200)
check("but only our own", len(app.lines) == app.read + 1, app.lines[app.read :])
line = app.answer("new", "shortcut", "new", "super+pagedown", "New note")
check("a second one is bound with the first", line == 'ShortcutReady { tag: new, keys: Press LOGO+Page_Down }' and len(portal.last("BindShortcuts")[1]) == 2, line)
check("and the old session ends", until(lambda: ("Close", first) in portal.calls), portal.calls)
portal.refuses = True
check("a person can say no", "did not allow" in app.answer("no", "shortcut", "no", "f9", ""), app.lines[-1:])
app.read = len(app.lines)
portal.signal("Activated", GLib.Variant("(osta{sv})", (portal.sessions[1], "find", 0, {})))
check("the ones before go on", app.hears("^ShortcutPressed"), app.lines[-1:])
portal.refuses = False
got = app.answers("both", 2, "at-once", "both", "shortcut")
check("two sets of keys at once get two answers", got == ["ShortcutReady { tag: both, keys: Press ALT+l }"] * 2, got)
app.answer("both", "no-shortcut", "both")
app.answer("new", "no-shortcut", "new")
check("one is given back", until(lambda: len(portal.last("BindShortcuts")[1]) == 1), portal.last("BindShortcuts"))
portal.stop()
count = portal.count("BindShortcuts")
portal.start()
check("a portal that starts again gets them again", until(lambda: portal.count("BindShortcuts") > count), portal.calls[-3:])
settle(300)
portal.hangs = True
count = portal.count("BindShortcuts")
app.ask("shortcut", "late", "f8", "")
until(lambda: portal.count("BindShortcuts") > count)
portal.stop()
check("one that stops before it answers says so", app.hears("^Failed { tag: late, why: the desktop's portal stopped, reason: Refusal.Broken }"), app.lines[-1:])
portal.hangs = False
portal.start()
check("and the next request works", app.answer("late", "shortcut", "late", "f8", "") == "ShortcutReady { tag: late, keys: Press F8 }", app.lines[-1:])

# --- A color from the screen ---

line = app.answer("ink", "color", "ink")
check("a color is picked", line == f"Color {{ tag: ink, color: Option.Some {{ value: Color {{ rgba: {0x0080FFFF} }} }} }}", line)
check("for the window that asks", portal.last("PickColor")[0] == f"x11:{int(windows()[0]):x}", portal.last("PickColor"))
portal.color = None
check("or none, if the person changes their mind", app.answer("ink", "color", "ink") == "Color { tag: ink, color: Option.None }", app.lines[-1:])
portal.hangs = True
app.ask("color", "ink")
until(lambda: portal.count("PickColor") == 3)
settle(200)
portal.stop()
check("a portal that stops gives none", app.hears("^Failed { tag: ink, why: the desktop's portal stopped"), app.lines[-1:])
check("and without a portal there is no such thing", "no way to pick a color from the screen, reason: Refusal.Unavailable" in app.answer("ink", "color", "ink"), app.lines[-1:])
portal.hangs = False
portal.start()

# --- What plays ---

PLAYER, PLAYER_PATH = "org.mpris.MediaPlayer2.Player", "/org/mpris/MediaPlayer2"


def players():
    names = bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "ListNames", None, None, 0, 3000).unpack()[0]
    return [name for name in names if name.startswith("org.mpris.MediaPlayer2.")]


def playing(wanted):
    return get(player, PLAYER_PATH, PLAYER, wanted)


def press(what):
    app.read = len(app.lines)
    call(player, PLAYER_PATH, PLAYER, what)


check("nothing plays at first", players() == [], players())
heard = []
bus.signal_subscribe(None, "org.freedesktop.DBus.Properties", "PropertiesChanged", PLAYER_PATH, None, 0, lambda *a: heard.append(a[5].unpack()))
line = app.answer("song", "media", "song", "Solstice", "album", "playing", "play", "pause")
check("what plays is told", line == "Done { tag: song }", line)
check("under a name of the app's own", players() == [f"org.mpris.MediaPlayer2.Checks.instance{app.process.pid}"], players())
player = players()[0]
check("with title, artist and album", playing("Metadata") == {"mpris:trackid": PLAYER_PATH + "/Track/current", "xesam:title": "Solstice", "xesam:artist": ["North"], "xesam:album": "Polar"}, playing("Metadata"))
check("its state and its controls", [playing(p) for p in ("PlaybackStatus", "CanPlay", "CanPause", "CanControl", "CanGoNext", "Rate")] == ["Playing", True, True, True, False, 1.0])
root = [get(player, PLAYER_PATH, "org.mpris.MediaPlayer2", p) for p in ("Identity", "DesktopEntry", "CanRaise", "CanQuit", "SupportedUriSchemes")]
check("and the app's name and entry", root == ["Checks & more", ID, True, False, []], root)
press("PlayPause")
check("the one key pauses", app.hears("^MediaPressed") == "MediaPressed { 0: MediaAction.Pause }", app.lines[-1:])
app.answer("song", "media", "song", "Solstice", "album", "paused", "play", "pause")
check("only what changed is told", until(lambda: heard) and heard == [(PLAYER, {"PlaybackStatus": "Paused"}, [])], heard)
press("PlayPause")
check("the same key plays", app.hears("^MediaPressed") == "MediaPressed { 0: MediaAction.Play }", app.lines[-1:])
press("Stop")
press("Next")
settle(200)
check("a control the app does not have does nothing", not any("MediaPressed" in l for l in app.lines[app.read :]), app.lines[app.read :])
heard.clear()
app.answer("song", "media", "song", "Equinox", "playing", "stop")
check("another song takes its place", until(lambda: heard) and heard[0][1] == {"Metadata": {"mpris:trackid": PLAYER_PATH + "/Track/current", "xesam:title": "Equinox", "xesam:artist": ["North"]}, "PlaybackStatus": "Playing", "CanPlay": False, "CanPause": False}, heard)
press("Stop")
check("the stop key stops", app.hears("^MediaPressed") == "MediaPressed { 0: MediaAction.Stop }", app.lines[-1:])
app.answer("song", "media", "song")
check("and nothing is left when nothing plays", until(lambda: players() == []), players())
check("it can start again", app.answer("song", "media", "song", "Solstice", "playing", "pause") == "Done { tag: song }" and len(players()) == 1, players())

# --- What Linux does not have ---

check("there is no sheet for sharing", "reason: Refusal.Unavailable" in app.answer("give", "share", "give", "Hello"), app.lines[-1:])
check("nothing to share makes no sense", "reason: Refusal.Invalid" in app.answer("give", "share", "give", ""), app.lines[-1:])
check("no other device goes on", "reason: Refusal.Unavailable" in app.answer("give", "handoff", "give", "https://example.com"), app.lines[-1:])
check("and the dock takes no menu", "reason: Refusal.Unavailable" in app.answer("give", "dock-menu", "give"), app.lines[-1:])

# --- Files, links and the clipboard ---

opened = f"{HOME}/opened"
os.makedirs(f"{HOME}/bin", exist_ok=True)
open(f"{HOME}/bin/opener", "w").write(f'#!/bin/sh\necho "$@" >> "{opened}"\n')
os.chmod(f"{HOME}/bin/opener", 0o755)
open(f"{data}/applications/opener.desktop", "w").write(
    f"[Desktop Entry]\nType=Application\nName=Opener\nExec={HOME}/bin/opener %U\nMimeType=text/plain;x-scheme-handler/https;inode/directory;\n"
)
with open(f"{config}/mimeapps.list", "a") as out:
    out.write("text/plain=opener.desktop\nx-scheme-handler/https=opener.desktop\ninode/directory=opener.desktop\n")


def was_opened(what):
    return until(lambda: os.path.exists(opened) and what in open(opened).read())


settle(500)
check("a file opens in its app", "Done" in app.answer("open", "open-path", "open", f"{HOME}/plain.txt") and was_opened("plain.txt"), app.lines[-1:])
check("a page opens in the browser", "Done" in app.answer("url", "url", "url", "https://example.com/a?b=c") and was_opened("https://example.com/a?b=c"), app.lines[-1:])
os.remove(opened)
check("also if the core opens it", app.answer("url", "open-url", "url", "https://example.com/core") == "Opened { tag: url, ok: true }" and was_opened("https://example.com/core"), app.lines[-1:])
check("a file that is gone does not", "there is no" in app.answer("open", "open-path", "open", f"{HOME}/gone"), app.lines[-1:])
check("nor what is no URL", "Failed" in app.answer("url", "url", "url", "example"), app.lines[-1:])
os.remove(opened)
for bad in (f"file://{HOME}/plain.txt", "FILE:///bin/true", "javascript:alert(1)", "https://", "https://a b", ""):
    check(f"nor `{bad.replace(HOME, '')}`", "Refusal.Invalid" in app.answer("url", "url", "url", bad), app.lines[-1:])
    check("and the core refuses it too", app.answer("url", "open-url", "url", bad) == "Opened { tag: url, ok: false }", app.lines[-1:])
settle(300)
check("and no app got any of them", not os.path.exists(opened), os.path.exists(opened) and open(opened).read())
check("nor a scheme that nobody opens", "Failed" in app.answer("url", "url", "url", "nobody:x"), app.lines[-1:])
check("the folder opens where no file manager can point", "Done" in app.answer("show", "reveal", "show", f"{HOME}/plain.txt") and was_opened(HOME), app.lines[-1:])
files.start()
app.answer("show", "reveal", "show", f"{HOME}/plain.txt")
check("a file manager points at the file", files.last("ShowItems") and files.last("ShowItems")[0] == [f"file://{HOME}/plain.txt"], files.calls)
shutil.copy(f"{HOME}/plain.txt", f"{HOME}/old.txt")
check("a file goes to the trash", "Done" in app.answer("bin", "trash", "bin", f"{HOME}/old.txt") and not os.path.exists(f"{HOME}/old.txt") and os.path.exists(f"{data}/Trash/files/old.txt"), app.lines[-1:])

check("but none whose name goes on after a zero byte", "Failed" in app.answer("bin", "trash", "bin", f"{HOME}/plain.txt<0>.old") and os.path.exists(f"{HOME}/plain.txt"), app.lines[-1:])
check("an empty clipboard has no text", "None" in app.answer("p", "paste", "p") and "false" in app.answer("p", "has-text", "p"), app.lines[-1:])
check("text is copied", "Done" in app.answer("c", "copy", "c", "plain ü", "<b>bold</b>"), app.lines[-1:])
line = app.answer("p", "paste", "p")
check("and pasted with its HTML", "text: plain ü" in line and "<b>bold</b>" in line, line)
if shutil.which("xclip"):
    out = subprocess.run(["xclip", "-o", "-selection", "clipboard", "-t", "text/html"], capture_output=True, text=True, timeout=5).stdout
    check("another app gets the HTML", out == "<b>bold</b>", out)
    copying = subprocess.Popen(["xclip", "-selection", "clipboard", "-loops", "3"], stdin=subprocess.PIPE)
    copying.communicate("from outside".encode())
    settle(300)
    line = app.answer("p", "paste", "p")
    check("text of another app is pasted", "text: from outside" in line and "html: Option.None" in line, line)
check("an image is copied", "Done" in app.answer("c", "copy-image", "c") and "true" in app.answer("p", "has-image", "p"), app.lines[-1:])
line = app.answer("p", "paste-image", "p")
check("and pasted", "width: 2, height: 2" in line, line[:200])
check("data of the app's own is copied", "Done" in app.answer("c", "copy-data", "c", "application/x-card"), app.lines[-1:])
line = app.answer("p", "paste-data", "p", "application/x-card")
check("and comes back as it was", "kind: application/x-card" in line and re.search(r"\b0\D+1\D+255\b", line), line)
check("with a text for others", "a card" in app.answer("p", "paste", "p"), app.lines[-1:])
check("a kind that is not there is none", "None" in app.answer("p", "paste-data", "p", "application/x-other"), app.lines[-1:])
check("a kind has to be one", "not a MIME type" in app.answer("p", "paste-data", "p", "card"), app.lines[-1:])
check("files are copied", "Done" in app.answer("c", "copy-files", "c", f"{HOME}/a b.note", f"{HOME}/plain.txt"), app.lines[-1:])
line = app.answer("p", "paste-files", "p")
check("and pasted", f"{HOME}/a b.note" in line and "plain.txt" in line, line)
# Against the folder of whoever started the app such a path would name anything.
open(f"{HOME}/rel", "w").write("stays")
for what in ("trash", "open-path", "reveal"):
    got = app.answer("t", what, "t", "rel")
    check(f"`{what}` takes no relative path", "Refusal.Invalid" in got and "not an absolute path" in got and os.path.exists(f"{HOME}/rel"), got)


def trashed_to(path):
    got = app.answer("w2", "trash-where", "w2", path)
    found = re.search(r"paths: \[(.*)\]", got)
    return (found.group(1) if found else None), got


# Twice the same name, so that the second lies under another one.
for n in (1, 2):
    open(f"{HOME}/undo me %41.txt", "w").write(f"take {n}")
    went, got = trashed_to(f"{HOME}/undo me %41.txt")
    check(f"moving to the trash says where the file went, take {n}", went and went.startswith(f"{data}/Trash/files/") and open(went).read() == f"take {n}", got)
os.symlink(f"{HOME}/plain.txt", f"{HOME}/a link")
went, got = trashed_to(f"{HOME}/a link")
check("of a link it is the link that went", went and os.path.islink(went) and os.path.exists(f"{HOME}/plain.txt"), got)
went, got = trashed_to(f"{HOME}/never there")
check("and what is not there went nowhere", went is None and "Refusal.Missing" in got, got)
check("no files are nothing to copy", "no files" in app.answer("c", "copy-files", "c"), app.lines[-1:])
check("but not from a path that is not whole", "not an absolute path" in app.answer("c", "copy-files", "c", "x"), app.lines[-1:])
got = app.answers("long", 3, "long", "long", "40000")
shalom = "\u05e9\u05dc\u05d5\u05dd <b>&amp; \U0001f600" * 40000
check("a very long text in two directions arrives whole", len(got) == 3 and any(shalom in one for one in got) and notices.last("Notify")[3] == shalom, [one[:80] for one in got])
app.ask("autostart", "", "ask")
check("a request without a tag is answered too", app.hears("^Autostart { tag: , on: false, needs_approval: false }"), app.lines[-1:])

# --- Recent files and starting at login ---

line = app.answer("r", "recent", "r", "add", f"{HOME}/plain.txt")
check("a file becomes a recent one", f"{HOME}/plain.txt" in line and "text/plain" in line, line)
recent = f"{data}/recently-used.xbel"
check("which other apps see", until(lambda: os.path.exists(recent) and "Checks &amp; more" in open(recent).read()))
app.answer("r", "recent", "r", "add", f"{HOME}/a b.note")
line = app.answer("r", "recent", "r", "forget", f"{HOME}/plain.txt")
check("one is forgotten", "a b.note" in line and "plain.txt" not in line, line)
# A file that another app used too.
open(f"{HOME}/shared.txt", "w").write("shared")
app.answer("r", "recent", "r", "add", f"{HOME}/shared.txt")
until(lambda: "shared.txt" in open(recent).read())
marks = GLib.BookmarkFile.new()
marks.load_from_file(recent)
marks.add_application(GLib.filename_to_uri(f"{HOME}/shared.txt", None), "Other App", "other %u")
marks.to_file(recent)
settle(2500)
line = app.answer("r", "recent", "r", "clear")
check("then all of the app's own, and another's stays", "shared.txt" in line and "a b.note" not in line, line)
line = app.answer("r", "recent", "r", "forget", f"{HOME}/shared.txt")
check("until the app forgets it by name", "files: []" in line, line)
login_entry = f"{config}/autostart/{ID}.desktop"
os.remove(installed)
shutil.copy(APP, installed)
check("the app starts at login if asked", "on: true" in app.answer("l", "autostart", "l", "on") and os.path.exists(login_entry), app.lines[-1:])
text = open(login_entry).read()
check("the program is the one that an update put there", f"TryExec={installed}\n" in text, text)
check("and says so", "on: true" in app.answer("l", "autostart", "l", "ask"), app.lines[-1:])
check("and stops", "on: false" in app.answer("l", "autostart", "l", "off") and not os.path.exists(login_entry), app.lines[-1:])

# --- Dialogs, with real keys ---


def dialog():
    return until(lambda: len(windows()) == 2 and next(w for w in windows() if w != main_window))


main_window = windows()[0]
app.ask("alert", "q", "Close the note?")
box = dialog()
check("a message box opens", box, windows())
settle(500)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    # No letter of a label is a key: the app wrote an underscore and means one.
    key("alt+c")
    key("Return")
check("Enter takes the preferred button", app.hears(r'^Chosen \{ tag: q, button: Option.Some { value: 2 }, text:  \}'), app.lines[-1:])
app.ask("alert", "q", "Close the note?")
box = dialog()
settle(300)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    key("Escape")
check("Escape takes the one that cancels", app.hears(r'^Chosen \{ tag: q, button: Option.Some { value: 0 }, text:  \}'), app.lines[-1:])
app.ask("odd-alert", "q", "One")
box = dialog()
settle(300)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    key("Escape")
check("a button that is not there is never the answer", app.hears(r'^Chosen \{ tag: q, button: Option.None, text:  \}'), app.lines[-1:])
app.ask("odd-alert", "q")
box = dialog()
settle(300)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    key("Tab", "space")
check("a box without buttons can be closed", app.hears(r'^Chosen \{ tag: q, button: Option.None, text:  \}'), app.lines[-1:])
app.read = len(app.lines)
start = app.read
for title in ("One", "\u05e9\u05dc\u05d5\u05dd " * 200):
    app.ask("alert", "twin", title)
until(lambda: len(windows()) == 3)
settle(500)
for _ in range(2):
    boxes = [w for w in windows() if w != main_window]
    if boxes:
        subprocess.run(["xdotool", "windowfocus", "--sync", boxes[-1]])
        key("Escape")
twins = lambda: [line for line in app.lines[start:] if line.startswith("Chosen { tag: twin,")]
check("two boxes with one tag are both answered", until(lambda: len(twins()) == 2) and len(windows()) == 1, (twins(), windows()))
app.ask("alert", "wait", "One moment")
dialog()
app.ask("close-alert", "wait")
check("the app takes a box back, which is answered first", app.hears(r'^Chosen \{ tag: wait, button: Option.None, text:  \}') and app.hears(r'^Done \{ tag: wait \}') and until(lambda: len(windows()) == 1), (app.lines[-2:], windows()))
app.ask("close-alert", "wait")
check("one that is gone cannot be", app.hears(r'^Failed \{ tag: wait, .*Missing'), app.lines[-1:])
app.ask("pick", "f", "file", HOME)
box = dialog()
settle(800)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    key("Escape")
check("a file dialog that is cancelled gives no files", app.hears(r'^Files \{ tag: f, paths: \[\] \}'), app.lines[-1:])
# Pictures: what is small enough and every program reads stays as it is, the rest is made anew.
subprocess.run([sys.executable, "-c", f"""
import gi
gi.require_version('GdkPixbuf', '2.0')
from gi.repository import GdkPixbuf
p = GdkPixbuf.Pixbuf.new(0, False, 8, 64, 32); p.fill(0x2060ffff)
p.savev({HOME + '/wide.png'!r}, 'png', [], []); p.savev({HOME + '/camera.bmp'!r}, 'bmp', [], [])
"""], check=True)


def picks(path, *how):
    app.ask("pictures", "pp", *how)
    box = dialog()
    settle(800)
    if box:
        subprocess.run(["xdotool", "windowfocus", "--sync", box])
        if path:
            # Pasted at once: typed letter by letter, the dialog completes names in between.
            offer = subprocess.Popen(["xclip", "-selection", "clipboard"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, text=True)
            offer.stdin.write(path)
            offer.stdin.close()
            settle(300)
            key("ctrl+l")
            settle(500)
            key("ctrl+a", "ctrl+v")
            settle(800)
            key("Return")
        else:
            key("Escape")
    return app.hears(r"^(Pictures|Failed) \{ tag: pp\b") or "nothing"


line = picks(f"{HOME}/wide.png", "1")
check("a picture that will do is the person's own file", f"path: {HOME}/wide.png, name: wide.png, mime_type: image/png, width: 64, height: 32" in line, line)
line = picks(f"{HOME}/wide.png", "1", "16")
check("a larger one is made smaller", "name: wide.png, mime_type: image/png, width: 16, height: 8" in line and f"path: {HOME}" not in line, line)
line = picks(f"{HOME}/camera.bmp", "1")
check("one that few programs read becomes a JPEG", "name: camera.jpg, mime_type: image/jpeg, width: 64, height: 32" in line, line)
line = picks(f"{HOME}/plain.txt", "1")
check("what is no picture is told", "Refusal.Invalid" in line, line)
line = picks("", "3")
check("no pictures where the person changes their mind", "Pictures { tag: pp, pictures: [] }" in line, line)

app.ask("pick", "s", "save", HOME)
box = dialog()
settle(800)
if box:
    subprocess.run(["xdotool", "windowfocus", "--sync", box])
    key("alt+i")
    check("a letter of its button does not press it", len(windows()) == 2)
    key("Return")
check("a save dialog gives the suggested name", app.hears(rf'^Files \{{ tag: s, paths: \[{HOME}/new.txt\]'), app.lines[-1:])

# --- The window ---

# A box that loses something, and names no button for Enter.
for buttons, cancel, wanted in ((("Delete", "Keep"), "1", 1), (("Delete", "Keep"), "", 1), (("Keep", "Delete", "Not now"), "2", 2)):
    lost = str(buttons.index("Delete"))
    app.ask("doom", "q", lost, cancel, *buttons)
    box = dialog()
    settle(500)
    if box:
        subprocess.run(["xdotool", "windowfocus", "--sync", box])
        key("Return")
    check(
        f"Enter spares what {buttons} would lose, cancel {cancel or 'none'}",
        app.hears(rf'^Chosen \{{ tag: q, button: Option.Some \{{ value: {wanted} \}}'),
        app.lines[-1:],
    )
    if len(windows()) > 1:
        key("Escape")
        until(lambda: len(windows()) == 1)

app.answer("w", "hide", "w")
check("the window hides", until(lambda: not windows()), windows())
app.ask("show", "w")
check("and comes back", until(lambda: len(windows()) == 1), windows())
app.ask("resize")
kept = f"{data}/{ID}/window.json"
check("its new size is kept", until(lambda: os.path.exists(kept) and '"width":500' in open(kept).read()), os.path.exists(kept) and open(kept).read())
app.answer("late", "notify", "late", "One more")
app.ask("alert", "q", "Close the note?")
dialog()
app.ask("quit")
check("the app ends", until(lambda: app.process.poll() is not None) and app.process.returncode == 0, app.process.returncode)
app = App()
until(windows)
settle(500)
size = subprocess.run(["xdotool", "getwindowgeometry", windows()[0]], capture_output=True, text=True).stdout
check("the next window has the size of the last", "500x420" in size, size)
check("and is the first one again", app.process.poll() is None)
app.ask("at-once", "r", "recent-quit", f"{HOME}/plain.txt")
until(lambda: app.process.poll() is not None)
check("a file that was opened last before the end is a recent one", f"file://{HOME}/plain.txt" in open(recent).read(), open(recent).read())

# --- What a program around the app does itself ---

app = App("--own")
until(windows)
settle(500)
check("a program around the app shares", app.answer("give", "share", "give", "Hello") == "ShareEnded { tag: give, shared: true, with: Own }", app.lines[-1:])
check("and picks files", (app.ask("pick", "own", "file", HOME), app.hears("^Files"))[1] == "Files { tag: own, paths: [/library/a.txt] }", app.lines[-1:])
check("but not what makes no sense", "reason: Refusal.Invalid" in app.answer("give", "share", "give", ""), app.lines[-1:])
check("the rest is the desktop's", "Done" in app.answer("n", "notify", "n", "Still here"), app.lines[-1:])
if os.path.exists(opened):
    os.remove(opened)
app.ask("open-url", "url", "https://own.example/page")
check("it opens a link of the window too", app.hears("^Link { 0: https://own.example/page }"), app.lines[-2:])
settle(300)
check("and the desktop does not", not os.path.exists(opened), os.path.exists(opened) and open(opened).read())
app.ask("open-url", "url", "https://example.com/other")
check("other links are the desktop's", was_opened("https://example.com/other"))
app.ask("quit")
until(lambda: app.process.poll() is not None)

app = App("--working-own")
until(windows)
settle(500)
check("it can be around an app that works in the background", app.answer("give", "share", "give", "Hello") == "ShareEnded { tag: give, shared: true, with: Own }", app.lines[-1:])
app.ask("work", "20")
check("whose work goes on", until(lambda: notices.last("Notify")[3] == "Counted to 20"), notices.last("Notify"))
app.ask("quit")
until(lambda: app.process.poll() is not None)

count = portal.count("PickColor")
app = App("--around")
until(windows)
settle(500)
check("one in C picks colors", app.answer("ink", "color", "ink") == f"Color {{ tag: ink, color: Option.Some {{ value: Color {{ rgba: {0x00FF00FF} }} }} }}", app.lines[-2:])
check("and the desktop is not asked", portal.count("PickColor") == count, portal.calls[-1:])
check("a shared text comes in", app.hears("^Shared { 0: SharedText { text: Look, subject: At } }"), app.lines[-1:])
os.remove(opened)
check("it opens links", app.answer("url", "url", "url", "https://example.com/a") == "Done { tag: url }", app.lines[-1:])
app.ask("open-url", "url", "https://example.com/b")
settle(400)
check("those of the window without a word to the app", not os.path.exists(opened) and [line for line in app.lines[app.read :] if "Done" in line] == [], app.lines[app.read :])
app.ask("quit")
until(lambda: app.process.poll() is not None)

# --- An app that is written wrongly, and one that ends early ---

os.remove(f"{data}/applications/{ID}.desktop")
app = App("--wrong", "a b.note")
until(windows)
check("a scheme that is none is told", app.hears("^Failed { tag: links, why: `mail to` is not a URL scheme.*Refusal.Invalid"), app.lines)
check("but a file still opens", app.hears("^Open { 0: .*/a b.note }"), app.lines)
entry_now = f"{data}/applications/{ID}.desktop"
check("and the desktop hears of its kinds of files", until(lambda: os.path.exists(entry_now)) and "MimeType=text/x-note;\n" in open(entry_now).read(), os.path.exists(entry_now) and open(entry_now).read())
check("and nothing of the links", os.path.exists(entry_now) and "mail to" not in open(entry_now).read())
app.ask("quit")
until(lambda: app.process.poll() is not None)
app = App()
until(windows)
settle(500)
app.ask("pick", "f", "file", HOME, "then", "url", "u", "https://example.com/late", "then", "alert", "q", "Close?", "then", "quit")
check("an app can end while a dialog and a link are on their way", until(lambda: app.process.poll() is not None) and app.process.returncode == 0, app.process.returncode)

# --- An app that starts hidden ---

app = App("--hidden")
until(lambda: app.window)
settle(1500)
check("an app can start without its window", not windows() and "visible: false" in app.window[-1], (windows(), app.window))
app.answer("n", "notify", "n", "Working")
check("and work so", notices.last("Notify")[3] == "Working", notices.last("Notify"))
app.answer("w", "show", "w")
check("until it shows it", until(lambda: len(windows()) == 1) and until(lambda: "visible: true" in app.window[-1]), app.window[-1:])
size = subprocess.run(["xdotool", "getwindowgeometry", windows()[0]], capture_output=True, text=True).stdout
check("in its size", "500x420" in size, size)
app.ask("quit")
until(lambda: app.process.poll() is not None)

app = App("--working")
until(windows)
settle(500)
app.ask("work", "50")
check("work on another thread and the desktop go together", until(lambda: notices.last("Notify")[3] == "Counted to 50"), notices.last("Notify"))
app.ask("quit", "badly")
check("and such an app ends too, with its own code", until(lambda: app.process.poll() is not None) and app.process.returncode == 3, app.process.returncode)

# --- An id with a part that starts with a digit, which the bus does not take as it is ---

app = App("--digits")
until(lambda: windows("org.example.2048"))
settle(500)
again = app.ask("--digits", "checks://digits")
check("such an app runs once all the same", again == 0 and app.hears("^Link { 0: checks://digits }") and len(windows("org.example.2048")) == 1, (again, app.lines[app.read :], windows("org.example.2048")))
app.ask("quit", "", "--digits")
check("and ends", until(lambda: app.process.poll() is not None), app.process.poll())

# --- Menu items that the system carries out by their role ---

app = App()
until(windows)
settle(500)
app.ask("field", "carried over")
settle(500)
key("Tab")
settle(200)


def perform(role):
    return app.answer("p", "perform", "p", role)


got = [perform("selectAll"), perform("copy")]
line = app.answer("v", "paste", "v")
check("`Copy` copies what is selected in the focused field", got == ["Done { tag: p }"] * 2 and "carried over" in line, (got, line))
got = [perform("cut")]
line = app.answer("v", "paste", "v")
check("`Cut` takes it out", got == ["Done { tag: p }"] and "Field { 0:  }" in app.lines and "carried over" in line, (got, line, app.lines[-6:]))
app.read = len(app.lines)
got = [perform("paste")]
check("`Paste` puts it back", got == ["Done { tag: p }"] and app.hears("^Field { 0: carried over }"), (got, app.lines[-6:]))
check("`About` is still not there", "Refusal.Unavailable" in perform("about"), app.lines[-1:])
app.ask("unsaved", "on")
settle(300)
app.ask("perform", "p", "close")
check("`Close` closes the window as its owner does", app.hears("^MayEnd { why: Leave.Window }"), app.lines[app.read :])
app.ask("quit")
until(lambda: app.process.poll() is not None)

watcher.start()
for role in ("Quit",):
    app = App()
    until(windows)
    settle(300)
    app.answer("tray", "tray", "tray", "mail-unread", "")
    item = watcher.last("RegisterStatusNotifierItem")[0]
    _, root = layout()
    number = next(child[0] for child in root[2] if child[1].get("label") == role)
    app.read = len(app.lines)
    call(item, "/MenuBar", MENU, "Event", GLib.Variant("(isvu)", (number, "clicked", GLib.Variant("s", ""), 0)))
    check(f"choosing `{role}` in the tray is heard", app.hears(r"^MenuChosen .*Quit"), app.lines[app.read :])
    check("and the app quits", until(lambda: app.process.poll() is not None) and app.process.returncode == 0 and app.lines[-1:] == ["Quitting"], (app.process.poll(), app.lines[-3:]))
watcher.stop()

# --- The window, with a window manager, and the displays ---


def state():
    """What the app heard last of its window, as text."""
    return app.window[-1] if app.window else ""


def told(*parts):
    """Whether the app hears of a window that has all of `parts`."""
    return until(lambda: all(part in state() for part in parts), 4)


def edges():
    """How far the frame around the window goes beyond it: left, right, top, bottom."""
    out = subprocess.run(["xprop", "-id", windows()[0], "_NET_FRAME_EXTENTS"], capture_output=True, text=True).stdout
    return [int(n) for n in re.findall(r"\d+", out)] or [0, 0, 0, 0]


def place():
    """Where the window is, with its title bar, and its size without."""
    if not windows():
        return None
    out = subprocess.run(["xwininfo", "-id", windows()[0]], capture_output=True, text=True).stdout
    x, y, w, h = (int(re.search(rf"{name}: +(-?\d+)", out)[1]) for name in ("Absolute upper-left X", "Absolute upper-left Y", "Width", "Height"))
    left, _, top, _ = edges()
    return x - left, y - top, w, h


if shutil.which("openbox") and shutil.which("xwininfo"):
    manager = subprocess.Popen(["openbox", "--sm-disable"], stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    settle(1000)
    os.remove(kept)
    app = App()
    until(windows)
    settle(1000)
    check("the app hears of its window", told("visible: true", "focused: true", "minimized: false", "mode: WindowMode.Normal", "width: 420", "height: 360"), state())
    shown_at = place()
    left, right, top, bottom = edges()
    wide, high = left + right, top + bottom
    check("and where it is", told(f"frame: Option.Some {{ value: Rect {{ x: {shown_at[0]}, y: {shown_at[1]}, w: {420 + wide}, h: {360 + high}"), (shown_at, state()))
    check("and of the display", re.search(r"^Event.Displays { 0: \[Display { id: .+ bounds: Rect { x: 0, y: 0, w: 1000, h: 800 }, work: Rect { x: 0, y: 0, w: 1000, h: 800 }, main: true, scale: 1,", app.displays[-1]), app.displays)
    check("it is put into a place", "Done" in app.answer("w", "window", "w", "bounds", "200", "150", "500", "300") and until(lambda: place() == (200, 150, 500, 300)), (place(), state()))
    check("and says so when it rests", told("width: 500", "height: 300", "x: Option.Some { value: 200 }", "y: Option.Some { value: 150 }", f"w: {500 + wide}, h: {300 + high}"), state())
    app.answer("w", "window", "w", "bounds", "", "160")
    check("what is not given stays", until(lambda: place() == (200, 160, 500, 300)), place())
    app.answer("w", "window", "w", "bounds", "", "", "520")
    check("also when only a size is", until(lambda: place() == (200, 160, 520, 300)), place())
    check("nor the middle of a display that is not there", "Refusal.Missing" in app.answer("w", "window", "w", "center", "nowhere") and place() == (200, 160, 520, 300), app.lines[-1:])
    check("no window is as wide as nothing", "Refusal.Invalid" in app.answer("w", "window", "w", "bounds", "", "", "0"), app.lines[-1:])
    middle = ((1000 - 520 - wide + 1) // 2, (800 - 300 - high + 1) // 2, 520, 300)
    check("it goes to the middle", "Done" in app.answer("w", "window", "w", "center") and until(lambda: place() == middle), (place(), middle))
    told(f"x: Option.Some {{ value: {middle[0]} }}")
    check("it fills the screen", "Done" in app.answer("w", "window", "w", "maximized") and told("mode: WindowMode.Maximized", "w: 1000, h: 800"), state())
    check("and keeps where it goes back to", f"width: 520, height: 300, x: Option.Some {{ value: {middle[0]} }}, y: Option.Some {{ value: {middle[1]} }}" in state(), state())
    count = len(app.window)
    app.answer("w", "window", "w", "maximized")
    settle(500)
    check("asked for twice it is not turned around", len(app.window) == count and "Maximized" in state(), app.window[count:])
    app.answer("w", "window", "w", "full-screen")
    check("full screen is another mode", told("mode: WindowMode.FullScreen"), state())
    app.answer("w", "window", "w", "normal")
    check("and it goes back", told("mode: WindowMode.Normal") and until(lambda: place() == middle), (place(), state()))
    app.answer("w", "window", "w", "maximized")
    told("mode: WindowMode.Maximized")
    app.answer("w", "window", "w", "minimize")
    check("it is put away", told("minimized: true", "visible: false", "mode: WindowMode.Maximized"), state())
    app.answer("w", "window", "w", "restore")
    check("and comes back in the mode it had", told("minimized: false", "visible: true", "focused: true", "mode: WindowMode.Maximized"), state())
    app.answer("w", "put", "w", "400", "200", "30", "40")
    check("a kept placement is given back", told("mode: WindowMode.Normal", "width: 400, height: 200, x: Option.Some { value: 30 }, y: Option.Some { value: 40 }", f"w: {400 + wide}, h: {200 + high}") and place() == (30, 40, 400, 200), (place(), state()))
    app.answer("w", "put", "w", "400", "200", "5000", "40", "maximized")
    check("fitted to the displays there are", told("mode: WindowMode.Maximized", "width: 400, height: 200, x: Option.Some { value: 300 }, y: Option.Some { value: 300 }"), state())
    app.answer("w", "window", "w", "normal")
    told("mode: WindowMode.Normal")
    back = lambda w, h, x, y: f"width: {w}, height: {h}, x: Option.Some {{ value: {x} }}, y: Option.Some {{ value: {y} }}"
    app.answer("w", "window", "w", "maximized", "then", "window", "w", "bounds", "70", "80", "410", "260")
    check("a place takes a window out of the mode that fills the screen", told("mode: WindowMode.Normal", back(410, 260, 70, 80)) and until(lambda: place() == (70, 80, 410, 260)), (place(), state()))
    app.answer("w", "window", "w", "full-screen")
    told("mode: WindowMode.FullScreen")
    app.answer("w", "window", "w", "center")
    middle = ((1000 - 410 - wide + 1) // 2, (800 - 260 - high + 1) // 2)
    check("the middle too", told("mode: WindowMode.Normal", back(410, 260, *middle)) and until(lambda: place() == (*middle, 410, 260)), (place(), state()))
    app.answer("w", "window", "w", "maximized")
    told("mode: WindowMode.Maximized")
    app.answer("w", "window", "w", "normal", "then", "window", "w", "bounds", "90", "100", "420", "270")
    check("a mode and a place in one go", told("mode: WindowMode.Normal", back(420, 270, 90, 100)) and until(lambda: place() == (90, 100, 420, 270)), (place(), state()))
    app.answer("w", "window", "w", "maximized")
    told("mode: WindowMode.Maximized")
    app.answer("w", "put", "w", "450", "280", "30", "40", "then", "window", "w", "bounds", "", "45", "440", "then", "window", "w", "full-screen")
    check("what follows a placement counts too", told("mode: WindowMode.FullScreen", back(440, 280, 30, 45)), state())
    app.answer("w", "window", "w", "normal")
    check("and is what the window goes back to", until(lambda: place() == (30, 45, 440, 280)), (place(), state()))
    app.answer("w", "window", "w", "minimize", "then", "window", "w", "bounds", "44", "55", "310", "210")
    told("minimized: true", back(310, 210, 44, 55))
    app.answer("w", "window", "w", "restore")
    check("one that is put away can be moved", until(lambda: place() == (44, 55, 310, 210)), (place(), state()))
    app.answer("w", "hide", "w", "then", "window", "w", "bounds", "144", "155")
    check("and a hidden one, which has no keyboard", told("visible: false, focused: false", back(310, 210, 144, 155)), state())
    app.answer("w", "show", "w")
    check("so it shows there", told("visible: true") and until(lambda: place() == (144, 155, 310, 210)), (place(), state()))
    app.answer("w", "put", "w", "400", "200", "30", "40")
    told(back(400, 200, 30, 40))
    subprocess.run(["xdotool", "windowmove", windows()[0], "70", "90"])
    check("a move by the person is heard", told("x: Option.Some { value: 70 }, y: Option.Some { value: 90 }", "w: "), state())
    app.answer("w", "hide", "w")
    check("a hidden window is not visible", told("visible: false", "minimized: false", "frame: Option.None"), state())
    app.answer("w", "show", "w")
    check("and is again", told("visible: true"), state())
    # A panel at the top, as the window manager tells of it.
    count = len(app.displays)
    subprocess.run(["xprop", "-root", "-f", "_NET_WORKAREA", "32c", "-set", "_NET_WORKAREA", "0, 30, 1000, 770"])
    check("a panel that takes a part of the screen is heard of", until(lambda: len(app.displays) > count) and "work: Rect { x: 0, y: 30, w: 1000, h: 770 }" in app.displays[-1], app.displays[-1])
    app.answer("w", "window", "w", "center")
    middle = ((1000 - 400 - wide + 1) // 2, 30 + (770 - 200 - high + 1) // 2, 400, 200)
    check("the middle is that of the rest", until(lambda: place() == middle), (place(), middle))
    subprocess.run(["xprop", "-root", "-f", "_NET_WORKAREA", "32c", "-set", "_NET_WORKAREA", "0, 0, 1000, 800"])
    app.answer("w", "window", "w", "bounds", "111", "122", "500", "420")
    told("x: Option.Some { value: 111 }", "width: 500")
    app.ask("quit")
    until(lambda: app.process.poll() is not None)
    app = App()
    until(windows)
    check("the next window comes back in its place", until(lambda: place() == (111, 122, 500, 420)), place())
    settle(300)
    check("which the app hears", told("x: Option.Some { value: 111 }, y: Option.Some { value: 122 }"), state())
    app.ask("quit")
    until(lambda: app.process.poll() is not None)
    # The title bar inside of the window, as GTK has it on Wayland.
    os.environ["GTK_CSD"] = "1"
    for turn in ("again", "and again"):
        app = App()
        until(windows)
        settle(500)
        check(f"a title bar of GTK's own is not taken for a part of the app's size, {turn}", told("visible: true", back(500, 420, 111, 122)), state())
        app.ask("quit")
        until(lambda: app.process.poll() is not None)
        check("nor kept as one", '"height":420.0,"x":111.0,"y":122.0' in open(kept).read(), open(kept).read())
    app = App()
    until(windows)
    app.answer("w", "window", "w", "full-screen")
    check("full screen keeps the size without it", told("mode: WindowMode.FullScreen", back(500, 420, 111, 122)), state())
    app.answer("w", "window", "w", "normal")
    app.answer("w", "window", "w", "bounds", "30", "40", "400", "300")
    check("and so does a new size", told("mode: WindowMode.Normal", back(400, 300, 30, 40)), state())
    app.ask("quit")
    until(lambda: app.process.poll() is not None)
    # Hyprland calls every window maximized, so there the flag says nothing, to the window's own host neither.
    for hyprland, said in ((False, "true"), (True, "false")):
        if hyprland:
            os.environ["HYPRLAND_INSTANCE_SIGNATURE"] = "check"
        app = App()
        until(windows)
        settle(500)
        app.ask("window", "w", "maximized")
        settle(700)
        app.ask("frame")
        check(f"a window the desktop calls maximized is one: {said}", app.hears(rf"^Frame \{{ maximized: {said} \}}"), app.lines[-3:])
        app.ask("window", "w", "normal")
        settle(300)
        app.ask("quit")
        until(lambda: app.process.poll() is not None)
    del os.environ["HYPRLAND_INSTANCE_SIGNATURE"]
    del os.environ["GTK_CSD"]
    manager.terminate()
    manager.wait()
else:
    print("left out: the window's place and mode, which need openbox and xwininfo")

# --- The end of the session ---


def ended(app):
    """The code that it ended with, or None."""
    until(lambda: app.process.poll() is not None)
    settle(100)
    return app.process.poll()


CLIENT = "/org/gnome/SessionManager/Client1"
session = Service(
    "org.gnome.SessionManager",
    "/org/gnome/SessionManager",
    '<interface name="org.gnome.SessionManager">'
    + method("RegisterClient", ["s", "s"], ["o"])
    + method("UnregisterClient", ["o"])
    + method("Inhibit", ["s", "u", "s", "u"], ["u"])
    + method("Uninhibit", ["u"])
    + "</interface>",
    {"RegisterClient": GLib.Variant("(o)", (CLIENT,)), "Inhibit": GLib.Variant("(u)", (5,))},
)
client = Service(
    "org.gnome.SessionManager",
    CLIENT,
    '<interface name="org.gnome.SessionManager.ClientPrivate">' + method("EndSessionResponse", ["b", "s"]) + "</interface>",
    {},
)
session.start()


def begins():
    session.calls.clear()
    client.calls.clear()
    new = App()
    until(lambda: windows() and session.last("RegisterClient"))
    check("the app joins the session under its id", (session.last("RegisterClient") or [""])[0] == ID, session.calls)
    settle(300)
    return new


app = begins()
client.signal("QueryEndSession", GLib.Variant("(u)", (0,)))
check("an app with nothing to lose lets the session end", until(lambda: client.last("EndSessionResponse")) == (True, ""), client.calls)
settle(300)
check("but goes on until it does", app.process.poll() is None and not session.count("Inhibit"), session.calls)
client.signal("CancelEndSession", None)
client.signal("EndSession", GLib.Variant("(u)", (0,)))
check("then it saves and ends", ended(app) == 0 and app.lines[-1:] == ["Quitting"], app.lines[-3:])

app = begins()
app.ask("unsaved", "on")
settle(300)
client.signal("QueryEndSession", GLib.Variant("(u)", (0,)))
check("an app with something to lose asks", app.hears("^MayEnd { why: Leave.Logout }"), app.lines[-3:])
check("while the session waits for it", until(lambda: session.last("Inhibit")) == (ID, 0, "Finishing before it quits", 1), session.calls)
app.ask("stay")
settle(300)
check("it may say no", app.process.poll() is None and not session.count("Uninhibit"), session.calls)
client.signal("CancelEndSession", None)
check("which is over with the question", until(lambda: session.last("Uninhibit")) == (5,), session.calls)
client.signal("QueryEndSession", GLib.Variant("(u)", (0,)))
until(lambda: session.count("Inhibit") == 2)
app.ask("quit")
check("or save and end", ended(app) == 0 and app.lines[-1:] == ["Quitting"] and session.count("Uninhibit") == 2, (app.lines[-3:], session.calls))

app = begins()
app.ask("unsaved", "on")
settle(300)
app.process.terminate()
check("SIGTERM asks as well", app.hears("^MayEnd { why: Leave.Terminate }"), app.lines[-3:])
app.process.terminate()
check("and does not ask twice", ended(app) == -15, app.process.poll())
session.stop()

check("nothing went wrong inside", not trouble, trouble)
print(f"{passed} passed, {failed} failed")
sys.exit(failed > 0)
