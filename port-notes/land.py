#!/usr/bin/env python3
"""land.sh WORKTREE: takes the finished branch of a worktree into the trunk (`nsh-port`) on GitHub.

Run it in the background; go on working meanwhile (only the commit it took is landed). Several machines land on the
same trunk. On each machine one landing runs at a time, in one permanent folder ($S/landing) whose compiler store
still knows what the last landing compiled and proved. It takes all branches that wait here together: merges them onto
the newest trunk, writes the generated files, type-checks and runs ALL tests once, and pushes. If that fails, each
branch is tried alone, so nobody pays for somebody else's fault. The machines take turns (see `Order`), so that none
overtakes another. Whoever has a conflict with the trunk hears it at once, not only when its turn comes.
After it says landed: `git merge nsh-port` before you go on in your worktree.
Exit codes: 0 landed; 2 uncommitted files; 3 conflict with the trunk; 5 type check; 6 tests; 7 trunk or push.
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
MOST = 6    # branches in one landing
LONG = int(os.environ.get('LAND_LONG', 1800))    # seconds of a turn
NEED = int(os.environ.get('LAND_NEED', 720))    # what a landing needs of it
LOOK = float(os.environ.get('LAND_LOOK', 30))    # seconds between two looks at the trunk during the tests


def git(*args, cwd=R):
    return subprocess.run(['git', '-c', 'gc.auto=0', *args], cwd=cwd, text=True, capture_output=True, close_fds=False)


def out(*args, cwd=R):
    return git(*args, cwd=cwd).stdout.strip()


OVERTAKEN = 125


def run(cmd, log, limit, mode='a', base=None):
    """Runs one toolchain command in the landing folder. The lock stays with it should this script be killed.
    With `base` it ends as soon as the trunk on GitHub is elsewhere: what is tested could not be pushed any more."""
    with open(log, mode) as f:
        p = subprocess.Popen(cmd, cwd=L, stdout=f, stderr=subprocess.STDOUT, env={**os.environ, 'BB_NOW': '1'},
                             close_fds=False, start_new_session=True)
        try:
            end = time.time() + limit
            while True:
                try:
                    return p.wait(min(LOOK, limit))
                except subprocess.TimeoutExpired:
                    now = base and out('ls-remote', 'origin', f'refs/heads/{TRUNK}').split()[:1]
                    if time.time() > end or (now and now != [base]):
                        os.killpg(p.pid, signal.SIGKILL)
                        p.wait()
                        return 124 if time.time() > end else OVERTAKEN
        except BaseException:  # this script is told to stop: nothing may go on in the landing folder
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
            raise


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
        return True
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


def alone(reqs):
    for r in reqs:
        r['alone'] = True
        with open(r['file'], 'w') as f:
            json.dump(r, f)


def pick():
    """What lands next on this machine: one that has to be tried alone, or all others together."""
    reqs = waiting()
    return reqs[:1] if reqs and reqs[0].get('alone') else [r for r in reqs if not r.get('alone')][:MOST]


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
    mine = False
    broken = False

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

    def wait(o):
        """The turn of a machine that only reads. One that has no place in the list lands after 10 minutes without."""
        seen, start, told = set(), time.time(), False
        while pick():
            l = o.look()
            now = time.time()
            if o.me in [e['who'] for e in l]:
                start = now
            if not l or (l[0]['who'] == o.me and now - l[0].get('go', now) < LONG - NEED) or now - start > 600:
                o.mine = True
                return True
            if not told:
                note(o.me, 'waiting for its turn, now: ' + ', '.join(e['who'] for e in l))
                told = True
            time.sleep(12)
            if fetch() is None:
                turn_down(seen)
        return False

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
            for e in l:
                if e['who'] == o.me:
                    e['go'] = now
            return l
        if o.mine and not o.broken and o.me in o.writes:
            o.change(how)

    def take(o):
        """Waits until it is this machine's turn. False if nothing is left to land here."""
        if o.mine or o.broken:
            return True
        if o.me not in o.writes:
            fetch() is None and turn_down(set())
            return o.wait()
        told, seen = False, set()
        while True:
            if fetch() is None:
                turn_down(seen)
            if not pick():
                o.leave()
                return False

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
            if l[0]['who'] == o.me:
                o.mine = True
                return True
            if not told:
                note(o.me, 'waiting for the turn after ' + ', '.join(e['who'] for e in l[:[e['who'] for e in l].index(o.me)]))
                told = True
            time.sleep(12)

    def leave(o):
        if not o.broken and o.me in o.writes:
            o.change(lambda l, now: [e for e in l if e['who'] != o.me])
        o.mine = False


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


def land(order):
    """One landing. Returns whether another machine was faster, which happens only to one without an order."""
    start = time.time()
    wrong, group = fetch(), pick()
    if not group:
        return
    if wrong:
        return give_up(group, 'the trunk cannot be fetched', wrong)
    log = f"{S}/tmp/land-{group[0]['branch'].replace('/', '-')}.log"
    base = out('rev-parse', f'refs/remotes/origin/{TRUNK}')
    if not os.path.isdir(L):
        git('worktree', 'add', '-q', '--detach', L, base)
    size = subprocess.run(['du', '-sm', L + '/.blood'], text=True, capture_output=True).stdout.split()
    if size and int(size[0]) > 13000:
        # The oldest goes. Not much: without any of it a landing takes twice as long, and the 6 GB that all checkouts
        # on this machine share count as well.
        run([S + '/bb', 'blood', 'cache', 'prune', '--max-gb', '15'], log, 300)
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
        return
    open(log, 'w').close()
    if os.path.exists(L + '/scripts/gallery.py'):
        run(['python3', 'scripts/gallery.py'], log, 120)
    run([S + '/bb', 'blood', 'pkg', 'lock', '--offline'], log, 300) and run([S + '/bb', 'blood', 'pkg', 'lock'], log, 300)
    run([S + '/bb', 'blood', 'pkg', 'fetch'], log, 300)  # a new folder or a new dependency has nothing yet
    if out('status', '--short', cwd=L):
        git('add', '-A', cwd=L)
        git('commit', '-qm', f'Write the generated files again{TRAILER}', cwd=L)
    for what, limit, code, text in (('check', 1800, 5, 'type check failed'), ('test', 5400, 6, 'tests failed')):
        what == 'test' and order.say()
        rc = run([S + '/bb', 'blood', what], log, limit, 'w', base)
        if rc in (137, -9):
            note(taken[0]['branch'], 'out of memory, trying once more')
            rc = run([S + '/bb', 'blood', what], log, limit, 'w', base)
        if rc == OVERTAKEN:
            note(taken[0]['branch'], f'another machine landed after {int(time.time() - start)}s, again from the new trunk')
            return True
        changed = out('status', '--short', cwd=L)
        if rc == 0 and changed:
            rc, text = 1, 'the tests changed files'
        if rc:
            if len(taken) > 1:
                # Whoever changed a file that the errors name is tried alone; the others go on together.
                said = tail(log, 200)
                blamed = [r for r in taken if any(f in said for f in out('diff', '--name-only', f"{base}...{r['commit']}").split())]
                if len(blamed) in (0, len(taken)):
                    blamed = taken
                note(' + '.join(r['branch'] for r in taken), f'{text} together, tried alone now: ' + ', '.join(r['branch'] for r in blamed))
                return alone(blamed)
            saved = f"{log[:-4]}-failed.log"
            os.replace(log, saved)
            return finish(taken[0], code, f'{text}, see {saved}' if rc not in (137, -9) else 'killed for lack of memory twice, land again',
                          (changed + '\n' if changed else '') + tail(saved, 60))
    head = out('rev-parse', 'HEAD', cwd=L)
    for i in range(5):
        p = git('push', 'origin', f'{head}:refs/heads/{TRUNK}')
        if p.returncode == 0 or 'rejected' in p.stderr or 'non-fast-forward' in p.stderr:
            break
        time.sleep(2 ** i)
    if p.returncode and 'rejected' not in p.stderr:
        return give_up(taken, 'the push failed', p.stderr[-1500:])
    if p.returncode:
        note(taken[0]['branch'], 'another machine landed meanwhile, again from the new trunk')
        return True
    moved = git('merge', '-q', '--ff-only', head)
    if moved.returncode:
        note(taken[0]['branch'], f'landed, but the checkout in {R} did not move: {moved.stderr.strip()[:200]}')
    counts = open(log).read().strip().splitlines()[-1:] or ['']
    others = len(taken) - 1
    for r in taken:
        finish(r, 0, f"landed {head[:7]} | {counts[0]} | {int(time.time() - start)}s" + (f' | together with {others} more' if others else ''))


def main():
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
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
    req = {'branch': b, 'commit': c, 'worktree': w, 'pid': os.getpid(), 'file': f'{Q}/{time.time_ns()}-{b.replace("/", "-")}.json'}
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
                again = order.take() and land(order)
                if order.mine and (not again or order.me not in order.writes):
                    order.leave()  # one that only reads looks again whether it still has the turn
        finally:
            order.mine and order.leave()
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


sys.exit(main())
