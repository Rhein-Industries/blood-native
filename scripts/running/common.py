"""What the checks of the running app share: its folders, and waiting for something to be there."""
import json, os, pathlib, re, sys, time


class Home:
    """A home folder of its own for the app, and what the app keeps in it."""

    def __init__(self, folder):
        self.folder = pathlib.Path(folder)
        self.folder.mkdir()
        self.data = self.folder / "data" / "com.acme.keeper"
        self.logs = self.data / "logs"
        self.env = {**os.environ, "HOME": str(self.folder), "XDG_DATA_HOME": str(self.folder / "data"), "XDG_CACHE_HOME": str(self.folder / "cache")}
        self.env.pop("BLOOD_LOG", None)

    def log(self):
        file = self.logs / "app.log"
        return file.read_text() if file.exists() else ""

    def last_words(self):
        """What stands in the log behind its last line."""
        out = []
        for line in self.log().splitlines():
            if re.match(r"\d{4}-\d\d-\d\dT[\d:.]+Z ", line): out = []
            elif out or not line.startswith("    "): out.append(line)
        return "\n".join(out)

    def kept(self):
        """The values as the files have them."""
        out = {}
        file, changes = self.data / "storage.json", self.data / "storage.log"
        if file.exists(): out = json.loads(file.read_text())
        for line in changes.read_text().splitlines() if changes.exists() else []:
            what, *rest = json.loads(line)
            if what == "set": out[rest[0]] = rest[1]
            if what == "remove": out.pop(rest[0], None)
        return out

    def notes(self):
        return sorted(p.name for p in self.logs.glob("run-*"))


def until(what, holds, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if holds(): return
        time.sleep(0.05)
    fail(f"{what} did not come about")


def fail(why):
    print(f"FAILED: {why}", file=sys.stderr)
    for show in shown: print(show(), file=sys.stderr)
    sys.exit(1)


def expect(what, holds):
    if not holds: fail(what)


shown = []
