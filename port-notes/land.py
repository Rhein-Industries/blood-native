#!/usr/bin/env python3
"""land.sh WORKTREE: takes the finished branch of a worktree into the trunk (`nsh-port`) on GitHub.

Run it in the background; go on working meanwhile (only the commit it took is landed). Several machines land on the
same trunk. On each machine one landing runs at a time, in one permanent folder ($S/landing) whose compiler store
still knows what the last landing compiled and proved. It takes all branches that wait here together: merges them onto
the newest trunk, writes the generated files, type-checks and runs ALL tests once, and pushes. If that fails, each
branch is tried alone, so nobody pays for somebody else's fault. If another machine landed meanwhile, it starts again
from the new trunk. After it says landed: `git merge nsh-port` before you go on in your worktree.
Exit codes: 0 landed; 2 uncommitted files; 3 conflict with the trunk; 5 type check; 6 tests; 7 trunk or push.
"""
import fcntl, json, os, signal, subprocess, sys, time

S = os.environ.get('LAND_ROOT', '/tmp/claude-0/s/582132403189/scratchpad')
R = os.environ.get('LAND_REPO', '/home/user/blood-native')
L, Q = S + '/landing', S + '/queue'
TRUNK = 'nsh-port'
TRAILER = '\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>\nClaude-Session: https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH'
GENERATED = {'package.lock', 'examples/gallery/main.blood'}
MOST = 4    # branches in one landing
ROUNDS = 8  # new starts because another machine was faster


def git(*args, cwd=R):
    return subprocess.run(['git', '-c', 'gc.auto=0', *args], cwd=cwd, text=True, capture_output=True, close_fds=False)


def out(*args, cwd=R):
    return git(*args, cwd=cwd).stdout.strip()


def run(cmd, log, limit, mode='a'):
    """Runs one toolchain command in the landing folder. The lock stays with it should this script be killed."""
    with open(log, mode) as f:
        p = subprocess.Popen(cmd, cwd=L, stdout=f, stderr=subprocess.STDOUT, env={**os.environ, 'BB_NOW': '1'},
                             close_fds=False, start_new_session=True)
        try:
            return p.wait(limit)
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
            return 124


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


def tail(log, n):
    lines = [x for x in open(log, errors='replace').read().splitlines()
             if not x.lstrip().startswith('pass') and not x.endswith('native')]
    return '\n'.join(lines[-n:])


def merge(req):
    """Merges one branch into the landing folder. Says what stands in the way, or None."""
    m = git('merge', '--no-ff', '-m', f"Merge {req['branch']} into {TRUNK}{TRAILER}", req['commit'], cwd=L)
    if m.returncode == 0:
        return None
    files = set(out('diff', '--name-only', '--diff-filter=U', cwd=L).split())
    if files and files <= GENERATED:
        for f in files:
            git('checkout', '--ours', f, cwd=L)
            git('add', f, cwd=L)
        if git('commit', '-qm', f"Merge {req['branch']} into {TRUNK}{TRAILER}", cwd=L).returncode == 0:
            return None
    git('merge', '--abort', cwd=L)
    git('reset', '-q', '--hard', cwd=L)
    return '\n'.join(sorted(files)) or (m.stdout + m.stderr)[-1500:]


def land(group):
    start = time.time()
    log = f"{S}/tmp/land-{group[0]['branch'].replace('/', '-')}.log"
    for turn in range(ROUNDS):
        for i in range(5):
            f = git('fetch', '-q', 'origin', TRUNK)
            if f.returncode == 0:
                break
            time.sleep(2 ** i)
        else:
            return [finish(r, 7, 'the trunk cannot be fetched', f.stderr) for r in group]
        base = out('rev-parse', f'refs/remotes/origin/{TRUNK}')
        if not os.path.isdir(L):
            git('worktree', 'add', '-q', '--detach', L, base)
        size = subprocess.run(['du', '-sm', L + '/.blood'], text=True, capture_output=True).stdout.split()
        if size and int(size[0]) > 9000:
            subprocess.run(['rm', '-rf', L + '/.blood'])
        # The folder shows exactly the trunk: nothing of an earlier landing, the compiler's store kept.
        git('merge', '--abort', cwd=L)
        for step in (('reset', '-q', '--hard'), ('clean', '-qfdx', '-e', '.blood'), ('checkout', '-q', '--detach', base)):
            g = git(*step, cwd=L)
            if g.returncode:
                return [finish(r, 7, 'the landing folder cannot show the trunk', g.stderr) for r in group]
        taken = []
        for r in list(group):
            wrong = merge(r)
            if wrong is None:
                taken.append(r)
            elif not taken:
                group.remove(r)
                finish(r, 3, 'conflict with the trunk',
                       wrong + '\nMerge nsh-port into your branch yourself, resolve, test, and call this again.')
            else:
                group.remove(r)  # perhaps only with one that lands right now: its turn comes next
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
            rc = run([S + '/bb', 'blood', what], log, limit, 'w')
            if rc in (137, -9):
                note(taken[0]['branch'], 'out of memory, trying once more')
                rc = run([S + '/bb', 'blood', what], log, limit, 'w')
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
        if p.returncode == 0:
            break
        if 'rejected' not in p.stderr:
            return [finish(r, 7, 'the push failed', p.stderr[-1500:]) for r in taken]
        note(taken[0]['branch'], 'another machine landed meanwhile, again from the new trunk')
    else:
        return [finish(r, 7, f'another machine was faster {ROUNDS} times, land again') for r in taken]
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
    fcntl.flock(lock, fcntl.LOCK_EX)
    done = req['file'] + '.done'
    while not os.path.exists(done):
        reqs = waiting()
        if not reqs:
            print('the request is gone: call this again')
            return 7
        land([reqs[0]] if reqs[0].get('alone') else [r for r in reqs if not r.get('alone')][:MOST])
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
