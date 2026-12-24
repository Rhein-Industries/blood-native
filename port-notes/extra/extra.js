export const meta = {
  name: 'nsh-port-extra',
  description: 'Work handed over from another machine: component groups moved onto the unified core, and packages built and reviewed',
  phases: [{ title: 'Build' }, { title: 'Review' }],
}
const S = '/tmp/claude-0/s/582132403189/scratchpad'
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
const task = f => `Your task is the file ${S}/extra/${f}.md. Read it completely and do exactly that; it names everything else you need. Return the report it asks for.`
// args: { items: ['c-system', ...] }; those that are packages get a second agent that reviews them.
const PACKAGES = ['style', 'rich-model']
const twice = async (prompt, label, phase) => await agent(prompt, { label, phase, schema: REPORT }) || agent(prompt + ' An earlier agent stopped half way: look at the worktree, git log and the land log first and go on from there.', { label: `${label}, second try`, phase, schema: REPORT })
return await pipeline(args.items,
  f => twice(task(f), PACKAGES.includes(f) ? `build ${f}` : `join ${f}`, 'Build'),
  (r, f) => r && PACKAGES.includes(f) ? twice(`${task(`${f}-review`)}\nThe builder reports: ${JSON.stringify(r)}`, `review ${f}`, 'Review').then(v => ({ item: f, built: r, reviewed: v })) : { item: f, built: r })
