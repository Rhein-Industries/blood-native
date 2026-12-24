import json,re
S='/tmp/claude-0/s/582132403189/scratchpad'
plan=json.load(open(S+'/audit/audit.json'))['plan']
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
            wait.append(RUN[d][0]); merge.append(RUN[d][1])
        elif d.startswith('running: unify') or d=='running: GTK host, completion': pass
        else: raise SystemExit('unknown dependency '+d)
    if p['name'].startswith('system services'): deps.append('JOIN system')
    if p['name']=="web host: today's core": wait.append([H,'review web host']); merge.append('port/h-web')
    slug=re.sub(r'[^a-z0-9]+','-',p['name']).strip('-')[:40].strip('-')
    out.append(dict(name=p['name'],slug=slug,wave=p['wave'],goal=p['goal'],features=p['features'],sources=p['nsh_sources'],touches=p['touches'],deps=deps,wait=wait,merge=merge,here=p['testable_here']))
assert len({o['slug'] for o in out})==len(out)
js=open(S+'/waves-template.js').read().replace('/*PACKAGES*/',json.dumps(out,ensure_ascii=True)).replace('/*JOINS*/',json.dumps(JOINS))
open(S+'/waves.js','w').write(js); print(len(out),'packages',len(JOINS),'joins',len(js),'bytes')
