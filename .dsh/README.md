# DeepSeek Harness project agent config

This directory is the in-repo DeepSeek Harness (DSH) setup for this project. It replaces the
project's Cursor rules, hooks, and commands; the old `.cursor/` tree is kept only as a legacy
reference and is not loaded by DSH.

## What lives where

| DSH path | Purpose |
|---|---|
| `AGENTS.md` (repo root) | Project instructions loaded automatically by DSH (`dsh-agent-instructions`). Contains all former `.cursor/rules/*.mdc` rules. |
| `.dsh/skills/<name>/SKILL.md` | DSH skills discovered automatically from the project root. Includes the former `.cursor/skills` skills plus the converted slash commands. |
| `.dsh/claude-hooks.json` | Claude Code-style hook config read by the `@deepseek-ai/dsh-hooks-claude-code` bridge. |
| `.dsh/hooks/claude_hook.py` | PreToolUse bridge for `bash`, `write`, and `edit`; delegates decisions to `guard.py`. |
| `.dsh/hooks/guard.py` | Project guard: foreign-project paths, protected-branch git commit/push, destructive git rollback, and firmware-upload approval. |
| `.dsh/hooks/inject-no-unilateral-behavior.py` | UserPromptSubmit injector for the no-unilateral-behavior-change policy. |
| `.dsh/hooks/inject-no-other-projects.py` | UserPromptSubmit injector for the never-touch-another-project policy. |

## Skills and commands

- Former `.cursor/skills/*` became model-invocable (and user-invocable) skills under
  `.dsh/skills/`: `all-projects`, `web-ui`, and the six `openspec-*` skills.
- Former `.cursor/commands/opsx-*.md` became user-only skills named `opsx-apply`,
  `opsx-archive`, `opsx-explore`, `opsx-propose`, `opsx-sync`, and `opsx-update`
  (`disable-model-invocation: true`, `user-invocable: true`). Invoke them in DSH as
  `/opsx-apply`, `/opsx-archive`, `/opsx-explore`, `/opsx-propose`, `/opsx-sync`, or
  `/opsx-update`.

## Hooks

| Former Cursor hook | DSH equivalent |
|---|---|
| `beforeShellExecution` / `block-other-projects.py` | `PreToolUse` (`bash`, `write`, `edit`) — `guard.bash_decision`, `guard.edit_decision` |
| `beforeShellExecution` / `block-master-develop-git.py` | `PreToolUse` — `guard.bash_decision` |
| `beforeShellExecution` / `block-git-rollback.py` | `PreToolUse` — `guard.bash_decision` |
| `beforeShellExecution` / `ask-before-firmware-upload.py` | `PreToolUse` — `guard.bash_decision` returns `ask` |
| `beforeSubmitPrompt` / `inject-no-unilateral-behavior.py` | `UserPromptSubmit` — `inject-no-unilateral-behavior.py` (Claude Code `additionalContext` schema) |
| `beforeSubmitPrompt` / `inject-no-other-projects.py` | `UserPromptSubmit` — `inject-no-other-projects.py` (Claude Code `additionalContext` schema) |

Hook commands resolve their script through `$CLAUDE_PROJECT_DIR` (the active session workspace) and
guard each script with an existence check, so a project without these scripts simply runs no hooks
instead of returning a blocking exit code. The DSH bridge is mounted by the profile's patch layer
(`~/.dsh/profiles/dsh-tui/cordis.patch.yml` for the `dsh-tui` profile); its `configPath` points at
the portable profile-level `~/.dsh/profiles/dsh-tui/claude-hooks.json`, which mirrors this file's
guarded hook configuration and works across projects. Restart DSH after changing the profile patch
or hook config. DSH's bridge only supports command hooks, so Cursor's user-global prompt-type
`preToolUse` gate (noted in `.cursor/hooks/gate-behavior-change-edits.md`) has no direct bridge
equivalent; its policy is carried by `AGENTS.md`, the `all-projects` skill, and the prompt
injectors.
