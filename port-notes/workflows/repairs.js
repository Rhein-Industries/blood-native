export const meta = {
  name: 'audit-repairs',
  description: 'Sonnet 5.6 builders prove and repair the audit findings that no open package covers; a second agent checks each group',
  phases: [
    { title: 'Repair', detail: 'one builder per group: failing test first, then the repair, then landing' },
    { title: 'Check', detail: 'a second agent attacks the repairs and lands what is still wrong' },
  ],
}
const S = '/tmp/claude-0/s/582132403189/scratchpad'
const MODEL = 'claude-sonnet-5-6'
const rules = (tree, branch) => `Read first, completely: ${S}/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and ${S}/CORE.md if it exists. The trunk is the branch \`nsh-port\`, checked out in /home/user/blood-native; never edit or commit there. Three other machines land on the same trunk: \`${S}/sync.sh\` brings the local one up to date; run it before you make a worktree or merge \`nsh-port\`. Your worktree is ${tree} on the branch ${branch}, your temporary folder ${S}/tmp/${branch.replace('port/', '')} (make it). Start every command with \`cd ${tree} &&\`. nsh is in ${S}/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for eight agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: \`${S}/land.sh ${tree}\` (in the background, up to 2 hours; it queues, lands everything that waits here together, checks and tests the whole tree and pushes; you can go on working meanwhile). Commit first. Exit 3 is a conflict: \`${S}/sync.sh; git merge nsh-port\`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch \`main\`. Your reply is data for the coordinator, not a message to a person.`
// Which findings, and where their builder may work.
const GROUPS = (args && args.groups) || [
  ['core-events', 'native/ (events, focus, overlays, touch, keys, moments), base/{drag,sortable,tooltip,dialog,sheet}*.blood, packages/{dnd,keymap,layout,placement}, work/'],
  ['core-lists-text-drawing', 'native/ (letters, places, cells, zoom), base/{list,scroll_area,scrollbar,selectable}*.blood, packages/{rows,scrolling,textview,draw,images,icons}, and small repairs in desktop/host/gtk_{access,canvas,content}.c in commits of their own'],
  ['editors', 'base/{editor,text_view,text_blocks,text_pieces}*.blood, packages/{codeedit,editing,code,textview,markup}'],
  ['components-data', 'base/{button,toggle,switch,checkbox,radio,choice,accordion,collapsible,avatar,progress,link,carousel,number_input,otp_input,slider,table,data_table,tree}*.blood, packages/{numbers,tables,rows}'],
  ['credits', 'NOTICE, LICENSE-*, file headers, packages/bundler (load_notices)'],
]
const DONE = { type: 'object', required: ['group', 'landed', 'findings', 'for_others', 'not_checked'], properties: {
  group: { type: 'string' }, landed: { type: 'string', description: 'commit in the trunk that has it, or why not' },
  findings: { type: 'array', items: { type: 'object', required: ['title', 'result', 'proof'], properties: { title: { type: 'string' },
    result: { enum: ['repaired', 'wrong finding', 'kept on purpose', 'belongs elsewhere', 'still open'] }, proof: { type: 'string', description: 'the test that failed before and passes now, or the reason' } } } },
  for_others: { type: 'array', items: { type: 'string' } }, not_checked: { type: 'array', items: { type: 'string' } } } }
const tree = g => `${S}/wt/r-${g}`, branch = g => `port/r-${g}`
const place = g => `${rules(tree(g), branch(g))}
Make the worktree: \`${S}/sync.sh; git -C /home/user/blood-native worktree add -b ${branch(g)} ${tree(g)} nsh-port\` (if it exists, an earlier agent stopped half way: read git log and the open files and continue from there).`
const repair = ([g, where]) => agent(`You repair defects in \`blood-native\`, a port of Native Shell (nsh, Apache-2.0) to the Blood programming language, on the way to parity with nsh.
${place(g)}

YOUR FINDINGS: ${S}/repairs/${g}.json, each with nsh's file and line, ours, and what a user notices. Two readers saw them in the code, nobody ran them, and the code may have moved on since. You work in: ${where}. Others build larger packages in the same folders at this moment (looks and parts of components): keep repairs small and local, no renaming, no moving of code, no new layout of files.${g === 'credits' ? `
For licences: open the original (the project's own repository or registry page) and copy its copyright line and licence text exactly; never write a licence from memory. If a source cannot be reached, say so in the report instead of guessing. Check the claim "by way of nsh" in nsh's own files first.` : ''}
For each finding, most important first: 1) read both places again; 2) write a small test that shows the fault and see it fail (a picture or a run in a real window where a test cannot show it); 3) repair it at its cause, the way nsh behaves, unless our docs give a reason for the difference; 4) keep the test. If the finding is wrong, or ours is better on purpose, change nothing and say why; if a default differs without a reason, take nsh's and correct the docs and the gallery. If the repair belongs in a folder of another machine, describe it in for_others. Do all essential and useful ones and the marginal ones that are small.
Land in steps: the first landing as soon as the essential and the first useful ones are done, the rest afterwards. Return the report.`, { label: `repair ${g}`, phase: 'Repair', schema: DONE, model: MODEL })
const check = (r, [g, where]) => r && g !== 'credits' ? agent(`You check the repairs of another agent in \`blood-native\`, a port of Native Shell (nsh) to Blood, with fresh eyes. They have landed.
${place(g)}

The findings: ${S}/repairs/${g}.json. The report: ${JSON.stringify(r)}
Do not trust it. Merge \`nsh-port\` first. For each finding called repaired: does the test really show the fault (undo the repair in your worktree and see the test fail, then put it back), does the behavior now match nsh in the cases beside it, did it break a neighbour (the same component with keys, touch, right-to-left, disabled, two at once)? For each called wrong or kept on purpose: is the reason true? Take up what is still open. Work in: ${where}. Repair what you find, with tests, land it, and return the corrected report.`, { label: `check ${g}`, phase: 'Check', schema: DONE, model: MODEL }).then(c => c || r) : r
const all = (await pipeline(GROUPS, repair, check)).filter(Boolean)
const count = k => all.flatMap(r => r.findings).filter(f => f.result === k).length
log(`${count('repaired')} repaired, ${count('wrong finding')} wrong, ${count('kept on purpose')} on purpose, ${count('belongs elsewhere')} elsewhere, ${count('still open')} open`)
return { groups: all.map(r => ({ group: r.group, landed: r.landed })), missing: GROUPS.map(g => g[0]).filter((_, i) => i >= all.length),
  open: all.flatMap(r => r.findings.filter(f => f.result === 'still open' || f.result === 'belongs elsewhere')), for_others: all.flatMap(r => r.for_others), not_checked: all.flatMap(r => r.not_checked) }
