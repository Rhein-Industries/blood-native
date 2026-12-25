#!/usr/bin/env python3
"""Works through the landing queue of this machine for all calls of land.sh, which then only wait for their answer.
Start once, detached: setsid -f python3 $S/steward.py >> $S/steward.log 2>&1. Without it one of the calls does the work,
as before. It begins anew when land.py has changed and nothing is under way. SIGTERM ends it and its run and gives up
the turn. SIGUSR1 (`kill -USR1 $(cat $S/steward.pid)`) ends only the run and keeps the turn: all that waits now is merged
and tested anew, with the newest script. For a repair that the run under way does not have yet."""
import fcntl, os, signal, sys, time
S = os.environ.get('LAND_ROOT', '/tmp/claude-0/s/582132403189/scratchpad')
FILE = os.environ.get('LAND_FILE', S + '/land.py')
only = open(S + '/steward.lock', 'a')
try:
    fcntl.flock(only, fcntl.LOCK_EX | fcntl.LOCK_NB)
except BlockingIOError:
    sys.exit('runs already')
changed = os.stat(FILE).st_mtime_ns


class Again(Exception):
    pass


def again_now(*_):
    raise Again


def renew():
    for held in (only, lock):  # else the new one would wait for what it holds itself
        os.set_inheritable(held.fileno(), False)
    signal.signal(signal.SIGUSR1, signal.SIG_IGN)
    os.execv(sys.executable, [sys.executable, *sys.argv])


m = {'__name__': 'land', '__file__': FILE}
exec(compile(open(FILE).read().replace('\nsys.exit(main())', ''), 'land.py', 'exec'), m)
os.makedirs(m['Q'], exist_ok=True)
lock = open(S + '/land.lock', 'a')
os.set_inheritable(lock.fileno(), True)    # a run keeps the lock should this be killed
fcntl.flock(lock, fcntl.LOCK_EX)    # at once when the call that works now is done
signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
signal.signal(signal.SIGUSR1, again_now)
with open(S + '/steward.pid', 'w') as f:
    f.write(str(os.getpid()))
print(time.strftime('%H:%M', time.gmtime()), 'at work', flush=True)
order = m['Order']()
try:
    while True:
        try:
            if m['waiting']():
                again = m['land'](order)
                if order.mine and (not again or order.me not in order.writes):
                    order.leave()
            else:
                order.mine and order.leave()
                time.sleep(m['WAIT'])
            if not order.mine and not order.proved and os.stat(FILE).st_mtime_ns != changed:
                renew()
        except Again:
            print(time.strftime('%H:%M', time.gmtime()), 'again, as asked', flush=True)
            order.proved = None
            if os.stat(FILE).st_mtime_ns != changed:
                renew()  # the turn stays in the list
finally:
    order.mine and order.leave()
