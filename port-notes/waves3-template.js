export const meta = {
  name: 'nsh-port-waves-3',
  description: 'Bring the port to parity: move every component onto the unified core, then build the audited gaps package by package, each landed on nsh-port with all tests and reviewed adversarially',
  phases: [
    { title: 'Join', detail: 'each component branch moves onto the unified core and lands' },
    { title: 'Build', detail: 'one agent per work package, started when what it depends on has landed' },
    { title: 'Review', detail: 'a fresh agent compares with nsh, breaks it, repairs it and lands the repairs' },
    { title: 'Wait', detail: 'what other machines have to land first' },
    { title: 'Check', detail: 'the whole tree with all components, used as a person would' },
  ],
}
const S = '/tmp/claude-0/s/582132403189/scratchpad'
const PACKAGES = /*PACKAGES*/
const JOINS = /*JOINS*/
// Four machines share the work: A core, components, editors; B Linux, Windows, terminal; C Apple and Android; D web, tools, services, docs.
const ME = (args && args.machine) || 'A'
const SKIP = new Set((args && args.landed) || [])
const CUT = { built: ['textview', 'diff'], reviewed: ['dnd', 'system', 'chrome', 'terminal', 'plot', 'table', 'editor', 'tree', 'textview', 'diff'] }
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
const rules = (tree, branch) => `Read first, completely: ${S}/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and ${S}/CORE.md if it exists. The trunk is the branch \`nsh-port\`, checked out in /home/user/blood-native; never edit or commit there. Three other machines land on the same trunk: \`${S}/sync.sh\` brings the local one up to date; run it before you make a worktree or merge \`nsh-port\`. Your worktree is ${tree} on the branch ${branch}, your temporary folder ${S}/tmp/${branch.replace('port/', '')} (make it). Start every command with \`cd ${tree} &&\`. nsh is in ${S}/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for eight agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: \`${S}/land.sh ${tree}\` (in the background, up to 2 hours; it queues, lands everything that waits here together, checks and tests the whole tree and pushes; you can go on working meanwhile). Commit first. Exit 3 is a conflict: \`${S}/sync.sh; git merge nsh-port\`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch \`main\`. Your reply is data for the coordinator, not a message to a person.`
const join = t => {
  const tree = `${S}/wt/c-${t}`, branch = `port/c-${t}`
  return `You move one finished component track of \`blood-native\` (a port of Native Shell, nsh, to Blood) onto the unified core and land it: ${branch}.
${rules(tree, branch)}

${CUT.built.includes(t) ? 'Its BUILDER was cut off half way: finish the component first (part three of PORTING.md; its task is in /root/.claude/projects/-home-user/ee03797a-d37d-5f89-ace3-54035d799d87/workflows/scripts/nsh-port-components-wf_3d79d267-df3.js). ' : ''}${CUT.reviewed.includes(t) ? 'It was NEVER REVIEWED: compare it with nsh option by option and key by key, attack it (huge and empty data, long and right-to-left text, changes while it is open, two with the same key, small windows) and repair what you find. ' : ''}An earlier agent began this very job and was cut off: the worktree may hold open files or a merge under way. Look at \`git status\` and at what it did first and continue from there (a copy is saved in refs/wip/c-${t}). Its reports: \`python3 ${S}/reports.py wf_3d79d267-df3 "${t}"\`. Then:
1. \`git merge nsh-port\`. The unified core has already taken in what this branch added to \`native/\`, \`desktop/\`, \`packages/rig\` and \`packages/kept\`, partly under other names: take the trunk's side there and adapt the component (${S}/CORE.md has a table of old and new names; ${S}/adapt/ may hold a ready patch). If the core truly lacks something, add it again on top, the smallest way, with a test. In model packages keep both sides' repairs.
2. Remove work-arounds that the core made needless (it mirrors rows for right-to-left text now, wraps rows, reports focus correctly, sends wheel, keys and drags to nodes that want them).
3. Run its tests and lint, build the gallery, drive its page in a real window with mouse and keyboard, light and dark, and look at the pictures. Repair what is broken.
4. Land. Return the report.`
}
const build = p => {
  const tree = `${S}/wt/w-${p.slug}`, branch = `port/w-${p.slug}`
  return `You build one work package of \`blood-native\`, a port of Native Shell (nsh, Apache-2.0) to the Blood programming language, on the way to parity with nsh.
${rules(tree, branch)}
Make the worktree: \`${S}/sync.sh; git -C /home/user/blood-native worktree add -b ${branch} ${tree} nsh-port\` (if it exists, an earlier agent stopped half way: read git log and the open files and continue from there).

WORK PACKAGE "${p.name}": ${p.goal}
${p.features.length ? 'What it has to give:' : ''}
${p.features.map(f => `- ${f}`).join('\n')}
${p.features.length ? `The audited gaps behind it, if there are any, each with nsh's file and line and what we lacked at the time: \`python3 ${S}/gap.py "${p.name}"\`. Read all of them. ` : ''}Everything marked essential or useful has to be done, marginal ones where they are small. The audit is some hours old: look first whether the trunk has it by now. If a gap makes no sense for a compiled language or is wrong, say so instead of building it.
nsh's sources: ${p.sources.join('; ')}
You may change: ${p.touches.join('; ')}. Others work in the other folders at this moment. If you need a small change elsewhere, make it in a commit of its own and name it in \`for_others\`.
What can be tested here: ${p.here}
${p.merge.length ? `Then merge ${[...new Set(p.merge)].join(', ')} first: that work is not in the trunk yet (in native/, packages/rig and packages/kept the trunk's side wins, then adapt).` : ''}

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
// At most eight at a time: the machine has four cores, and more agents only wait for the compiler.
let busy = 0, dead = 0, halted = false
const line = [], notStarted = []
const enter = () => busy < 8 ? (busy++, Promise.resolve()) : new Promise(r => line.push(r))
const leave = () => { const n = line.shift(); n ? n() : busy-- }
async function once(prompt, label, phase) {
  await enter()
  try {
    if (halted) { notStarted.push(label); return null }
    const r = await agent(prompt, { label, phase, schema: REPORT })
    if (r) dead = 0
    else if (++dead >= 3 && !halted) { halted = true; log('Three agents in a row could not run: stopping here instead of failing through the rest') }
    return r
  } finally { leave() }
}
async function step(prompt, label, phase) {
  const r = await once(prompt, label, phase)
  if (r || halted) return r
  log(`${label}: stopped early, a second agent continues`)
  return once(prompt + '\n\nAn earlier agent stopped half way. Look at git log, the uncommitted files and the land log first and continue from there.', `${label}, second try`, phase)
}
const joined = {}
// What other machines land: one small agent watches the trunk and says which of the awaited branches have arrived.
const awaited = {}
const arrive = {}
let watching = false, blind = 0
const elsewhere = slug => awaited[slug] ??= new Promise(r => { arrive[slug] = r }).then(() => { delete arrive[slug] })
const settle = slugs => slugs.forEach(s => arrive[s] && arrive[s]())
async function watch() {
  if (watching) return
  watching = true
  while (Object.keys(arrive).length && !halted) {
    const want = Object.keys(arrive)
    const r = await agent(`Run exactly this command with the Bash tool, timeout 600000, in the foreground: \`${S}/landed.sh --wait ${want.join(' ')}\`
It blocks for up to nine minutes. While it prints NOTHING YET, run it again, up to 4 times in all. As soon as it prints names, stop. Return the printed names, one per entry, or an empty list after the fourth try. Do nothing else: read no files, change nothing.`,
      { label: `waiting for other machines (${want.length})`, phase: 'Wait', effort: 'low', schema: { type: 'object', required: ['landed'], properties: { landed: { type: 'array', items: { type: 'string' } } } } })
    const got = ((r && r.landed) || []).filter(s => want.includes(s))
    if (got.length) { blind = 0; settle(got) }
    else if (++blind >= 14) { log(`Not seen on the trunk after a long wait, going on without: ${want.join(', ')}`); blind = 0; settle(want) }
    await null
  }
  watching = false
  if (halted) settle(Object.keys(arrive)) // nobody waits for what will not come
}
const away = async slugs => { const w = slugs.map(elsewhere); watch(); await Promise.all(w) }
const joinOne = t => joined[t] ??= SKIP.has(`join ${t}`) ? Promise.resolve('landed before') : ME !== 'A' ? away([`c-${t}`]) : step(join(t), `join ${t}`, 'Join').then(r => { results[`join ${t}`] = r; if (!r) log(`NOT JOINED: ${t}`); return r })
// What can start at once goes first: agents take their places in the order of the calls.
const named = n => PACKAGES.find(q => q.name === n)
const mine = PACKAGES.filter(p => p.m === ME)
if (ME === 'A') {
  // Other machines wait for these.
  joinOne('system')
  run(named('core: app life, structure, surroundings'))
  run(named('background work'))
  JOINS.map(joinOne)
}
let every
const allJoins = () => every ??= Promise.all(JOINS.map(joinOne))
const allJoined = ME !== 'A' ? null : allJoins().then(async () => {
  if (SKIP.has('components in one tree')) return
  if (halted) return
  const p = { name: 'components in one tree', slug: 'one-tree', wave: 1, goal: 'All components run together on the unified core, look like one library, and have one gallery.', features: ['every component of nsh has a page in examples/gallery and all pages build together', 'every page was opened, used with mouse and keyboard and looked at, light and dark, wide and at 420 points, and defects are repaired', 'duplicate types of the packages (Key, Press, Shortcut, Os, Mods in choices, menus, numbers, keymap; row and item types; placement in panels) are one', 'names, options and messages of the components follow one pattern', 'the examples counter and tasks use base/', 'scripts/check.sh runs everything'], sources: ['website/elements', 'examples/gallery-rs'], touches: ['base/', 'packages/', 'examples/', 'scripts/'], deps: [], wait: [], merge: [], here: 'all of it' }
  results[p.name] = await step(build(p), `build ${p.name}`, 'Check')
})
const joinsDone = () => ME === 'A' ? allJoined : allJoins()
function run(p) {
  return landed[p.name] ??= SKIP.has(p.name) ? Promise.resolve() : p.m !== ME ? away([`w-${p.slug}`]) : (async () => {
    if (p.deps.length) await Promise.all(p.deps.map(d => d === 'ALL JOINS' ? joinsDone() : d.startsWith('JOIN ') ? joinOne(d.slice(5)) : run(PACKAGES.find(q => q.name === d))))
    if (halted) { notStarted.push(`build ${p.name}`); return }
    const r = await step(build(p), `build ${p.name}`, 'Build')
    results[p.name] = { built: r }
    if (!r) { if (!halted) log(`NOT BUILT: ${p.name}`); return }
    later.push(step(review(p, r), `review ${p.name}`, 'Review').then(v => { results[p.name].reviewed = v; if (!v) log(`not reviewed: ${p.name}`) }))
  })()
}
await Promise.all([allJoined, ...mine.map(run)])
await Promise.all(later)
return { halted, notStarted, results }
