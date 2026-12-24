"""Uses apps from outside: the way a screen reader does, through AT-SPI, and with real keys and a real pointer,
looking at the result through AT-SPI again.

    dbus-run-session -- xvfb-run -a python3 checks/access.py [--tree] TASKS CHECKS [GALLERY [PAGE...]]

TASKS is the program of examples/tasks, CHECKS the one of `checks`, whose app `checks access` has buttons in a button and
views that are only decoration. Of every page of GALLERY, the program of examples/gallery, it looks at what a screen
reader is told: whatever can be used needs a name. Needs python3-gi, gir1.2-atspi-2.0, at-spi2-core and xdotool.
"""

import contextlib
import pathlib
import re
import subprocess
import sys
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

passed = failed = 0


def check(name, ok, got=""):
    global passed, failed
    print(("ok    " if ok else "FAIL  ") + name + ("" if ok else f"\n  got  {got}"))
    passed += bool(ok)
    failed += not ok


def settle(ms=150):
    """Lets the app and the bus work for a moment."""
    loop = GLib.MainLoop()
    GLib.timeout_add(ms, loop.quit)
    loop.run()


def children(node):
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        if child is not None:
            yield child


def walk(node, depth=0):
    yield depth, node
    for child in children(node):
        yield from walk(child, depth + 1)


STATES = ["CHECKED", "FOCUSED", "ENABLED", "SENSITIVE", "SHOWING", "EXPANDED", "SELECTED", "EDITABLE", "MODAL", "CHECKABLE"]


def states(node):
    has = node.get_state_set()
    return {s for s in STATES if has.contains(getattr(Atspi.StateType, s))}


def role(node):
    """Newer versions say "button" for what was a "push button"."""
    return node.get_role_name().removeprefix("push ")


def describe(node):
    return f"{role(node)} {node.get_name()!r} {node.get_description()!r} {sorted(states(node))}"


def find(app, kind, name=None, wait=3.0):
    """The first view with this role and name, once there is one."""
    end = time.monotonic() + wait
    while True:
        for _, node in walk(app):
            if role(node) == kind and (name is None or node.get_name() == name):
                return node
        if time.monotonic() > end:
            return None
        settle(50)


def act(node):
    """What a screen reader does to press something."""
    if node.get_n_actions() == 0:
        check(f"{describe(node)} can be pressed", False, "no action")
        return False
    return node.do_action(0)


def tree(app):
    if "--tree" in sys.argv:
        for depth, node in walk(app):
            print("  " * depth + describe(node))


def screen_reader(app):
    heard = []
    listener = Atspi.EventListener.new(lambda e: heard.append(e.any_data))
    listener.register("object:announcement")
    check("the app has a name", app.get_name() == "tasks", app.get_name())
    check("the window has its title", find(app, "frame", "Tasks") is not None)
    check("a text is a label with its words", find(app, "label", "Nothing to do") is not None)
    add = find(app, "button", "Add")
    check("a view that is drawn by the app is a button with a name", add is not None)
    check("which says that it is disabled", add is not None and "SENSITIVE" not in states(add), add and states(add))
    field = find(app, "text", "What needs doing?")
    check("a field without a label is named after its hint", field is not None)
    if field is None or add is None:
        return
    check("a field can be edited", "EDITABLE" in states(field), states(field))
    try:
        field.grab_focus()
        settle()
        check("and takes the focus", "FOCUSED" in states(field), states(field))
    except GLib.GError:
        print("      this version of GTK does not let a screen reader move the focus")
    field.insert_text(0, "Buy milk", 8)
    settle(300)
    check("a text that is put in reaches the app", "SENSITIVE" in states(add), states(add))
    act(add)
    box = find(app, "check box", "Buy milk")
    check("a press on the button reaches the app, which adds a checkbox with a name", box is not None)
    if box is None:
        return
    check("the field is empty again", text_of(field) == "", text_of(field))
    check("a new task is not checked", "CHECKED" not in states(box), states(box))
    act(box)
    settle(300)
    check("a press on the checkbox checks it", "CHECKED" in states(box), states(box))
    check("and the app counts it", find(app, "label", "0 open") is not None)
    check("which is read out", "0 open" in heard, heard)
    act(find(app, "button", "More"))
    delete = find(app, "menu item", "Delete")
    check("a press on the menu button opens the menu", delete is not None)
    if delete is None:
        return
    around = delete.get_parent()
    while around is not None and around.get_role_name() in ("panel", "scroll pane"):
        around = around.get_parent()
    check("which is in a menu", around is not None and around.get_role_name() == "menu", around and around.get_role_name())
    tree(app)
    act(delete)
    check("and one on its entry removes the task", find(app, "label", "Nothing to do") is not None)
    check("which is gone here as well", find(app, "check box", "Buy milk", 0) is None)
    hide = next((n for _, n in walk(app) if n.get_name() == "Hide done" and n.get_role_name() != "label"), None)
    check("the switch has a name and is off", hide is not None and "CHECKED" not in states(hide), hide and describe(hide))
    act(hide)
    settle(300)
    check("a press turns it on", hide is not None and "CHECKED" in states(hide), hide and describe(hide))
    act(hide)
    settle(300)
    listener.deregister("object:announcement")


def xdo(*args):
    subprocess.run(["xdotool", *args], check=True, stdout=subprocess.DEVNULL)
    settle(250)


def at_middle(window, node):
    """Moves the pointer onto a view."""
    box = node.get_extents(Atspi.CoordType.WINDOW)
    xdo("mousemove", "--window", window, str(box.x + box.width // 2), str(box.y + box.height // 2))


def text_of(field):
    return Atspi.Text.get_text(field, 0, Atspi.Text.get_character_count(field))


def window_called(title):
    return subprocess.run(["xdotool", "search", "--name", f"^{title}$"], capture_output=True, text=True).stdout.split()[-1]


def keys_and_pointer(app):
    window = window_called("Tasks")
    xdo("windowfocus", window)
    field = find(app, "text", "What needs doing?")
    at_middle(window, field)
    xdo("click", "1")
    check("a click gives a field the focus", "FOCUSED" in states(field), states(field))
    xdo("type", "Walk")
    check("keys go into it", text_of(field) == "Walk", text_of(field))
    # GTK's own input method: Ctrl+Shift+U, a number, and a space.
    xdo("key", "ctrl+shift+u")
    xdo("type", "e9")
    at_middle(window, find(app, "button", "Add"))
    check("while a character is composed the app does not see it", text_of(field) == "Walk", text_of(field))
    xdo("key", "space")
    check("until it is done", text_of(field) == "Walk\u00e9", text_of(field))
    xdo("key", "BackSpace")
    xdo("key", "Return")
    box = find(app, "check box", "Walk")
    check("Enter sends the field", box is not None and text_of(field) == "")
    xdo("type", "Rest")
    xdo("key", "Tab")
    add = find(app, "button", "Add")
    check("Tab goes to the button", "FOCUSED" in states(add), states(add))
    xdo("key", "space")
    check("where the space bar presses", find(app, "check box", "Rest") is not None)
    check("after which the app puts the focus back", "FOCUSED" in states(field), states(field))
    if box is None:
        return
    at_middle(window, box)
    xdo("click", "1")
    check("a click checks a box", "CHECKED" in states(box), states(box))
    more = find(app, "button", "More")
    at_middle(window, more)
    xdo("click", "1")
    check("a click opens the menu", find(app, "menu item", "Delete") is not None)
    menu, first = find(app, "menu"), find(app, "menu item", "Move to top")
    check("which has the focus", menu is not None and "FOCUSED" in states(menu), menu and states(menu))
    xdo("key", "Down")
    check("and gives it to its first item with a key", first is not None and "FOCUSED" in states(first), first and states(first))
    xdo("key", "Escape")
    check("Escape closes it", find(app, "menu item", "Delete", 0) is None)
    check("and gives the focus back", "FOCUSED" in states(more), states(more))
    xdo("click", "1")
    at_middle(window, box)
    xdo("click", "1")
    check("a click beside it closes it as well", find(app, "menu item", "Delete", 0) is None)
    check("and does nothing else", "CHECKED" in states(box), states(box))
    # The app draws anew at each press, and the release comes at once.
    lost = 0
    for _ in range(20):
        at_middle(window, box)
        xdo("click", "1")
        at_middle(window, more)
        xdo("click", "1")
        lost += find(app, "menu item", "Delete", 1) is None
        xdo("key", "Escape")
    check("no quick click is lost", lost == 0, f"{lost} of 20")
    check("nor one on a box", "CHECKED" in states(box), states(box))


def rows_and_decoration(app):
    row, remove = find(app, "button", "Open Autumn"), find(app, "button", "Remove Autumn")
    check("a row that can be pressed is a button", row is not None)
    check("and so is the one in it", remove is not None)
    if row is None or remove is None:
        return
    check("which is told as a part of the row", remove.get_parent() == row, describe(remove.get_parent()))
    act(remove)
    check("a press on the inner one is only for that one", find(app, "frame", "Removed Autumn") is not None)
    act(row)
    check("and the row still takes its own", find(app, "frame", "Opened Autumn") is not None)
    window = window_called("Opened Autumn")
    at_middle(window, find(app, "button", "Remove Spring"))
    xdo("click", "1")
    check("the pointer reaches the inner one", find(app, "frame", "Removed Spring") is not None)
    for _ in range(3):
        if remove.get_state_set().contains(Atspi.StateType.FOCUSED):
            break
        xdo("key", "--window", window_called("Removed Spring"), "Tab")
    check("and so does Tab", "FOCUSED" in states(remove), states(remove))
    xdo("key", "space")
    check("where the space bar presses only it", find(app, "frame", "Removed Autumn") is not None)
    tree(app)
    told = [describe(n) for _, n in walk(app) if n.get_name() in ("* * *", "Nobody is told of this", "Ghost")]
    check("nothing within a hidden view is told", not told, told)


# What a user does something with, as GTK calls it.
CONTROLS = {
    "button", "toggle button", "check box", "radio button", "switch", "slider", "spin button", "text", "password text", "entry", "combo box",
    "link", "menu item", "check menu item", "radio menu item", "page tab", "list item", "tree item", "table cell",
}


def told_of_page(app):
    """What a screen reader could not say anything useful about."""
    settle(700)
    nameless, seen = [], 0
    for _, node in walk(app):
        if role(node) not in CONTROLS or not node.get_state_set().contains(Atspi.StateType.SHOWING):
            continue
        seen += 1
        # A cell and an item are read with the texts inside.
        inside = any(n.get_name() for depth, n in walk(node) if depth)
        if not node.get_name() and not (inside and role(node) in ("table cell", "list item", "tree item")):
            nameless.append(describe(node))
    tree(app)
    return nameless, seen


def pages(gallery, wanted):
    """Opens each page of the gallery in turn."""
    here = pathlib.Path(__file__).resolve().parent.parent / "examples/gallery"
    names = wanted or [f.stem for f in sorted(here.glob("*.blood")) if f.stem not in ("package", "main", "parts") and not f.stem.endswith("_tests")]
    for name in names:
        with running([gallery, name], f"the page {name}") as app:
            if app is not None:
                nameless, seen = told_of_page(app)
                check(f"{name}: all of {seen} controls have a name", seen > 0 and not nameless, "\n       ".join(nameless[:8]))


@contextlib.contextmanager
def running(command, name):
    """Runs a program, waits until it is on the accessibility bus, and looks at what it complained about."""
    process = subprocess.Popen(command, stderr=subprocess.PIPE, text=True)
    try:
        app, end = None, time.monotonic() + 20
        while app is None and time.monotonic() < end and process.poll() is None:
            settle(100)
            app = next((a for a in children(Atspi.get_desktop(0)) if a.get_process_id() == process.pid), None)
        if app is None:
            check(f"{name} is on the accessibility bus", False)
        settle(500)
        yield app
        check(f"{name} is still there", process.poll() is None)
    finally:
        process.terminate()
        said = process.communicate()[1]
    complaints = re.findall(r".*(?:Gtk|GLib|GObject|Gdk|Pango)[\w-]*-(?:WARNING|CRITICAL).*", said)
    if complaints:
        check(f"GTK had nothing to complain about in {name}", False, "\n       ".join(complaints[:5]))


def main():
    programs = [a for a in sys.argv[1:] if a != "--tree"]
    if len(programs) < 2:
        print(__doc__)
        return 2
    Atspi.init()
    with running([programs[0]], "the task list") as app:
        if app is not None:
            tree(app)
            screen_reader(app)
            if find(app, "text", "What needs doing?", 0) is not None:
                keys_and_pointer(app)
    with running([programs[1], "access"], "the list of reports") as app:
        if app is not None:
            rows_and_decoration(app)
    if len(programs) > 2:
        pages(programs[2], programs[3:])
    print(f"{passed} ok, {failed} failed")
    return 1 if failed else 0


sys.exit(main())
