"""Tries land.py (first argument) in a small world of its own: a bare repository as GitHub and a stand-in for the compiler."""
import json,os,shutil,signal,subprocess,sys,time
SCRIPT=os.path.abspath(sys.argv[1]); W=os.environ.get('WORLD','/tmp/claude-0/s/582132403189/scratchpad/tmp/land-world')
STEWARD=os.environ.get('STEWARD','/tmp/claude-0/s/582132403189/scratchpad/steward.py')
def sh(c,cwd=None):
    r=subprocess.run(c,shell=True,cwd=cwd,text=True,capture_output=True)
    if r.returncode: raise SystemExit(f'{c}\n{r.stdout}{r.stderr}')
    return r.stdout.strip()
BB='''#!/bin/bash
S=%s/s
echo "$(date +%%s.%%N) $1 $2 $3 early=${REHEARSAL:-0} $(git log --format=%%s -12 | grep -c "^Merge port")" >> $S/runs
case $1 in scripts/*) exec "$@";; esac
[ "$2" = test ] || exit 0
for i in $(seq ${SECS:-3}0); do sleep 0.1; done
grep -rl BROKEN --include=*.blood . && { echo "failed: some.blood BROKEN in $(grep -rl BROKEN --include=*.blood . | tr '\\n' ' ')"; exit 1; }
if [ -f clash1.blood ] && [ -f clash2.blood ]; then echo "failed: clash1.blood clash2.blood"; exit 1; fi
echo "ok picked=5 passed=5"
''' % W
def world():
    shutil.rmtree(W,ignore_errors=True); os.makedirs(W+'/s/queue'); os.makedirs(W+'/s/tmp')
    sh(f'git init -q --bare {W}/hub.git && git init -q -b nsh-port {W}/r')
    open(W+'/r/a.blood','w').write('a\n'); open(W+'/r/.gitignore','w').write('.blood/\n')
    sh(f'git add -A && git commit -qm base && git remote add origin {W}/hub.git && git push -q origin nsh-port && git push -q origin nsh-port:refs/heads/nsh-port-unfinished',W+'/r')
    open(W+'/s/bb','w').write(BB); os.chmod(W+'/s/bb',0o755)
def branch(name,files):
    w=f'{W}/s/wt-{name}'; sh(f'git worktree add -q -b port/{name} {w} nsh-port',W+'/r')
    for f,x in files.items(): open(f'{w}/{f}','w').write(x)
    sh(f'git add -A && git commit -qm {name}',w); return w
def order(l):
    d=W+'/o'; shutil.rmtree(d,ignore_errors=True); sh(f'git clone -q -b nsh-port-unfinished {W}/hub.git {d}')
    os.makedirs(d+'/port-notes',exist_ok=True); json.dump(l,open(d+'/port-notes/landing-order.json','w'))
    sh('git add -A && (git diff --cached --quiet || git commit -qm order) && git push -q origin HEAD:nsh-port-unfinished',d)
def listed():
    try: return [e['who'] for e in json.loads(sh('git show nsh-port-unfinished:port-notes/landing-order.json',W+'/hub.git'))]
    except SystemExit: return None
def other_lands(name='other'):
    d=W+'/x'; shutil.rmtree(d,ignore_errors=True); sh(f'git clone -q -b nsh-port {W}/hub.git {d}')
    open(f'{d}/{name}.blood','w').write('x\n'); sh(f'git add -A && git commit -qm "{name} landed" && git push -q origin HEAD:nsh-port',d)
def land(w,**env):
    e={**os.environ,'LAND_ROOT':W+'/s','LAND_REPO':W+'/r','LAND_NAME':'A','LAND_LOOK':'0.3','LAND_WAIT':'0.3',**env}
    return subprocess.Popen(['python3',SCRIPT,w],env=e,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
def runs(): return [l.split() for l in open(W+'/s/runs')] if os.path.exists(W+'/s/runs') else []
def tests(): return [r[-2]=='early=1' for r in runs() if r[2]=='test']
def until(f,s=20):
    end=time.time()+s
    while time.time()<end:
        if f(): return True
        time.sleep(0.1)
    raise SystemExit(f'waited in vain; log: {open(W+"/s/land.log").read() if os.path.exists(W+"/s/land.log") else ""} runs {runs()}')
def end(p,code,s=40):
    o=p.communicate(timeout=s)[0]; assert p.returncode==code,(p.returncode,code,o,open(W+'/s/land.log').read()); return o
def files(): return set(sh('git ls-tree --name-only nsh-port',W+'/hub.git').split())
def log(): return open(W+'/s/land.log').read() if os.path.exists(W+'/s/land.log') else ''
B=lambda: {'who':'B','since':time.time(),'first':time.time(),'go':time.time()}
REH=lambda: open(W+'/s/rehearse','w').close()
def t_free():
    "nobody else: lands at once, with full priority"
    end(land(branch('one',{'one.blood':'1'})),0); assert 'one.blood' in files() and tests()==[False] and listed()==[],(tests(),listed())
def t_no_switch():
    "without the switch it only waits"
    order([B()]); p=land(branch('one',{'one.blood':'1'})); time.sleep(4); assert not tests() and 'one.blood' not in files(); assert listed()==['B','A']
    order([{'who':'A','since':0}]); end(p,0); assert tests()==[False]
def t_ready():
    "rehearsed on the trunk of the turn: out right away, without a second run"
    REH(); order([B()]); p=land(branch('one',{'one.blood':'1'})); until(lambda:'proved on' in log()); time.sleep(1.5)
    assert tests()==[True] and 'one.blood' not in files(); order([{'who':'A','since':0}]); t=time.time(); end(p,0); assert time.time()-t<3 and tests()==[True] and 'one.blood' in files() and listed()==[]
def t_moved():
    "another machine landed after the rehearsal: everything runs again, once"
    REH(); order([B()]); p=land(branch('one',{'one.blood':'1'})); until(lambda:'proved on' in log()); other_lands(); time.sleep(1.5); assert tests()==[True]
    order([{'who':'A','since':0}]); end(p,0); assert tests()==[True,False] and {'one.blood','other.blood'}<=files()
def t_moved_during():
    "another machine lands during the rehearsal: it goes on; the turn on the new trunk ends it"
    REH(); order([B()]); p=land(branch('one',{'one.blood':'1'}),SECS='8'); until(tests); other_lands(); time.sleep(2); assert tests()==[True]
    order([{'who':'A','since':0}]); end(p,0); assert tests()==[True,False] and {'one.blood','other.blood'}<=files(); assert 'another machine landed' in log()
def t_during():
    "the turn comes during the rehearsal: the same run goes on and lands"
    REH(); order([B()]); p=land(branch('one',{'one.blood':'1'}),SECS='6'); until(tests); order([{'who':'A','since':0}]); end(p,0); assert tests()==[True] and 'one.blood' in files() and listed()==[]
def t_broken():
    "a broken branch hears it while B is at work; the good one stays and lands later"
    REH(); order([B()]); g=branch('good',{'good.blood':'1'}); b=branch('bad',{'bad.blood':'BROKEN'}); p=land(g); time.sleep(0.2); q=land(b); o=end(q,6); assert 'BROKEN' in o and p.poll() is None and 'good.blood' not in files()
    assert listed()[0]=='B'; order([{'who':'A','since':0}]); end(p,0); assert 'good.blood' in files() and 'bad.blood' not in files()
def t_clash():
    "two that do not fit together: one lands, the other hears it"
    REH(); order([B()]); a=branch('c1',{'clash1.blood':'1'}); b=branch('c2',{'clash2.blood':'1'}); p=land(a); q=land(b); until(lambda:len(tests())>=3); assert not {'clash1.blood','clash2.blood'}&files()
    order([{'who':'A','since':0}]); c=sorted([p.wait(60),q.wait(60)]); assert c==[0,6],(c,log()); assert len({'clash1.blood','clash2.blood'}&files())==1
def t_conflict():
    "a conflict with the trunk is told while waiting"
    order([B()]); w=branch('one',{'a.blood':'mine\n'}); p=land(w); time.sleep(1); other_lands('a'); end(p,3)
def t_later():
    "a branch that comes after the rehearsal is rehearsed too; the turn in between publishes what is proved"
    REH(); order([B()]); p=land(branch('one',{'one.blood':'1'})); until(lambda:'proved on' in log()); q=land(branch('two',{'two.blood':'1'}),SECS='3'); until(lambda:len(tests())==2)
    order([{'who':'A','since':0},B()]); end(p,0); assert 'one.blood' in files(); end(q,0); assert 'two.blood' in files() and listed()==['B']
def t_reader():
    "a machine that only reads the list"
    order([{'who':'A','since':0,'first':time.time(),'go':time.time()},{'who':'C','since':1}]); REH(); w=branch('one',{'one.blood':'1'}); p=land(w,LAND_NAME='C'); until(lambda:'proved on' in log()); assert 'one.blood' not in files(); assert listed()==['A','C']
    order([{'who':'C','since':0,'first':time.time(),'go':time.time()}]); end(p,0); assert tests()==[True] and 'one.blood' in files()
def t_memory():
    "no memory in the rehearsal blames nobody"
    REH(); order([B()]); b=open(W+'/s/bb').read(); open(W+'/s/bb','w').write(b.replace('for i in','[ "$REHEARSAL" ] && exit 137\nfor i in',1)); p=land(branch('one',{'one.blood':'1'})); until(lambda:'rehearsal given up' in log()); time.sleep(1); assert p.poll() is None and tests()==[True,True]
    order([{'who':'A','since':0}]); end(p,0); assert 'one.blood' in files()
def t_steward():
    "one process works for all calls: takes over from a call that is stopped, rehearses, lands, and begins anew with a new script"
    REH(); order([B()]); shutil.copy(SCRIPT,W+'/s/land.py'); p=land(branch('one',{'one.blood':'1'}),SECS='30'); until(tests)
    e={**os.environ,'LAND_ROOT':W+'/s','LAND_REPO':W+'/r','LAND_NAME':'A','LAND_LOOK':'0.3','LAND_WAIT':'0.3','LAND_WRITES':'A'}
    s=subprocess.Popen(['python3',STEWARD],env=e,stdout=open(W+'/s/steward.log','a'),stderr=subprocess.STDOUT); time.sleep(0.5)
    q=land(branch('two',{'two.blood':'1'})); time.sleep(0.5); p.terminate(); assert p.wait(5)==143; until(lambda:'proved on' in log()); assert open(W+'/s/steward.log').read().count('at work')==1
    b=branch('bad',{'bad.blood':'BROKEN'}); end(land(b),6); assert q.poll() is None
    order([{'who':'A','since':0},B()]); end(q,0); assert 'two.blood' in files() and listed()==['B'],listed()
    os.utime(W+'/s/land.py'); until(lambda: open(W+'/s/steward.log').read().count('at work')==2); order([]); end(land(W+'/s/wt-one'),0); assert 'one.blood' in files(),'files'; until(lambda:listed()==[],8)  # the turn is given back just after the answer
    s.terminate(); c=s.wait(5); assert c==143,f'steward ended with {c}'
def t_again():
    "asked to begin anew: the turn stays, the run has the repaired commit, also with a new script"
    order([]); shutil.copy(SCRIPT,W+'/s/land.py'); e={**os.environ,'LAND_ROOT':W+'/s','LAND_REPO':W+'/r','LAND_NAME':'A','LAND_LOOK':'0.3','LAND_WAIT':'0.3','LAND_WRITES':'A','SECS':'4'}
    s=subprocess.Popen(['python3',STEWARD],env=e,stdout=open(W+'/s/steward.log','a'),stderr=subprocess.STDOUT); time.sleep(0.5)
    w=branch('one',{'one.blood':'1'}); p=land(w); until(tests); order([{'who':'A','since':0,'first':time.time(),'go':time.time()},B()])
    for i in '23':
        open(w+'/one.blood','w').write(i); sh('git commit -qam more',w); q=land(w); time.sleep(0.5); n=len(tests()); i=='3' and os.utime(W+'/s/land.py'); s.send_signal(signal.SIGUSR1); until(lambda:len(tests())>n); assert listed()[0]=='A',listed()
    end(q,0); end(p,0); assert sh('git show nsh-port:one.blood',W+'/hub.git')=='3' and len(tests())==3 and open(W+'/s/steward.log').read().count('at work')==2,tests()
    until(lambda:listed()==['B'],8); s.terminate(); assert s.wait(5)==143
def t_third():
    "third in the list: no rehearsal yet; second: it begins"
    REH(); os.makedirs(W+'/s/slots/wait'); open(f'{W}/s/slots/wait/1-{os.getpid()}','w'); C={**B(),'who':'C'}; order([B(),C]); p=land(branch('one',{'one.blood':'1'})); time.sleep(4); assert not tests() and listed()==['B','C','A']
    order([C,{'who':'A','since':0}]); until(lambda:'proved on' in log()); assert tests()==[True]; order([{'who':'A','since':0}]); end(p,0)
def t_quiet():
    "third in the list, but nothing else to do: rehearsal at once"
    REH(); C={**B(),'who':'C'}; order([B(),C]); p=land(branch('one',{'one.blood':'1'})); until(lambda:'proved on' in log()); assert listed()==['B','C','A'] and tests()==[True]; order([{'who':'A','since':0}]); end(p,0)
def t_versions():
    "three commits of one branch: only the newest is tried, all three hear that they landed"
    order([B()]); w=branch('one',{'one.blood':'1'}); ps=[land(w)]
    for i in '23': time.sleep(0.5); open(w+'/one.blood','w').write(i); sh('git commit -qam more',w); ps.append(land(w))
    time.sleep(0.5); order([{'who':'A','since':0}]); [end(p,0) for p in ps]; assert tests()==[False] and sh('git show nsh-port:one.blood',W+'/hub.git')=='3',tests()
def t_versions_bad():
    "the newest one is broken: the older one still lands"
    order([B()]); w=branch('one',{'one.blood':'1'}); p=land(w); time.sleep(0.5); open(w+'/one.blood','w').write('BROKEN'); sh('git commit -qam more',w); q=land(w)
    time.sleep(0.5); order([{'who':'A','since':0}]); end(q,6); end(p,0); assert sh('git show nsh-port:one.blood',W+'/hub.git')=='1'
def t_suspects():
    "two are broken and found in the turn itself: the good one lands first, both hear it when their turn comes"
    order([B()]); b=[land(branch(n,{n+'.blood':'BROKEN'})) for n in ('bad1','bad2')]; g=land(branch('good',{'good.blood':'1'})); time.sleep(1); order([{'who':'A','since':0}]); end(g,0); [end(p,6) for p in b]; assert files()>={'good.blood'} and not files()&{'bad1.blood','bad2.blood'}
def t_hosts():
    "the host of another system does not compile: that branch hears it before any test, the other one lands"
    order([]); w=branch('one',{'win.blood':'1'}); os.mkdir(w+'/scripts'); open(w+'/scripts/check-hosts.sh','w').write('#!/bin/sh\n[ ! -f bad.blood ] || { echo "bad.blood:1: error in $GNUSTEP_ROOT"; exit 1; }\n'); os.chmod(w+'/scripts/check-hosts.sh',0o755); sh('git add -A && git commit -qm hosts',w)
    open(W+'/s/hosts.env','w').write('# what they need\nGNUSTEP_ROOT=/opt/g\n'); end(land(w),0); n=len(tests()); sh('git fetch -q origin nsh-port:refs/heads/seen',W+'/r'); g=land(branch('good',{'good.blood':'1'})); b=land(branch('bad',{'bad.blood':'1'}))
    o=end(b,5); end(g,0); assert '/opt/g' in o and 'does not compile' in log() and 'bad.blood' not in files() and 'good.blood' in files() and len(tests())-n<=2,(o,tests())
def t_limit():
    "the call ends at its limit, or is killed: the branch keeps its place, and the next call hears the end of the same run"
    order([B()]); w=branch('one',{'one.blood':'1'}); o=end(land(w,LAND_CALL='1'),75); assert 'keeps its place' in o
    p=land(w); time.sleep(1); p.kill(); p.wait(); q=land(w); r=land(w); time.sleep(1); assert len([n for n in os.listdir(W+'/s/queue') if n.endswith('.json')])==1; order([{'who':'A','since':0}])
    for x in (q,r): o=end(x,0); assert 'waits already' in o and 'landed' in o,o
    assert tests()==[False] and 'one.blood' in files() and not os.listdir(W+'/s/queue'),(tests(),os.listdir(W+'/s/queue'))
def t_withdrawn():
    "a call that is stopped takes its branch out of the queue, also with a steward"
    order([B()]); shutil.copy(SCRIPT,W+'/s/land.py'); e={**os.environ,'LAND_ROOT':W+'/s','LAND_REPO':W+'/r','LAND_NAME':'A','LAND_LOOK':'0.3','LAND_WAIT':'0.3','LAND_WRITES':'A'}
    s=subprocess.Popen(['python3',STEWARD],env=e,stdout=open(W+'/s/steward.log','a'),stderr=subprocess.STDOUT); time.sleep(0.5); p=land(branch('one',{'one.blood':'1'})); q=land(branch('two',{'two.blood':'1'})); time.sleep(1.5)
    p.terminate(); assert p.wait(5)==143; order([{'who':'A','since':0}]); end(q,0); assert 'two.blood' in files() and 'one.blood' not in files(),files(); s.terminate(); s.wait(5)
def t_taken():
    "the turn is given to B during a run: what it proves waits, B's turn is respected"
    order([{'who':'A','since':0,'first':time.time(),'go':time.time()}]); p=land(branch('one',{'one.blood':'1'}),SECS='3'); until(tests); order([B(),{'who':'A','since':0}])
    until(lambda:'proved on' in log() or p.poll() is not None,15); time.sleep(2); assert p.poll() is None and 'one.blood' not in files() and listed()==['B','A'],(listed(),files()); order([{'who':'A','since':0}]); end(p,0); assert 'one.blood' in files() and tests()==[False],tests()
def t_killed():
    "stopped in a rehearsal: nothing goes on in the folder, the next one can go"
    REH(); order([B()]); w=branch('one',{'one.blood':'1'}); p=land(w,SECS='30'); until(tests); p.terminate(); p.wait(10); time.sleep(0.5); assert not subprocess.run(['pgrep','-f',W+'/s/bb'],capture_output=True).stdout
    os.remove(W+'/s/rehearse'); order([{'who':'A','since':0}]); end(land(w),0)
bad=0; pick=sys.argv[2:]
for n,f in list(globals().items()):
    if n.startswith('t_') and (not pick or n[2:] in pick):
        world(); t=time.time()
        try: f(); print('ok  ',n[2:],f'{time.time()-t:.0f}s -',f.__doc__,flush=True)
        except (Exception,SystemExit) as e: bad+=1; print('FAIL',n[2:],'-',f.__doc__,'\n',type(e).__name__,str(e)[:1500],log(),flush=True)
        for q in os.listdir('/proc'):  # everything of this world, by what it was started with
            try: q.isdigit() and int(q)!=os.getpid() and ('LAND_ROOT='+W+'/s').encode() in open(f'/proc/{q}/environ','rb').read() and os.kill(int(q),9)
            except OSError: pass
print('all ok' if not bad else f'{bad} failed'); sys.exit(bad>0)
