#!/usr/bin/env python3
"""Runs on machine A beside the work: keeps turns in the landing order for the machines that only read it (see land.py).

Each of them gets a turn of its own behind whoever waits, one after the other. A turn ends when the machine landed (the
session link in the newest commits of the trunk says who did) or after 15 minutes. A machine that did not use its turn
sits out one round, so that machines without a finished branch cost little."""
import os, sys, time

S = os.environ.get('LAND_ROOT', '/tmp/claude-0/s/582132403189/scratchpad')
KEPT = os.environ.get('LAND_KEPT', 'B D C').split()
LONG = int(os.environ.get('LAND_LONG', 900))
source = open(os.path.join(os.path.dirname(os.path.realpath(__file__)), sys.argv[1] if len(sys.argv) > 1 else 'land.py')).read()
land = {'__name__': 'land', '__file__': __file__}
exec(compile(source.replace('\nsys.exit(main())', ''), 'land.py', 'exec'), land)
order = land['Order']()
names = {v: k for k, v in land['NAMES'].items()}


def landed(who, since):
    """Whether `who` brought something into the trunk after `since`."""
    land['fetch']()
    said = land['out']('log', '--first-parent', f'--since={int(since)}', '--format=%B', f"refs/remotes/origin/{land['TRUNK']}")
    return names[who] in said


idle = {w: 0 for w in KEPT}
while True:
    try:
        l = order.look()
        first = l[0] if l else None
        if first and first['who'] in KEPT:
            who, now = first['who'], time.time()
            if not first.get('go'):
                order.change(lambda l, now: [{**e, 'go': now} if i == 0 else e for i, e in enumerate(l)])
            else:
                used = landed(who, first['go'])
                if used or now - first['go'] > LONG:
                    idle[who] = 0 if used else 1
                    order.change(lambda l, now: [e for i, e in enumerate(l) if i or e['who'] != who])
        waiting = [e['who'] for e in order.look()]
        # Without anybody in the list a machine that reads it lands at once, so turns are only kept beside others.
        if [w for w in waiting if w not in KEPT]:
            for w in KEPT:
                if w not in waiting:
                    if idle[w]:
                        idle[w] += 1
                        if idle[w] < 60:  # sits out about 15 minutes
                            continue
                        idle[w] = 0
                    order.change(lambda l, now: l if w in [e['who'] for e in l] else l + [{'who': w, 'since': now}])
    except Exception as e:  # a hiccup of the network must not end this
        print(time.strftime('%H:%M', time.gmtime()), repr(e)[:300], flush=True)
    time.sleep(float(os.environ.get('LAND_BEAT', 15)))
