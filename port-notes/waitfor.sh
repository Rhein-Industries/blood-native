#!/bin/bash
# waitfor.sh RUN LABEL...: ends when every named agent of the run has a result.
run=$1; shift
f=/root/.claude/projects/-home-user/ee03797a-d37d-5f89-ace3-54035d799d87/subagents/workflows/$run/journal.jsonl
until python3 - "$f" "$@" <<'P'
import json,sys
st={};done=set()
for l in open(sys.argv[1]):
    d=json.loads(l)
    if d['type']=='started': st[d['agentId']]=d['label']
    elif d['type']=='result': done.add(st.get(d['agentId']))
sys.exit(0 if all(w in done for w in sys.argv[2:]) else 1)
P
do sleep 20; done
echo "done: $*"
