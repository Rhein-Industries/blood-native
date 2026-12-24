import json,sys
B="/root/.claude/projects/-home-user/ee03797a-d37d-5f89-ace3-54035d799d87/subagents/workflows/"
full=len(sys.argv)>2
for run in sys.argv[1].split(','):
    st={}; done=set(); seen=[]
    for l in open(B+run+"/journal.jsonl"):
        d=json.loads(l)
        if d['type']=='started': st[d['agentId']]=d['label']; seen.append(d['agentId'])
        elif d['type']=='result':
            done.add(d['agentId'])
            r=d.get('result') or {}
            n=st.get(d['agentId'])
            if full and sys.argv[2] not in n: continue
            if full: print(n, json.dumps(r,indent=1)[:9000]); continue
            if isinstance(r,dict) and 'package' in r: print('done',n,'| tests',r['tests_passed'],r['tests_failed'],'| missing',len(r['missing']),'| open',len(r['open_issues']),'|',str(r['committed'])[:9])
            elif isinstance(r,dict): print('done',n,'|',len(r.get('verified_by_running',[])),'verified |',len(r.get('missing',[])),'missing |',len(r.get('core_changes',[])),'core changes')
            else: print('done',n,type(r))
    print('running:',', '.join(st[a] for a in seen if a not in done))
