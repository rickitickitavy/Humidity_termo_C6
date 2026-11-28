# Cursor project agent config (shared)

This directory is the **in-repo** copy of rules, hooks, and skills that collaborators should use so everyone edits under the same constraints.

Copied from the zigbee2mqtt project dual-copy / base set (zigbee-only and fragile-zones omitted).

## Dual copy

Keep these in sync with the maintainer’s user-global copies when either side changes:

| Project path | Typical user-global mirror |
|--------------|----------------------------|
| `.cursor/rules/all-projects-hard.mdc` | `~/.cursor/rules/all-projects-questions.mdc` |
| `.cursor/rules/no-unilateral-behavior-change.mdc` | `~/.cursor/rules/no-unilateral-behavior-change.mdc` |
| `.cursor/hooks/block-master-develop-git.py` | `~/.cursor/hooks/block-master-develop-git.py` |
| `.cursor/hooks/inject-no-unilateral-behavior.py` | `~/.cursor/hooks/inject-no-unilateral-behavior.py` |
| `.cursor/skills/all-projects/SKILL.md` | `~/.cursor/skills/all-projects/SKILL.md` |
| `.cursor/hooks.json` | merge with `~/.cursor/hooks.json` (project paths use `.cursor/hooks/…`) |

## Hooks (project `.cursor/hooks.json`)

- `beforeShellExecution` — block git commit/push on `master` / `develop` / `main`; block git rollback; ask before firmware upload
- `beforeSubmitPrompt` — inject no-unilateral-behavior policy

After clone, open the project in Cursor so project hooks/rules load. If hooks do not appear, check **Cursor Settings → Hooks** and reload the window.
