#!/usr/bin/env python3
"""land.sh WORKTREE: takes the finished branch of a worktree into the trunk (`nsh-port`) on GitHub.

Run it in the background; go on working meanwhile (only the commit it took is landed). Several machines land on the
same trunk. On each machine one landing runs at a time, in one permanent folder ($S/landing) whose compiler store
still knows what the last landing compiled and proved. It takes all branches that wait here together: merges them onto
the newest trunk, writes the generated files, type-checks and runs ALL tests once, and pushes. If that fails, each
branch is tried alone, so nobody pays for somebody else's fault. The machines take turns (see `Order`), so that none
overtakes another. A machine with a file $S/rehearse uses the last turn before its own, or a quiet time: it merges, checks and tests
once what waits, with less priority than a landing, so that whoever breaks a test hears it before the turn begins. When the turn
comes, what was proved on the trunk as it is then goes out right away, and a run on it goes on with full priority. If
another machine landed in between, all tests run again on the new trunk, but then most is compiled.
After it says landed: `git merge nsh-port` before you go on in your worktree.
Exit codes: 0 landed; 2 uncommitted files; 3 conflict with the trunk; 5 type check; 6 tests; 7 trunk or push; 75 it still
waits after nearly two hours, the longest a background command may take: the branch keeps its place, call this again
with the same worktree to hear the end. Stopping the call (SIGTERM) before that takes the branch out of the queue.
"""
import fcntl, json, os, random, re, signal, subprocess, sys, time

S = os.environ.get('LAND_ROOT', '/tmp/claude-0/s/582132403189/scratchpad')
R = os.environ.get('LAND_REPO', '/home/user/blood-native')
L, Q = S + '/landing', S + '/queue'
TRUNK = 'nsh-port'
TRAILER = '\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>\nClaude-Session: https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH'
NAMES = {'session_01KbH56zYQ5onMdxPAvJf6UH': 'A', 'session_01KbH571eirr2TaTCc6B349a': 'B',
         'session_01KbH573Cox5fxxSPbz6VWhH': 'C', 'session_01KbH56xprUpMJxrQFRLXuyS': 'D'}
GENERATED = {'package.lock', 'examples/gallery/main.blood'}
MEMBERS = 'workspace.blood'    # its list of members is joined name by name, not line by line
MOST = 10    # branches in one landing
LONG = int(os.environ.get('LAND_LONG', 1800))    # seconds of a turn
CALL = int(os.environ.get('LAND_CALL', 6900))    # seconds after which a call that waits says so and ends
NEED = int(os.environ.get('LAND_NEED', 720))    # what a landing needs of it
FREE = int(os.environ.get('LAND_FREE', 600))    # after which a machine without a place in the order lands
WAIT = float(os.environ.get('LAND_WAIT', 12))    # seconds between two looks at the order while nothing runs
LOOK = float(os.environ.get('LAND_LOOK', 30))    # seconds between two looks at the trunk during the tests


def git(*args, cwd=R):
    return subprocess.run(['git', '-c', 'gc.auto=0', *args], cwd=cwd, text=True, capture_output=True, close_fds=False)


def out(*args, cwd=R):
    return git(*args, cwd=cwd).stdout.strip()


OVERTAKEN, READY = 125, 126


def run(cmd, log, limit, mode='a', base=None, order=None):
    """Runs one toolchain command in the landing folder. The lock stays with it should this script be killed.
    With `base` it ends as soon as the trunk on GitHub is elsewhere: what is tested could not be pushed any more.
    With an `order` whose turn is not here yet it runs beside the builds of this machine, like one of them. When the
    turn comes it goes before them, or it ends because something is proved already."""
    early, big, said = bool(order) and not order.mine, None, time.time()
    env = {**{k: v for k, v in os.environ.items() if k not in ('BB_NOW', 'REHEARSAL')}, 'REHEARSAL' if early else 'BB_NOW': '1'}
    with open(log, mode) as f:
        p = subprocess.Popen(cmd, cwd=L, stdout=f, stderr=subprocess.STDOUT, env=env, close_fds=False, start_new_session=True)

        def stop(code):
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
            return code
        try:
            end = time.time() + limit * (3 if early else 1)
            while True:
                try:
                    return p.wait(min(LOOK, limit))
                except subprocess.TimeoutExpired:
                    if time.time() > end:
                        return stop(124)
                    mine = not early or order.poll()  # a rehearsal is worth something on an older trunk too
                    now = mine and base and out('ls-remote', 'origin', f'refs/heads/{TRUNK}').split()[:1]
                    if now and now != [base]:
                        return stop(OVERTAKEN)
                    if early and mine:
                        if order.proved and order.proved['base'] == base:
                            return stop(READY)
                        early, said = False, time.time()
                        big = open(S + '/big.lock', 'a')
                        try:  # other builds leave it room from now on, see bb
                            fcntl.flock(big, fcntl.LOCK_EX | fcntl.LOCK_NB)
                            os.setpriority(os.PRIO_PGRP, p.pid, 0)
                        except OSError:
                            pass
                    elif order and order.mine and time.time() - said > LONG / 3:
                        order.say()
                        said = time.time()
        except BaseException:  # this script is told to stop: nothing may go on in the landing folder
            stop(0)
            raise
        finally:
            big and big.close()


def note(who, text):
    line = f"{time.strftime('%H:%M', time.gmtime())} {who}: {text}"
    with open(S + '/land.log', 'a') as f:
        f.write(line + '\n')
    return line


def finish(req, code, text, detail=''):
    line = note(req['branch'], text)
    with open(req['file'] + '.tmp', 'w') as f:
        json.dump({**req, 'code': code, 'line': line, 'detail': detail}, f)
    os.replace(req['file'] + '.tmp', req['file'] + '.done')
    os.path.exists(req['file']) and os.remove(req['file'])


def alive(pid):
    try:
        os.kill(pid, 0)
        return open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split()[0] != 'Z'  # ended, but nobody asked how
    except OSError:
        return False


def waiting():
    reqs = []
    for n in sorted(os.listdir(Q)):
        if n.endswith('.json'):
            r = json.load(open(f'{Q}/{n}'))
            r['file'] = f'{Q}/{n}'
            if alive(r['pid']):
                reqs.append(r)
            else:
                os.remove(r['file'])
    return reqs


def newest():
    """The requests that wait, without those that a later one of the same branch contains."""
    reqs = waiting()
    return [r for i, r in enumerate(reqs) if not any(
        n['branch'] == r['branch'] and git('merge-base', '--is-ancestor', r['commit'], n['commit']).returncode == 0 for n in reqs[i + 1:])]


def mark(reqs, **how):
    """Remembers something about requests that still wait."""
    for r in reqs:
        r.update(how)
        if os.path.exists(r['file']):
            with open(r['file'] + '.tmp', 'w') as f:
                json.dump(r, f)
            os.replace(r['file'] + '.tmp', r['file'])


def pick():
    """What lands next on this machine: all together that nobody suspects, else the first that has to be tried alone."""
    reqs = newest()
    return [r for r in reqs if not r.get('alone')][:MOST] or reqs[:1]


def fetch():
    for i in range(5):
        f = git('fetch', '-q', 'origin', TRUNK)
        if f.returncode == 0:
            return None
        time.sleep(2 ** i)
    return f.stderr or 'no answer'


def turn_down(seen):
    """Tells every branch that has a conflict with the newest trunk. Files that this script joins itself do not count."""
    trunk = out('rev-parse', f'refs/remotes/origin/{TRUNK}')
    for r in waiting():
        if (trunk, r['commit']) in seen:
            continue
        seen.add((trunk, r['commit']))
        if git('merge-base', '--is-ancestor', r['commit'], trunk).returncode == 0:
            finish(r, 0, f'landed before, it is in {trunk[:7]}')
            continue
        m = git('merge-tree', '--write-tree', '--name-only', '--no-messages', f'refs/remotes/origin/{TRUNK}', r['commit'])
        files = set(m.stdout.split()[1:]) - GENERATED
        if MEMBERS in files and members(f'refs/remotes/origin/{TRUNK}', r['commit']):
            files.remove(MEMBERS)
        if m.returncode == 1 and files:
            conflict(r, '\n'.join(sorted(files)))


def conflict(req, files):
    finish(req, 3, 'conflict with the trunk',
           files + '\nMerge nsh-port into your branch yourself, resolve, test, and call this again.')


def give_up(reqs, text, detail):
    for r in reqs:
        finish(r, 7, text, detail)


class Order:
    """Whose turn it is among the machines: a list in a file of the helper branch on GitHub. Only one machine can move
    that branch on from a given commit, so the list never has two first ones. An entry is {who, since, first, go}:
    since when it waits, since when it is the first one, and when it last said that it is at work. The first one is
    dropped if it says nothing for 3 minutes or works for 35. Without the helper branch everybody lands as before."""
    BRANCH, FILE = 'nsh-port-unfinished', 'port-notes/landing-order.json'
    me = os.environ.get('LAND_NAME') or NAMES.get((re.search(r'session_\w+', TRAILER) or [''])[0], 'X')
    # Machines that may push to the trunk only read the list. Machine A keeps turns for them there, see turns.py: such a
    # turn lasts 30 minutes or until they landed, and they begin while there is time for a whole run.
    writes = os.environ.get('LAND_WRITES', 'A').split()
    mine = broken = told = next = False
    start = time.time()
    proved = None    # what passed all tests here on the trunk `base`: base, head, taken, counts, time
    seen = set()    # what turn_down has looked at
    tried = set()    # commits that were in a rehearsal

    def look(o):
        """The list, without changing it. Empty if it cannot be read."""
        ref = f'refs/remotes/origin/{o.BRANCH}'
        git('fetch', '-q', 'origin', f'+refs/heads/{o.BRANCH}:{ref}')
        try:
            l = json.loads(out('show', f'{ref}:{o.FILE}') or '[]')
        except ValueError:
            return []
        now = time.time()  # a list that nobody keeps any more binds nobody
        return l if l and now - l[0].get('go', now) < LONG + 300 and (l[0].get('go') or now - l[0].get('first', now) < 600) else []

    def change(o, how):
        """Applies `how` to the list. Returns the list as it is now, or None if that is impossible."""
        ref = f'refs/remotes/origin/{o.BRANCH}'
        for i in range(12):
            f = git('fetch', '-q', 'origin', f'+refs/heads/{o.BRANCH}:{ref}')
            head = out('rev-parse', '--verify', '-q', ref)
            if f.returncode or not head:
                time.sleep(1 + i)
                continue
            try:
                was = json.loads(out('show', f'{ref}:{o.FILE}') or '[]')
            except ValueError:
                was = []
            now = time.time()
            new = [dict(e) for e in was]
            while new and (now - new[0]['go'] > LONG + 300 if new[0].get('go') else now - new[0].get('first', now) > 180):
                new.pop(0)
            new = how(new, now)
            if new and not new[0].get('first'):
                new[0]['first'] = now
            if new == was:
                return new
            index = {**os.environ, 'GIT_INDEX_FILE': f'{S}/tmp/order-{os.getpid()}.index'}
            blob = subprocess.run(['git', 'hash-object', '-w', '--stdin'], cwd=R, text=True, capture_output=True, input=json.dumps(new, indent=1)).stdout.strip()
            tree = ''
            for step in (['read-tree', head], ['update-index', '--add', '--cacheinfo', f'100644,{blob},{o.FILE}'], ['write-tree']):
                tree = subprocess.run(['git', *step], cwd=R, text=True, capture_output=True, env=index).stdout.strip()
            os.path.exists(index['GIT_INDEX_FILE']) and os.remove(index['GIT_INDEX_FILE'])
            c = out('commit-tree', tree, '-p', head, '-m', f'Landing order: machine {o.me}{TRAILER}')
            p = git('push', 'origin', f'{c}:refs/heads/{o.BRANCH}')
            if p.returncode == 0:
                return new
            if re.search(r'(error:|HTTP) 403|denied', p.stderr):
                break
            time.sleep(random.random() * (1 + i))
        o.broken = True
        note(o.me, 'the order of the machines cannot be read or written, landing without it')
        return None

    def say(o):
        """This machine is at work."""
        def how(l, now):
            if l and l[0]['who'] == o.me:
                l[0]['go'] = now
            return l
        if o.mine and not o.broken and o.me in o.writes:
            o.change(how)

    def poll(o):
        """One look at the list. Whether it is this machine's turn now."""
        if o.broken:
            return True
        if o.mine:  # until it is given to somebody else, as order.py does
            l = o.look() if o.me in o.writes else []
            if not l or l[0]['who'] == o.me:
                return True
            o.mine = o.told = False
        now = time.time()
        if o.me in o.writes:
            def how(l, now):
                if o.me not in [e['who'] for e in l]:
                    l.append({'who': o.me, 'since': now})
                if l[0]['who'] == o.me:
                    l[0].setdefault('first', now)
                    l[0]['go'] = now
                return l
            l = o.change(how)
            if l is None:
                return True
            o.mine = l[0]['who'] == o.me
        else:  # one that has no place in the list lands after 10 minutes without
            l = o.look()
            if o.me in [e['who'] for e in l]:
                o.start = now
            o.mine = not l or (l[0]['who'] == o.me and (o.proved or now - l[0].get('go', now) < LONG - NEED)) or now - o.start > FREE
            o.mine = bool(o.mine)
        names = [e['who'] for e in l]
        o.next = names[1:2] == [o.me]
        if not o.mine and not o.told:
            note(o.me, 'waiting for the turn after ' + ', '.join(names[:names.index(o.me)] if o.me in names else names))
            o.told = True
        return o.mine

    def leave(o):
        if not o.broken and o.me in o.writes:
            o.change(lambda l, now: [e for e in l if e['who'] != o.me])
        o.mine = o.told = False
        o.start = time.time()


def tail(log, n):
    lines = [x for x in open(log, errors='replace').read().splitlines()
             if not x.lstrip().startswith('pass') and not x.endswith('native')]
    return '\n'.join(lines[-n:])


def members(ours, theirs):
    """The workspace file of two commits as one: what each of them added to the list of members or took from it since
    they parted. None if that is not all they changed there."""
    form = re.compile(r'\n(?:\s*//[^\n]*\n)*\s*members: \[(.*?)\]', re.S)
    texts = [git('show', f'{c}:{MEMBERS}').stdout for c in (out('merge-base', ours, theirs), ours, theirs)]
    found = [form.search(t) for t in texts]
    if not all(found):
        return None
    around = [form.sub('', t).split() for t in texts]
    if around[0] != around[1] and around[0] != around[2] and around[1] != around[2]:
        return None
    base, one, two = [re.findall(r'"([^"]+)"', re.sub(r'//.*', '', f[1])) for f in found]
    names = [m for m in one if m in two or m not in base] + [m for m in two if m not in base]
    lines = ''.join(f'        "{m}",\n' for m in dict.fromkeys(names))
    text = '\n    // One on each line, so that additions do not meet.\n    members: [\n' + lines + '    ]'
    return form.sub(lambda _: text, texts[1 if around[0] == around[2] else 2])


def merge(req):
    """Merges one branch into the landing folder. Says what stands in the way, or None."""
    joined = members(out('rev-parse', 'HEAD', cwd=L), req['commit'])
    m = git('merge', '--no-ff', '-m', f"Merge {req['branch']} into {TRUNK}{TRAILER}", req['commit'], cwd=L)

    def join():
        with open(f'{L}/{MEMBERS}', 'w') as f:
            f.write(joined)
        git('add', MEMBERS, cwd=L)
    if m.returncode == 0:
        if joined and joined != open(f'{L}/{MEMBERS}').read():
            join()
            git('commit', '-q', '--amend', '--no-edit', cwd=L)
        return None
    files = set(out('diff', '--name-only', '--diff-filter=U', cwd=L).split())
    if files and files <= GENERATED | ({MEMBERS} if joined else set()):
        for f in files & GENERATED:
            git('checkout', '--ours', f, cwd=L)
            git('add', f, cwd=L)
        joined and join()
        if git('commit', '-qm', f"Merge {req['branch']} into {TRUNK}{TRAILER}", cwd=L).returncode == 0:
            return None
    git('merge', '--abort', cwd=L)
    git('reset', '-q', '--hard', cwd=L)
    return '\n'.join(sorted(files)) or (m.stdout + m.stderr)[-1500:]


def idle():
    """Whether no build waits for its slot (see bb) and there is memory for a run of all tests."""
    try:
        tickets = [n for n in os.listdir(S + '/slots/wait') if alive(int(n.split('-')[-1]))]
    except (OSError, ValueError):
        tickets = []
    free = re.search(r'MemAvailable:\s+(\d+)', open('/proc/meminfo').read())
    return not tickets and int(free[1]) > 8e6


def land(order):
    """One step towards a landing. Returns whether there is more to do at once: another machine was faster, something
    is proved and waits for the turn, or new branches have come."""
    wrong = fetch()
    wrong or turn_down(order.seen)
    group = pick()
    if not group:
        order.leave()
        return
    if wrong:
        if order.poll():
            return give_up(group, 'the trunk cannot be fetched', wrong)
        time.sleep(WAIT)
        return True
    base = out('rev-parse', f'refs/remotes/origin/{TRUNK}')
    p = order.proved
    if p and (p['base'] != base or not all(os.path.exists(r['file']) and alive(r['pid']) for r in p['taken'])):
        p = order.proved = None
    if not order.poll():
        # A rehearsal while the machine before this one is at work, or earlier if nothing waits for the compiler here: it
        # takes a third of what this machine can do. All together, then those that have to be tried alone. Each set of
        # commits once.
        reqs = newest() if os.path.exists(S + '/rehearse') and (order.next or idle()) else []
        groups = [[r for r in reqs if not r.get('alone')][:MOST]] + [[r] for r in reqs if r.get('alone')]
        group = next((g for g in groups if not {r['commit'] for r in g} <= order.tried), None)
        if not group:
            time.sleep(WAIT)
            return True
    elif p:
        return publish(order)
    start = time.time()
    log = f"{S}/tmp/land-{group[0]['branch'].replace('/', '-')}.log"
    if not os.path.isdir(L):
        git('worktree', 'add', '-q', '--detach', L, base)
    size = subprocess.run(['du', '-sm', L + '/.blood'], text=True, capture_output=True).stdout.split()
    if size and int(size[0]) > 13000:
        # The oldest goes. Not much: without any of it a landing takes twice as long, and the 6 GB that all checkouts
        # on this machine share (now 10 GB) count as well.
        run([S + '/bb', 'blood', 'cache', 'prune', '--max-gb', '19'], log, 300)
    # The folder shows exactly the trunk: nothing of an earlier landing, the compiler's store kept.
    git('merge', '--abort', cwd=L)
    for step in (('reset', '-q', '--hard'), ('clean', '-qfdx', '-e', '.blood'), ('checkout', '-q', '--detach', base)):
        g = git(*step, cwd=L)
        if g.returncode:
            return give_up(group, 'the landing folder cannot show the trunk', g.stderr)
    taken = []
    for r in list(group):
        wrong = merge(r)
        if wrong is None:
            taken.append(r)
        elif not taken:
            conflict(r, wrong)
        # Else perhaps only with one that lands right now: its turn comes next.
    if not taken:
        return True
    open(log, 'w').close()
    if os.path.exists(L + '/scripts/gallery.py'):
        run(['python3', 'scripts/gallery.py'], log, 120)
    run([S + '/bb', 'blood', 'pkg', 'lock', '--offline'], log, 300) and run([S + '/bb', 'blood', 'pkg', 'lock'], log, 300)
    run([S + '/bb', 'blood', 'pkg', 'fetch'], log, 300)  # a new folder or a new dependency has nothing yet
    if out('status', '--short', cwd=L):
        git('add', '-A', cwd=L)
        git('commit', '-qm', f'Write the generated files again{TRAILER}', cwd=L)
    # The hosts of other systems, which no test builds, as far as this machine has the compilers. $S/hosts.env can name
    # what they need: GNUSTEP_ROOT=... and ANDROID_JAR=..., one in a line.
    hosts = 'scripts/check-hosts.sh'
    if os.path.exists(S + '/hosts.env'):
        os.environ.update(l.strip().split('=', 1) for l in open(S + '/hosts.env') if '=' in l and not l.startswith('#'))
    for cmd, limit, code, text in ((['blood', 'check'], 1800, 5, 'type check failed'),
                                   ([hosts], 900, 5, 'the host of another system does not compile'), (['blood', 'test'], 5400, 6, 'tests failed')):
        if cmd == [hosts] and not os.path.exists(f'{L}/{hosts}'):
            continue
        cmd[-1] == 'test' and order.say()
        rc = run([S + '/bb', *cmd], log, limit, 'w', base, order)
        if rc in (137, -9):
            note(taken[0]['branch'], 'out of memory, trying once more')
            rc = run([S + '/bb', *cmd], log, limit, 'w', base, order)
        if rc == READY:
            return publish(order)
        if rc == OVERTAKEN:
            order.mine and note(taken[0]['branch'], f'another machine landed after {int(time.time() - start)}s, again from the new trunk')
            return True
        if rc in (124, 137, -9) and not order.mine:  # the fault of this machine, not of a branch
            note(taken[0]['branch'], 'rehearsal given up for lack of memory or time, the next run is that of the turn')
            order.tried |= {r['commit'] for r in group}
            return True
        changed = out('status', '--short', cwd=L)
        if rc == 0 and changed:
            rc, text = 1, 'the tests changed files'
        if rc:
            if len(taken) > 1:
                # Whoever changed a file that the errors name is tried alone; the others go on together. Who passed
                # alone before is not the one, unless two do not fit together: then they land one after the other.
                said = tail(log, 200)
                blamed = [r for r in taken if any(f in said for f in out('diff', '--name-only', f"{base}...{r['commit']}").split())]
                if len(blamed) in (0, len(taken)):
                    blamed = taken
                new = [r for r in blamed if not r.get('sound')]
                note(' + '.join(r['branch'] for r in taken), f'{text} together, tried alone now: ' + ', '.join(r['branch'] for r in new or blamed))
                mark(new or blamed, alone=True, **({} if new else {'clash': True}))
                return True
            saved = f"{log[:-4]}-failed.log"
            os.replace(log, saved)
            finish(taken[0], code, f'{text}, see {saved}' if rc not in (137, -9) else 'killed for lack of memory twice, land again',
                   (changed + '\n' if changed else '') + tail(saved, 60))
            return True
    counts = open(log).read().strip().splitlines()[-1:] or ['']
    order.tried |= {r['commit'] for r in group}
    p, own = order.proved, order.mine
    if p and p['base'] == base and len(p['taken']) > len(taken):
        note(taken[0]['branch'], f'passes alone on {base[:7]}, waits for the turn')
        taken[0].get('clash') or mark(taken, alone=False, sound=True)
        return True
    order.proved = {'own': own, 'base': base, 'head': out('rev-parse', 'HEAD', cwd=L), 'taken': taken, 'counts': counts[0], 'time': int(time.time() - start)}
    if order.poll():
        return publish(order)
    note(' + '.join(r['branch'] for r in taken), f"proved on {base[:7]} in {order.proved['time']}s, waits for the turn")
    if taken[0].get('alone') and not taken[0].get('clash'):
        mark(taken, alone=False, sound=True)
    return True


def publish(order):
    """Pushes what is proved. If that was so before the turn began, the turn goes on with what else waits."""
    p, order.proved = order.proved, None
    head, taken = p['head'], p['taken']
    for i in range(5):
        g = git('push', 'origin', f'{head}:refs/heads/{TRUNK}')
        if g.returncode == 0 or 'rejected' in g.stderr or 'non-fast-forward' in g.stderr:
            break
        time.sleep(2 ** i)
    if g.returncode and 'rejected' not in g.stderr:
        return give_up(taken, 'the push failed', g.stderr[-1500:])
    if g.returncode:
        note(taken[0]['branch'], 'another machine landed meanwhile, again from the new trunk')
        return True
    moved = git('merge', '-q', '--ff-only', head)
    if moved.returncode:
        note(taken[0]['branch'], f'landed, but the checkout in {R} did not move: {moved.stderr.strip()[:200]}')
    others = len(taken) - 1
    for r in taken:
        finish(r, 0, f"landed {head[:7]} | {p['counts']} | {p['time']}s" + (f' | together with {others} more' if others else ''))
    return not p['own'] and bool(waiting())


def call():
    """What an agent starts. The work is done by a process of its own, so that no limit of the caller ends it."""
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
    w, start, p = os.path.realpath(sys.argv[1]), time.time(), None
    what = (out('branch', '--show-current', cwd=w), out('rev-parse', 'HEAD', cwd=w))
    os.makedirs(Q, exist_ok=True)
    same = [r for r in waiting() if (r['branch'], r['commit']) == what and r.get('out')]
    if same and not out('status', '--short', cwd=w):
        said, pid = same[-1]['out'], same[-1]['pid']
        print('waits already, since', time.strftime('%H:%M', time.gmtime(os.stat(said).st_ctime)), flush=True)
    else:
        said = f'{S}/tmp/call-{time.time_ns()}.out'
        p = subprocess.Popen([sys.executable, os.path.abspath(__file__), w], stdout=open(said, 'w'), stderr=subprocess.STDOUT,
                             stdin=subprocess.DEVNULL, env={**os.environ, 'LAND_OUT': said}, start_new_session=True)
        pid = p.pid

    def stop(*_):
        alive(pid) and os.kill(pid, signal.SIGTERM)
        p and p.wait()
        sys.exit(143)
    signal.signal(signal.SIGTERM, stop)
    while p.poll() is None if p else alive(pid):
        if time.time() - start > CALL:
            print('It still waits and keeps its place. Call this again with the same worktree to hear the end.')
            return 75
        time.sleep(0.5)
    text = open(said).read()
    code = re.search(r'\nexit (\d+)\n$', text)
    print(text[:code.start()] if code else text)
    return int(code[1]) if code else (p.returncode if p else 7)


def work():
    w = os.path.realpath(sys.argv[1])
    b = out('branch', '--show-current', cwd=w)
    if b in ('', 'main', TRUNK):
        print('not on a branch of your own')
        return 2
    open_files = out('status', '--short', cwd=w)
    if open_files:
        print(open_files[:600], '\ncommit first')
        return 2
    c = out('rev-parse', 'HEAD', cwd=w)
    git('fetch', '-q', 'origin', TRUNK)
    if git('merge-base', '--is-ancestor', c, f'origin/{TRUNK}').returncode == 0:
        print(f'nothing to land: {c[:7]} is in the trunk already')
        return 0
    os.makedirs(Q, exist_ok=True)
    req = {'branch': b, 'commit': c, 'worktree': w, 'pid': os.getpid(), 'out': os.environ.get('LAND_OUT'), 'file': f'{Q}/{time.time_ns()}-{b.replace("/", "-")}.json'}
    with open(req['file'] + '.tmp', 'w') as f:
        json.dump(req, f)
    os.replace(req['file'] + '.tmp', req['file'])
    lock = open(S + '/land.lock', 'a')
    os.set_inheritable(lock.fileno(), True)
    done = req['file'] + '.done'
    order = Order()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    while not os.path.exists(done):
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:  # another call works for all
            time.sleep(2)
            continue
        try:
            while not os.path.exists(done):
                if not os.path.exists(req['file']):
                    print('the request is gone: call this again')
                    return 7
                again = land(order)
                if order.mine and (not again or order.me not in order.writes):
                    order.leave()  # one that only reads looks again whether it still has the turn
        finally:
            order.mine and not waiting() and order.leave()  # else the next call here goes on with the turn
            fcntl.flock(lock, fcntl.LOCK_UN)
    r = json.load(open(done))
    os.remove(done)
    if r['detail']:
        print(r['detail'])
    print(r['line'])
    if r['code'] == 0:
        if out('rev-parse', 'HEAD', cwd=w) != c:
            print('Your branch has moved on since: the newer commits are not landed.')
        d = os.statvfs(S)
        if d.f_bavail * d.f_frsize < 24e9:
            subprocess.run(['rm', '-rf', w + '/.blood'])
    return r['code']


def main():
    if 'LAND_OUT' not in os.environ:
        return call()
    code = 7
    try:
        code = work()
    except SystemExit as e:
        code = e.code
    finally:
        print(f'\nexit {code}', flush=True)
    return code


sys.exit(main())
