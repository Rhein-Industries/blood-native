export const meta = {
  name: 'nsh-port-waves',
  description: 'Bring the port to parity: move every component onto the unified core, then build the audited gaps package by package, each landed on nsh-port with all tests and reviewed adversarially',
  phases: [
    { title: 'Join', detail: 'each component branch moves onto the unified core and lands' },
    { title: 'Build', detail: 'one agent per work package, started when what it depends on has landed' },
    { title: 'Review', detail: 'a fresh agent compares with nsh, breaks it, repairs it and lands the repairs' },
    { title: 'Check', detail: 'the whole tree with all components, used as a person would' },
  ],
}
const S = '/tmp/claude-0/s/582132403189/scratchpad'
const PACKAGES = /*PACKAGES*/
const JOINS = /*JOINS*/
const REPORT = {
  type: 'object',
  required: ['summary', 'done', 'not_done', 'run_here', 'only_compiled', 'tests_added', 'landed', 'open_issues', 'for_others'],
  properties: {
    summary: { type: 'string', description: 'three plain sentences' },
    done: { type: 'array', items: { type: 'string' }, description: 'gaps closed, one line each' },
    not_done: { type: 'array', items: { type: 'string' }, description: 'gaps still open, with the reason' },
    run_here: { type: 'array', items: { type: 'string' }, description: 'what was really executed or looked at, with counts' },
    only_compiled: { type: 'array', items: { type: 'string' }, description: 'what was compiled or read only, never run' },
    tests_added: { type: 'integer' },
    landed: { type: 'string', description: 'the hash that land.sh printed, or why it did not land' },
    open_issues: { type: 'array', items: { type: 'string' } },
    for_others: { type: 'array', items: { type: 'string' }, description: 'what other packages or hosts have to do because of this one' },
  },
}
const rules = (tree, branch) => `Read first, completely: ${S}/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and ${S}/CORE.md if it exists. The trunk is the branch \`nsh-port\`, checked out in /home/user/blood-native; never edit or commit there. Your worktree is ${tree} on the branch ${branch}, your temporary folder ${S}/tmp/${branch.replace('port/', '')} (make it). Start every command with \`cd ${tree} &&\`. nsh is in ${S}/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for some 30 agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: \`${S}/land.sh ${tree}\` (in the background, up to 2 hours; it queues, merges the trunk into your branch, checks and tests everything, moves the trunk and pushes). Commit first. Exit 3 is a conflict: \`git merge nsh-port\`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch \`main\`. Your reply is data for the coordinator, not a message to a person.`
const WAIT = w => w.length ? `First wait for the agents that still work on what you need: ${w.map(([run, label]) => `\`${S}/waitfor.sh ${run} "${label}"\``).join(', ')} (in the background with the longest limit, again if it runs out; after 5 hours look at the branch and go on with what is there). ` : ''
const join = t => {
  const tree = `${S}/wt/c-${t}`, branch = `port/c-${t}`
  return `You move one finished component track of \`blood-native\` (a port of Native Shell, nsh, to Blood) onto the unified core and land it: ${branch}.
${rules(tree, branch)}

${WAIT([['wf_3d79d267-df3', `review ${t}`]])}Its reports: \`python3 ${S}/reports.py wf_3d79d267-df3 "${t}"\`. Then:
1. \`git merge nsh-port\`. The unified core has already taken in what this branch added to \`native/\`, \`desktop/\`, \`packages/rig\` and \`packages/kept\`, partly under other names: take the trunk's side there and adapt the component (${S}/CORE.md has a table of old and new names; ${S}/adapt/ may hold a ready patch). If the core truly lacks something, add it again on top, the smallest way, with a test. In model packages keep both sides' repairs.
2. Remove work-arounds that the core made needless (it mirrors rows for right-to-left text now, wraps rows, reports focus correctly, sends wheel, keys and drags to nodes that want them).
3. Run its tests and lint, build the gallery, drive its page in a real window with mouse and keyboard, light and dark, and look at the pictures. Repair what is broken.
4. Land. Return the report.`
}
const build = p => {
  const tree = `${S}/wt/w-${p.slug}`, branch = `port/w-${p.slug}`
  return `You build one work package of \`blood-native\`, a port of Native Shell (nsh, Apache-2.0) to the Blood programming language, on the way to parity with nsh.
${rules(tree, branch)}
Make the worktree: \`git -C /home/user/blood-native worktree add -b ${branch} ${tree} nsh-port\` (if it exists, an earlier agent stopped half way: read git log and the open files and continue from there).

WORK PACKAGE "${p.name}": ${p.goal}
What it has to give:
${p.features.map(f => `- ${f}`).join('\n')}
The audited gaps behind it, each with nsh's file and line and what we lacked at the time: \`python3 ${S}/gap.py "${p.name}"\`. Read all of them. Everything marked essential or useful has to be done, marginal ones where they are small. The audit is some hours old: look first whether the trunk has it by now. If a gap makes no sense for a compiled language or is wrong, say so instead of building it.
nsh's sources: ${p.sources.join('; ')}
You may change: ${p.touches.join('; ')}. Others work in the other folders at this moment. If you need a small change elsewhere, make it in a commit of its own and name it in \`for_others\`.
What can be tested here: ${p.here}
${WAIT(p.wait)}${p.merge.length ? `Then merge ${[...new Set(p.merge)].join(', ')} first: that work is not in the trunk yet (in native/, packages/rig and packages/kept the trunk's side wins, then adapt).` : ''}

Design from what an app author writes: look at how nsh's docs use the feature, then find the form that is natural in Blood and fits the rest of the library. Compile and run early. Tests check behavior; what draws is looked at in a real window. It is a public library: complete, correct, readable, each public name with a doc line, no stubs that pretend to work, honest words about what was never run. Land it as soon as it is complete and tested, since other packages wait for it; land again if you improve it. Then return the report.`
}
const review = (p, r) => {
  const tree = `${S}/wt/w-${p.slug}`, branch = `port/w-${p.slug}`
  return `You review and repair one work package of \`blood-native\`, a port of Native Shell (nsh) to Blood, with fresh eyes. It has landed already and others build on it: do not rename public things without need, and land your repairs.
${rules(tree, branch)}

WORK PACKAGE "${p.name}": ${p.goal}
It had to give:
${p.features.map(f => `- ${f}`).join('\n')}
Audited gaps: \`python3 ${S}/gap.py "${p.name}"\`. nsh's sources: ${p.sources.join('; ')}. It may change: ${p.touches.join('; ')}.
The builder reports: ${JSON.stringify(r)}

Do not trust the report. \`git merge nsh-port\` first. 1) Go gap by gap: open the code, run it, compare with nsh's source for order of events, defaults, edge cases. 2) Use it as an app author would: write a small program with it in your temporary folder; is the form pleasant, are the errors clear? 3) Attack it: empty and huge input, wrong order, removal while something is on its way, failing disks and networks, thousands of repetitions, Unicode and right-to-left text, very small windows. 4) Look at real output where it draws. 5) Repair every defect at its cause and keep a test for it; build what is missing and matters. 6) Correct every claim in docs and report that is not true, above all "run" where it was only compiled. Check the headers of ported files and NOTICE. Then land and return the corrected report.`
}
const results = {}
const landed = {}
const later = []
async function step(prompt, label, phase) {
  const r = await agent(prompt, { label, phase, schema: REPORT })
  if (r) return r
  log(`${label}: stopped early, a second agent continues`)
  return agent(prompt + '\n\nAn earlier agent stopped half way. Look at git log, the uncommitted files and the land log first and continue from there.', { label: `${label}, second try`, phase, schema: REPORT })
}
const joined = {}
const joinOne = t => joined[t] ??= step(join(t), `join ${t}`, 'Join').then(r => { results[`join ${t}`] = r; if (!r) log(`NOT JOINED: ${t}`); return r })
// What can start at once goes first: agents take their places in the order of the calls.
const first = ['core: app life, structure, surroundings', 'background work']
const ready = ['toggles', 'combobox', 'inputs', 'slider', 'small', 'menus', 'hover', 'sheets', 'tabs', 'pickers', 'panes', 'scrolling', 'rich', 'dates']
const second = ['one app for every platform', "web host: today's core", "android host: today's core", "macos host: today's core", 'docs: start here']
const named = n => PACKAGES.find(q => q.name === n)
first.map(n => run(named(n)))
ready.map(joinOne)
second.map(n => run(named(n)))
const joins = JOINS.map(joinOne)
const allJoined = Promise.all(joins).then(async () => {
  const p = { name: 'components in one tree', slug: 'one-tree', wave: 1, goal: 'All components run together on the unified core, look like one library, and have one gallery.', features: ['every component of nsh has a page in examples/gallery and all pages build together', 'every page was opened, used with mouse and keyboard and looked at, light and dark, wide and at 420 points, and defects are repaired', 'duplicate types of the packages (Key, Press, Shortcut, Os, Mods in choices, menus, numbers, keymap; row and item types; placement in panels) are one', 'names, options and messages of the components follow one pattern', 'the examples counter and tasks use base/', 'scripts/check.sh runs everything'], sources: ['website/elements', 'examples/gallery-rs'], touches: ['base/', 'packages/', 'examples/', 'scripts/'], deps: [], wait: [], merge: [], here: 'all of it' }
  results[p.name] = await step(build(p), `build ${p.name}`, 'Check')
})
const joinsDone = () => allJoined
function run(p) {
  return landed[p.name] ??= (async () => {
    if (p.deps.length) await Promise.all(p.deps.map(d => d === 'ALL JOINS' ? joinsDone() : d.startsWith('JOIN ') ? joinOne(d.slice(5)) : run(PACKAGES.find(q => q.name === d))))
    const r = await step(build(p), `build ${p.name}`, 'Build')
    results[p.name] = { built: r }
    if (!r) { log(`NOT BUILT: ${p.name}`); return }
    later.push(step(review(p, r), `review ${p.name}`, 'Review').then(v => { results[p.name].reviewed = v; if (!v) log(`not reviewed: ${p.name}`) }))
  })()
}
await Promise.all([allJoined, ...PACKAGES.map(run)])
await Promise.all(later)
return results
