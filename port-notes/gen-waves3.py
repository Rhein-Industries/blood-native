import json,re
S='/tmp/claude-0/s/582132403189/scratchpad'
plan=json.load(open(S+'/audit/audit.json'))['plan']
W='/root/.claude/projects/-home-user/ee03797a-d37d-5f89-ace3-54035d799d87/workflows/scripts'
h=open(W+'/nsh-port-hosts-wf_c1fb809c-014.js').read(); w1=open(W+'/nsh-port-wave-1-wf_df2f9881-f51.js').read()
consts=dict(re.findall(r"([A-Z]) = '(crates/[^']+)'",h)); consts['S']=S
def text(src,marker,extra={}):
    j=src.index('`',src.index(marker)); k=j+1
    while src[k]!='`' or src[k-1]=='\\': k+=1
    return re.sub(r'\$\{(\w+)\}',lambda m:{**consts,**extra}.get(m.group(1),m.group(0)),src[j+1:k].replace('\\`','`'))
rich={'B':'crates/nsh-base/src'}
EXTRA=[
 dict(name='core: attacked and proven',slug='core-attack',touches=['native/','packages/rig/','checks/','desktop/host/gtk* (small repairs)'],merge=[],
  goal='The unified core landed without its review. Do it now, with fresh eyes, and repair what you find. An earlier reviewer was cut off: its open files are in the worktree ${S}/wt/core and in the ref refs/wip/core; take what is good.'.replace('${S}',S),
  features=['random trees and random event orders with a fixed seed; nodes removed while an event is on its way; duplicate keys; nested overlays and focus; right to left; hidden nodes; typed text and input methods into drawn surfaces; wire bytes cut short; 10,000 and 100,000 nodes; thousands of updates without growing memory','checks/speed.blood compared with the commit before the core was unified','the known open points at the end of CORE.md that belong to native/','every defect repaired at its cause, with a test'],sources=['crates/nsh-core/src']),
 dict(name='linux host: completion',slug='linux-completion',touches=['desktop/host/gtk*.{c,h}','native/ (only what the wire needs)','checks/'],merge=[],goal=text(h,"'GTK host, completion'"),features=[],sources=['crates/nsh-platform-linux/src'],deps=['linux host: window and keys']),
 dict(name='ios host: first version',slug='ios-host',touches=['mobile/ (not mobile/android)','desktop/host/appkit* (only to share code)'],merge=['port/h-macos'],goal=text(h,"'iOS host (UIKit)'"),features=[],sources=['crates/nsh-platform-ios/src','crates/nsh-platform-apple/src'],deps=["macos host: today's core"]),
 dict(name='agent interface and inspector',slug='agent-interface',touches=['testing/','devtools/ (new)'],merge=['port/h-testing'],goal=text(h,"'agent interface and inspector'")+' An earlier agent was cut off half way: its open files are saved in the ref refs/wip/h-testing.',features=[],sources=['crates/nsh-testing/src','crates/nsh-dev'],deps=["test driver: today's core and answers"]),
 dict(name='rich text model: commands and formats',slug='rich-model',touches=['packages/richtext/'],merge=['port/richtext'],goal=text(w1,'part 2 (read part 1' ) if False else 'Finish the package richtext. '+text(w1[w1.index("['richtext', ["):].split("part 1:",1)[1],"`Package",rich)+' '+text(w1[w1.index("['richtext', ["):].split("part 2 (read",1)[1],"`Package",rich)+' An earlier agent was cut off in part 2: its open files are saved in the ref refs/wip/richtext.',features=[],sources=['crates/nsh-base/src/rich_editor'],deps=['JOIN rich']),
]
P='wf_df2f9881-f51'; H='wf_c1fb809c-014'; C='wf_3d79d267-df3'
JOINS=['toggles','combobox','inputs','slider','small','menus','hover','sheets','tabs','chrome','list','table','tree','dates','pickers','dnd','panes','dock','scrolling','rich','editor','textview','diff','plot','terminal','keys','system']
# what a plan's "running: ..." means: agents to wait for, branches to take
RUN={
 'running: review of the macOS host':([H,'review macOS host (AppKit)'],'port/h-macos'),
 'running: review of the Windows host':([H,'review Windows host (Win32)'],'port/h-windows'),
 'running: review of the terminal host':([H,'review terminal host'],'port/h-tui'),
 'running: review of the Android host':([H,'review Android host'],'port/h-android'),
 'running: agent interface and inspector and its review':([H,'review agent interface and inspector'],'port/h-testing'),
 'running: GTK host, completion and its review':([H,'review GTK host, completion'],'port/h-core'),
 'running: iOS host and its review':([H,'review iOS host (UIKit)'],'port/h-macos'),
 'running: cli 2/2 and its review':([P,'review cli 2/2'],'port/bundler'),
 'running: layout 2/2 review':([P,'review layout 2/2'],'port/layout'),
 'running: tailwind 3/3':([P,'review tailwind 3/3'],'port/css'),
 'running: richtext 2 and 3':([P,'review richtext 3/3'],'port/richtext'),
 'running: codeedit 3/3':([P,'review codeedit 3/3'],'port/editing'),
}
SKIP={'components in one tree','parity check'}
names={p['name'] for p in plan['work_packages']}
out=[]
for p in plan['work_packages']:
    if p['name'] in SKIP: continue
    deps=[];wait=[];merge=[]
    for d in p['depends_on']:
        if d=='components in one tree' or d=='running: builds and reviews of all components': deps.append('ALL JOINS')
        elif d in names: deps.append(d)
        elif d in RUN:
            merge.append(RUN[d][1])
            if 'agent interface' in d and p['name'].startswith('test driver: today'): pass
            elif 'agent interface' in d: deps.append('agent interface and inspector')
            elif 'iOS host' in d: deps.append('ios host: first version')
            elif 'richtext 2' in d: deps.append('rich text model: commands and formats')
        elif d.startswith('running: unify') or d=='running: GTK host, completion': pass
        else: raise SystemExit('unknown dependency '+d)
    if p['name'].startswith('system services'): deps.append('JOIN system')
    if p['name']=="web host: today's core": merge.append('port/h-web')
    if p['name'] in ('linux: surroundings','core: looks, texts, pictures, native elements'): deps.append('linux host: completion')
    slug=re.sub(r'[^a-z0-9]+','-',p['name']).strip('-')[:40].strip('-')
    out.append(dict(name=p['name'],slug=slug,wave=p['wave'],goal=p['goal'],features=p['features'],sources=p['nsh_sources'],touches=p['touches'],deps=deps,wait=wait,merge=merge,here=p['testable_here']))
for e in EXTRA: out.append(dict(wave=1,deps=e.pop('deps',[]),wait=[],here='what this Linux container can run; say plainly what it cannot',**e))
assert len({o['slug'] for o in out})==len(out)

B=["system services: whole interface and linux","linux host: window and keys","linux host: completion","linux: surroundings","linux: input and fields","linux: looks and own widgets","linux: windows, popups, embedding","windows host: today's core","windows: services and surroundings","windows: input and fields","windows: looks and own elements","windows: windows, popups, embedding","terminal host: today's core","terminal: input and surroundings","motion on linux, windows, terminal","sound and video: linux and web","web view: linux and web","shaders: linux and web","shaders everywhere and gpu views"]
C=["macos host: today's core","macos: services and surroundings","macos: input and fields","macos: looks and own views","macos: windows, popups, embedding","ios host: first version","ios: services and surroundings","ios: input and gestures","ios: looks and own views","embedding on ios","android host: today's core","android: services and surroundings","android: input and gestures","android: looks and own views","embedding on android and web","motion on web, android, apple","device services","sound and video: apple, android, windows","web view: apple, android, windows","system navigation on phones"]
D=["one app for every platform","web host: today's core","web: services and surroundings","web: input and fields","web: looks and own elements","requests and sockets","the running app: files, storage, log","requests on apple, android and web","updates, keys and signing","tool: web target and dev server","tool: android packages","tool: apple packages","tool: tests, checks, installing","shipping on windows","test driver: today's core and answers","test driver: stand-ins and gestures","the same tests in real windows","agent interface and inspector","speed tools","docs: start here","docs: guides","docs: a page for each component","docs: platforms, reference, site","examples: whole small apps","add-ons and code updates","publishing to stores","development session","tests on mac, windows and phones"]
names={o['name'] for o in out}
for k,l in (('B',B),('C',C),('D',D)):
    assert not set(l)-names,set(l)-names
for o in out: o['m']=next((k for k,l in (('B',B),('C',C),('D',D)) if o['name'] in l),'A')
from collections import Counter
print(Counter(o['m'] for o in out)); print('A:',[o['name'] for o in out if o['m']=='A'])
js=open(S+'/waves3-template.js').read().replace('/*PACKAGES*/',json.dumps(out,ensure_ascii=True)).replace('/*JOINS*/',json.dumps(JOINS))
open(S+'/workflows/waves3.js','w').write(js); print(len(out),'packages',len(JOINS),'joins',len(js),'bytes')
