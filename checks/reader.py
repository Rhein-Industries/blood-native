"""Looks at the views of checks/reader.h through AT-SPI, as a screen reader does, and at what it is told to say.

Needs what checks/access.py needs. checks/host.sh runs it as
    dbus-run-session -- xvfb-run -a python3 checks/reader.py PATH-TO-AROUND
"""

import re
import subprocess
import sys
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

failed = 0


def check(name, ok, got=""):
    global failed
    print(("ok    " if ok else "FAIL  ") + name + ("" if ok else f"\n  got  {got}"), flush=True)
    failed += not ok


def settle(ms=150):
    loop = GLib.MainLoop()
    GLib.timeout_add(ms, loop.quit)
    loop.run()


def until(what, seconds=5.0):
    end = time.monotonic() + seconds
    while not what() and time.monotonic() < end:
        settle(30)
    return what()


def walk(node):
    yield node
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        if child is not None:
            yield from walk(child)


def role(node):
    """What it is. GTK before 4.18 calls a group a panel."""
    return {"push button": "button", "panel": "grouping"}.get(node.get_role_name(), node.get_role_name())


def has(node, state):
    return node.get_state_set().contains(getattr(Atspi.StateType, state))


def actions(node):
    return [Atspi.Action.get_action_name(node, i) for i in range(node.get_n_actions())]


def describe(node):
    return f"{role(node)} {node.get_name()!r} {node.get_description()!r} {actions(node)}"


def main():
    Atspi.init()
    process = subprocess.Popen([sys.argv[1], "reader"], stderr=subprocess.PIPE, text=True)
    try:
        look(process)
        code = process.poll()
        check("the app is still there", code is None, f"it ended with {code}")
    finally:
        process.kill()
        said = process.communicate()[1]
        if failed:
            print(said[-3000:], flush=True)
    complaints = [line for line in said.splitlines() if re.match(r"\s+(Gtk|GLib|GObject|Gdk|Pango)\b.*:", line) or "Sanitizer" in line]
    check("GTK had nothing to complain about", not complaints, "\n       ".join(complaints[:5]))
    return 1 if failed else 0


def look(process):
    def own():
        desktop = Atspi.get_desktop(0)
        apps = [desktop.get_child_at_index(i) for i in range(desktop.get_child_count())]
        return next((a for a in apps if a is not None and a.get_process_id() == process.pid), None)

    app = until(own, 20)
    if app is None:
        check("the app is on the accessibility bus", False)
        return
    settle(500)

    def find(name):
        return next((n for n in walk(app) if n.get_name() == name), None)

    def said(name, kind):
        node = find(name)
        check(f"{name!r} is a {kind}", node is not None and role(node) == kind, node and describe(node))
        return node

    heard = []
    listener = Atspi.EventListener.new(lambda e: heard.append((e.any_data, e.detail1)))
    listener.register("object:announcement")
    changes = []
    texts = Atspi.EventListener.new(lambda e: changes.append((e.type, e.detail1, e.detail2, e.any_data)))
    for kind in ("object:text-changed", "object:text-caret-moved"):
        texts.register(kind)

    field = said("Drawn", "text")
    check("a field that the app draws can be edited", has(field, "EDITABLE") and has(field, "MULTI_LINE") and has(field, "FOCUSABLE"), describe(field))
    text = Atspi.Text
    count = text.get_character_count(field)
    check("its text can be read", count == 17 and text.get_text(field, 0, count) == "One word\nand more", (count, text.get_text(field, 0, count)))
    check("by letters", text.get_text(field, 4, 5) == "w")

    def around(at, how):
        r = text.get_string_at_offset(field, at, how)
        return r.content, r.start_offset, r.end_offset

    check("by words", around(5, Atspi.TextGranularity.WORD)[0].strip() == "word", around(5, Atspi.TextGranularity.WORD))
    check("and by the lines that the app drew", around(5, Atspi.TextGranularity.LINE) == ("word\nand more", 4, 17), around(5, Atspi.TextGranularity.LINE))
    check("the caret is where it says", text.get_caret_offset(field) == 4 and text.get_n_selections(field) == 0, text.get_caret_offset(field))

    box = said("Color", "combo box")
    inside = [n for n in walk(box) if role(n) == "text"]
    check("a field with a list is in a combo box, and both have its name", [n.get_name() for n in inside] == ["Color"], [describe(n) for n in inside])
    color = inside[0]
    check("a field with a list says that it is open", has(color, "EXPANDED") and has(color, "EDITABLE"), (has(color, "EXPANDED"), has(color, "EDITABLE")))
    check("and has its text", text.get_text(color, 0, 4) == "Blue", text.get_text(color, 0, 4))
    group = said("Rust", "grouping")
    said("x + 1", "grouping")
    check("code and figures are read by their names", group is not None)
    page = said("Page 2", "link")
    check("the page that is open says so", "current page" in page.get_description(), page.get_description())
    menu = said("File", "button")
    check("a button says that it opens something", has(menu, "HAS_POPUP"), describe(menu))
    check("and what else there is to say", menu.get_description() == "Has six entries. Opens the menu", menu.get_description())
    letter = said("A letter", "list item")
    check("the app's own actions are offered in words", {a.split(".")[-1] for a in actions(letter)} == {"Put it away", "delete"}, actions(letter))
    card = said("The whole card", "grouping")
    check("what is read as one hides what is in it", card.get_child_count() == 0 and find("Inside") is None, card.get_child_count())
    said("Anna 3 letters", "list item")
    said("Results", "heading")
    rows = next((n for n in walk(app) if n.get_name() == "Rows"), None)
    check("rows have a group", rows is not None and role(rows) not in ("filler", "unknown"), rows and describe(rows))
    slider = said("Volume", "slider")
    value = Atspi.Value
    check("a slider that the app draws has a number", (value.get_current_value(slider), value.get_maximum_value(slider)) == (30.0, 100.0), value.get_current_value(slider))
    told = next(n for n in walk(app) if n.get_name() == "nothing")

    def act(node, name):
        i = next(i for i, a in enumerate(actions(node)) if a.split(".")[-1] == name)
        node.do_action(i)

    act(letter, "Put it away")
    check("the app hears of an action by its own name", until(lambda: told.get_name() == "9 archive"), told.get_name())
    value.set_current_value(slider, 31)
    check("asked for more the app gets a key", until(lambda: told.get_name() == "13 ArrowUp"), told.get_name())
    value.set_current_value(slider, 29)
    check("and one for less", until(lambda: told.get_name() == "13 ArrowDown"), told.get_name())

    guests = said("Guests", "spin button")
    value.set_current_value(guests, 3)
    check("or the action that it has for that", until(lambda: told.get_name() == "25 increment"), told.get_name())
    seats = said("Seats", "spin button")
    check("a field for a number is in a spin button", value.get_current_value(seats) == 7 and value.get_maximum_value(seats) == 9, describe(seats))
    inside = [n for n in walk(seats) if role(n) == "text"]
    check("and both have its name", [n.get_name() for n in inside] == ["Seats"], [describe(n) for n in inside])
    value.set_current_value(seats, 8)
    check("which can be asked for more", until(lambda: told.get_name() == "28 ArrowUp"), told.get_name())
    poem = said("Poem", "text")
    lines = [text.get_string_at_offset(poem, at, Atspi.TextGranularity.LINE).content for at in (0, 5, 6, 10)]
    check("a caret at the end of a line is in that line, whatever the letters", lines == ["Zwölf", "Zwölf", "שלום", "שלום"], lines)

    chart = said("Sales", "image")
    check("a chart offers to go on and back", {a.split(".")[-1] for a in actions(chart)} == {"increment", "decrement"}, actions(chart))
    act(chart, "increment")
    check("and hears that it is asked to", until(lambda: told.get_name() == "33 increment"), told.get_name())
    act(chart, "decrement")
    check("and back", until(lambda: told.get_name() == "33 decrement"), told.get_name())
    said("Delete", "button")
    bar = said("Position", "scroll bar")
    check("a scroll bar has its place", (value.get_current_value(bar), value.get_maximum_value(bar)) == (5.0, 10.0), describe(bar))
    check("a view that is left out has no name and says nothing", find("Wrapper") is None and not any("Not to be heard" in n.get_description() for n in walk(app)))
    check("while what is inside is read", find("Still read") is not None)
    password = said("Password", "button")
    check("what else there is to say comes as sentences", password.get_description() == "At least 8 characters. Required", password.get_description())
    other = said("Kennwort", "button")
    check("also in writing that needs no space between them", other.get_description() == "\u3002Required", other.get_description())

    steps = find("Steps")

    def hears(step, want):
        heard.clear()
        act(steps, step)
        until(lambda: heard)
        settle(100)
        return heard == [want]

    # 1 is polite and 2 at once.
    check("news in a live part are read, and only they", hears("polite", ("Second message", 1)), heard)
    check("what is read as one follows its texts", find("Anna 4 letters") is not None)
    check("or at once, if it says so", hears("urgent", ("Third message", 2)), heard)
    check("the app says something at once", hears("announce at once", ("Said at once", 2)), heard)
    check("or when there is time", hears("announce", ("Said politely", 1)), heard)
    check("what is added to a live part is read", hears("add", ("New here", 1)), heard)
    check("an alert is read without what is hidden in it", hears("alarm", ("Disk full", 2)), heard)
    heard.clear()
    act(steps, "read heading")
    heading = find("Results")
    until(lambda: heard or has(heading, "FOCUSED"))
    # GTK before 4.18 has no focus for screen readers alone.
    alone = has(heading, "FOCUSED")
    check("a screen reader goes on from a heading" + (", which has its focus" if alone else ""), alone != ([h[0] for h in heard] == ["Results"]), heard)
    act(steps, "read field")
    check("and from a field with the keyboard", until(lambda: told.get_name() == "4 focus" or has(field, "FOCUSED")), told.get_name())
    check("which leaves the heading then", until(lambda: not has(heading, "FOCUSED")))
    # GTK takes this from 4.22 on.
    try:
        takes = text.set_caret_offset(poem, 8)
    except GLib.Error:
        takes = False
    if takes:
        check("a reader moves the caret", until(lambda: told.get_name() == "26 selects 11 11"), told.get_name())
        text.add_selection(poem, 6, 8) or text.set_selection(poem, 0, 6, 8)
        check("and selects", until(lambda: told.get_name() == "26 selects 7 11"), told.get_name())
    changes.clear()
    act(steps, "type")
    until(lambda: any("caret" in c[0] for c in changes))
    settle(100)
    inserted = [c for c in changes if "insert" in c[0]]
    check("what is typed into a drawn field is told", [(c[1], c[2], c[3]) for c in inserted] == [(4, 5, "more ")], changes)
    check("with the caret", any("caret" in c[0] and c[1] == 8 for c in changes), changes)
    check("and what is selected", text.get_n_selections(field) == 1 and (lambda r: (r.start_offset, r.end_offset))(text.get_selection(field, 0)) == (4, 8), text.get_n_selections(field))


sys.exit(main())
