import json,sys
S='/tmp/claude-0/s/582132403189/scratchpad'
name=sys.argv[1]
for p in json.load(open(S+'/audit/gaps.json')):
    if p['package']!=name: continue
    for w in ('essential','useful','marginal'):
        for g in p['gaps']:
            if g['worth']==w: print(f"[{w}, {g['size']}, {g['status']}] {g['feature']}\n    nsh: {g['nsh']}\n    ours when audited: {g['ours']}\n    lacks: {g['why']}")
    break
else: sys.exit('no such package; names: '+', '.join(p['package'] for p in json.load(open(S+'/audit/gaps.json'))))
