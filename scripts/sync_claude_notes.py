"""Copies Claude Code's local notes for this project into the repo, for cloud sessions (which can't see them).

- The memory notes (~/.claude/projects/<this project>/memory/*.md) go to docs/claude/notes/, as plain Markdown: the
  frontmatter becomes a title and a one-line summary. CLAUDE.md imports them.
- The plans named in PLANS (~/.claude/plans/*.md) go to docs/claude/plans/, the first time only: after that the repo's copy
  is the plan (edit it there).
- Paths to the local plans are rewritten to the copies in the repo.

Run it from anywhere on the machine that has the notes:  python scripts/sync_claude_notes.py
Then commit docs/claude/ (it never deletes a note there that has gone locally: remove those by hand).
"""
import pathlib, re, sys

repo = pathlib.Path(__file__).resolve().parent.parent
home = pathlib.Path.home() / '.claude'
# the project's folder name: its path with ':', '\\' and '/' as '-' (Claude Code's scheme); either case of the drive
candidates = [p for p in (home / 'projects').glob('*') if p.name.lower() == re.sub(r'[:\\/]', '-', str(repo)).lower()]
if not candidates:
    sys.exit('no local Claude Code project folder found for ' + str(repo))
memory = candidates[0] / 'memory'
# the plans for this game (other projects' plans stay out), with the names they get in the repo
PLANS = {
    'proud-toasting-cookie.md': 'electrical-simulation.md',
    'station-next-steps.md': 'station-next-steps.md',
    'content-system.md': 'content-system.md',
    'station-exterior.md': 'station-exterior.md',
    'ships.md': 'ships.md',
    'regions.md': 'regions.md',
    'terrain.md': 'terrain.md',
}

notes_out = repo / 'docs' / 'claude' / 'notes'
plans_out = repo / 'docs' / 'claude' / 'plans'
notes_out.mkdir(parents=True, exist_ok=True)
plans_out.mkdir(parents=True, exist_ok=True)

def local_paths(text):
    # C:\Users\<name>\.claude\plans\x.md (either slash) -> docs/claude/plans/<its name in the repo>
    def plan(m):
        name = m.group(1)
        return 'docs/claude/plans/' + PLANS.get(name, name)
    return re.sub(r'[A-Za-z]:[\\/]Users[\\/][^\\/`\s]+[\\/]\.claude[\\/]plans[\\/]([\w.-]+\.md)', plan, text)

written = []
for note in sorted(memory.glob('*.md')):
    if note.name == 'MEMORY.md':
        continue
    text = note.read_text(encoding='utf-8')
    title, summary, body = note.stem, '', text
    m = re.match(r'^---\n(.*?)\n---\n(.*)$', text.replace('\r\n', '\n'), re.S)
    if m:
        front, body = m.group(1), m.group(2)
        n = re.search(r'^name:\s*(.+)$', front, re.M)
        d = re.search(r'^description:\s*"?(.*?)"?\s*$', front, re.M)
        title = n.group(1).strip() if n else title
        summary = d.group(1).strip() if d else ''
    out = '# ' + title + '\n\n' + (summary + '\n\n' if summary else '') + local_paths(body.strip()) + '\n'
    (notes_out / note.name).write_text(out, encoding='utf-8', newline='\n')
    written.append('notes/' + note.name)

for local, name in PLANS.items():
    src = home / 'plans' / local
    # a plan already in the repo is the one kept up to date there (by cloud and local sessions alike): never overwritten
    if src.exists() and not (plans_out / name).exists():
        (plans_out / name).write_text(local_paths(src.read_text(encoding='utf-8')), encoding='utf-8', newline='\n')
        written.append('plans/' + name)

print('wrote', len(written), 'files to docs/claude/:', ', '.join(written))
