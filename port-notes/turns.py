#!/usr/bin/env python3
"""Runs on machine A beside the work: keeps turns in the landing order for the machines that only read it (see land.py).

Each of them gets a turn of its own behind whoever waits, one after the other. A turn ends when the machine landed (the
session link in the newest commits of the trunk says who did) or after 45 minutes: a run of all tests takes up to 30. The
machines count on 30 minutes from `go`, so `go` moves on once, 5 minutes before they are over. A machine that did not use its turn
sits out 30 minutes, then an hour and so on, until it lands something: it may do that without a turn."""
import os, sys, time

S = os.environ.get('LAND_ROOT', '/tmp/claude-0/s/582132403189/scratchpad')
KEPT = os.environ.get('LAND_KEPT', 'B D C').split()
LONG = int(os.environ.get('LAND_LONG', 1800))
MORE = int(os.environ.get('LAND_MORE', LONG // 2))
SIT = int(os.environ.get('LAND_SIT', 1800))
source = open(os.path.join(os.path.dirname(os.path.realpath(__file__)), sys.argv[1] if len(sys.argv) > 1 else 'land.py')).read()
land = {'__name__': 'land', '__file__': __file__}
exec(compile(source.replace('\nsys.exit(main())', ''), 'land.py', 'exec'), land)
order = land['Order']()
names = {v: k for k, v in land['NAMES'].items()}


def trunk():
    land['fetch']()
    return land['out']('rev-parse', f"refs/remotes/origin/{land['TRUNK']}")


def landed(who, base):
    """Whether `who` brought something into the trunk since it stood at `base`."""
    now = trunk()
    return bool(base) and names[who] in land['out']('log', '--first-parent', '--format=%B', f'{base}..{now}')


out, unused = {}, {w: 0 for w in KEPT}    # who sits out: until when, and where the trunk stood
while True:
    try:
        now, l = time.time(), order.look()
        first = l[0] if l else None
        if first and first['who'] in KEPT:
            who = first['who']
            if not first.get('go'):
                base = trunk()
                order.change(lambda l, now: [{**e, 'go': now, 'trunk': base} if i == 0 and e['who'] == who else e for i, e in enumerate(l)])
            else:
                used = landed(who, first.get('trunk'))
                if not used and not first.get('more') and now - first['go'] > LONG * 5 / 6:
                    order.change(lambda l, now: [{**e, 'go': e['go'] + MORE, 'more': MORE} if i == 0 and e['who'] == who else e for i, e in enumerate(l)])
                    first = {**first, 'go': first['go'] + MORE}
                if used or now - first['go'] > LONG:
                    unused[who] = 0 if used else unused[who] + 1
                    if not used:
                        out[who] = (now + SIT * 2 ** min(unused[who] - 1, 3), trunk())
                    order.change(lambda l, now: [e for i, e in enumerate(l) if i or e['who'] != who])
        waiting = [e['who'] for e in order.look()]
        for w in KEPT:
            if w in waiting or (w in out and now < out[w][0] and not landed(w, out[w][1])):
                continue
            if w in out:
                unused[w] = 0 if landed(w, out[w][1]) else unused[w]
                del out[w]
            order.change(lambda l, now: l if w in [e['who'] for e in l] else l + [{'who': w, 'since': now}])
    except Exception as e:  # a hiccup of the network must not end this
        print(time.strftime('%H:%M', time.gmtime()), repr(e)[:300], flush=True)
    time.sleep(float(os.environ.get('LAND_BEAT', 15)))
