"""Prints what a program writes into Android's log. The one argument is where its socket has to be."""
import os
import socket
import sys

path = sys.argv[1]
if os.path.exists(path):
    os.unlink(path)
log = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
log.bind(path)
os.chmod(path, 0o666)
while True:
    # Which log, the thread and the time take 11 bytes, then come the priority, the tag and the text.
    d = log.recv(65536)
    tag, _, text = d[12:].rstrip(b"\0").partition(b"\0")
    letter = "??VDIWEF"[d[11]] if d[11] < 8 else "?"
    print(f"{letter} {tag.decode()}: {text.decode('utf-8', 'replace')}", flush=True)
