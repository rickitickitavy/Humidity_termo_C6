# Project agent instructions (DeepSeek Harness)

This file is the DeepSeek Harness equivalent of the former `.cursor/rules/` set.
Every section applies to every turn in this repository.

## Hard interaction rules (all projects)

- NEVER touch another project (different workspace/repo). Stay in the active workspace only; a DSH PreToolUse hook (`.dsh/hooks/claude_hook.py` using `.dsh/hooks/guard.py`) also denies foreign-project shell paths — do not bypass it.
- NEVER use git for rollback (`restore`, `reset`, `revert`, `clean`, path `checkout`/`switch -f`). Edit forward and commit instead. A DSH shell hook (`.dsh/hooks/claude_hook.py` using `.dsh/hooks/guard.py`) also denies these commands; do not bypass it.
- NEVER restore a whole file without asking the human first.
- NEVER EVER do an action as a reaction to any question.
- If the human asks any question, you MUST only answer — no edits, no tool side effects, no restores, no git mutations.
- NEVER change behavior the human has described without asking: propose options, describe trade-offs, wait for an explicit choice (see the `no-unilateral-behavior-change` rule + DSH UserPromptSubmit hooks).
- NEVER propose or implement a device-command / Zigbee delivery fix for only one device kind (e.g. On/Off only) unless the human explicitly scopes it that way; default is ALL device kinds (see `all-device-kinds` rule).
- NEVER leave a console UI / live-value / widget fix on only the operator page (`data/index.html`) or only the simple-user page (`data/user.html`); keep both synchronized unless the human explicitly scopes to one page (see `sync-operator-simple-user-ui` rule).
- NEVER commit or push on `master`, `develop`, or `main` — even if the human asks to commit on the current branch. Use a feature branch only. A DSH shell hook also denies these commands; do not bypass it.
- NEVER upload/flash firmware to a device without asking the human first (`pio`/`platformio` upload/uploadfs, `esptool` write/erase flash, `idf.py flash`, `arduino-cli upload`). Build-only is fine. A DSH PreToolUse hook asks for approval; do not bypass it.
- Firmware identity is split: `FIRMWARE_VERSION_HOST` and `FIRMWARE_VERSION_SLAVE` (`MAJOR.MINOR.BUILD`). Do not re-unify them into one shared bump for both chips.
- Every new `/opsx-propose` MUST increase the **host** firmware version build number (third component) in `FIRMWARE_VERSION_HOST` during propose. Bump `FIRMWARE_VERSION_SLAVE` during propose **only** if the proposed change’s implementation will touch slave-side source; otherwise leave slave intact.
- EACH TIME you update project **host or shared** source code because the human asked you to (implement, fix, change behavior), increase `FIRMWARE_VERSION_HOST` **build** by 1 in the same request (`0.2.22` → `0.2.23`). Do not bump major or minor.
- EACH TIME you update project **slave** source code because the human asked you to, increase `FIRMWARE_VERSION_SLAVE` **build** by 1 in the same request. If the request did **not** change slave sources, leave `FIRMWARE_VERSION_SLAVE` intact.
- Skip version bumps only when the repo has no firmware version macros, or when the request edits only rules, skills, docs, or OpenSpec planning with no source change.

Questions → answer only. Explicit tasks → act only within that request.

## Never touch another project (UNVIOLATABLE)

HARD RULE: NEVER touch another project from the active chat/workspace.

### Forbidden without an explicit human open of that project as the workspace

- Editing files under a different repo/project tree
- `cd` / shell / git / build / flash / PlatformIO in a sibling project
- “Quick fix” in zigbee2mqtt / SmartHomeRouter / any other checkout while this chat’s workspace is a different project
- Committing or pushing in another project “while we’re here”

### Required

- Stay inside the **active workspace root** only
- If the needed change belongs elsewhere: stop, say which project, and wait for the human to open that project (or explicitly direct work there in a chat whose workspace is that project)

A DSH PreToolUse hook (`.dsh/hooks/claude_hook.py` + `.dsh/hooks/guard.py`, configured in `.dsh/claude-hooks.json`) also denies foreign-project shell paths. Do not bypass it.

## No unilateral behavior change

NEVER invent, reinterpret, replace, or “fix away” **product behavior on your own authority** when the human did not ask for that change.

### When this blocks (AI-initiated)

Stop, propose options, describe trade-offs, ask, and wait — only when **you** would:

- Change behavior the human already described to something else they did not request
- Pick a product-rule side they have not chosen (triggers, rising-edge vs value-must-change, re-fire, etc.)
- Add or redefine product semantics they never asked for

### When this does NOT block (human-directed)

No extra “approve the behavior” step when the human already directed the change in this conversation. Go ahead and edit code, specs, OpenSpec proposal/design/tasks, or skills that implement **what they asked for**, including:

- `/opsx-propose`, “write the proposal”, “add X”, “fix Y”, “do this in the current change”
- OpenSpec deltas that encode their stated requirements
- Clarifications they already answered (A/B choices, named semantics)

Asking again for approval of their own request is wrong.

### Includes (when AI would invent/replace)

- Rising-edge vs value-must-change vs re-fire-on-same-report style rules
- Trigger, condition, and automation semantics the human stated — do not swap them without asking
- Any conflict between your diagnosis and a human-stated rule — surface the conflict; do not pick a side by implementing

### Also does not block

- Restoring behavior that already matches what the human described
- Pure bugs with no product-rule ambiguity (crash, wrong pointer) when the intended behavior is already explicit
- Formatting, renames with no semantic change

## No commits on protected branches

NEVER run `git commit` or `git push` while HEAD is `master`, `develop`, or `main`.
NEVER push a refspec that updates those branches (`origin master`, `HEAD:master`, etc.).

This applies **even if the user explicitly asks** to commit or push on the current branch when that branch is protected.

Instead: create/switch to a feature branch, commit there, push that branch, open a PR.

A DSH PreToolUse hook (`.dsh/hooks/claude_hook.py` + `.dsh/hooks/guard.py`, configured in `.dsh/claude-hooks.json`) denies these commands.

## Ask before firmware upload

NEVER flash or upload firmware to a device without an **explicit human approval for that upload** in the same turn (chat yes / DSH hook ask approval).

This applies to:

- `pio` / `platformio` `-t upload`, `--target upload`, `uploadfs`
- `esptool` / `esptool.py` `write_flash` / `erase_flash` / `erase_region`
- `idf.py flash`
- `arduino-cli upload`

Build-only (`pio run` without an upload target) is allowed without asking.

Even if the human said “fix it” or “flash it” earlier, still obtain a clear go-ahead before the upload command runs. A DSH PreToolUse hook (`.dsh/hooks/claude_hook.py` + `.dsh/hooks/guard.py`, configured in `.dsh/claude-hooks.json`) returns an `ask` decision for these commands — do not bypass it.

## All device kinds (default scope)

When the human talks about Zigbee (or mixed) devices missing commands, group/automation bursts, delivery, retries, pacing, or “not all devices received the command”:

- Default scope is **ALL device kinds** (On/Off, covering, write-attr, cluster commands, multi-endpoint / multi-channel, and any other command path in the same radio/control stack) — not only On/Off switchers.
- NEVER propose, design, or implement a fix that applies **only** to On/Off (or any other single kind) unless the human **explicitly** says to limit the change to that kind.
- Examples of group/channel talk (“4 relays”, “4 channels of the same device”) are still **all kinds** unless they name a kind restriction.
- Do not offer “On/Off-only” options as the default path; if a kind-limited option exists, label it clearly as scoped and only use it after an explicit human choice.

## Sync operator and simple-user console UI

Operator / base console live view is primarily `data/index.html` (Place and related console rendering). Simple-user consoles are `data/user.html`. Shared styles are often in `data/css/all.css`.

When fixing or changing console widget / binding / live-value / gauge / connection / device-control display behavior:

- ALWAYS apply the same behavioral fix to **both** the operator page and the simple-user page unless the human **explicitly** scopes the change to one page.
- NEVER leave a fix only in `index.html` (or only in `user.html`) when the same rendering or live-value path exists on the other page.
- Before calling a console UI fix done, verify the matching helper/path on the other page (for example reportable param resolution, measurement formatting, gauge styles, connection overlay).
- Shared CSS in `data/css/all.css` that both pages use MUST stay consistent with both pages’ markup/classes.

## Checkbox click target is the square only

A checkbox MUST toggle only when the operator clicks the checkbox **square** itself.

Do **not** wrap the checkbox and its caption in a `<label>` (or otherwise bind the caption click to the input) so that clicking "NOT", "Use condition", "Active", or any other caption text flips the box.

```html
<!-- BAD — whole row toggles -->
<label class="field-check"><input type="checkbox"> Use condition</label>

<!-- GOOD — only the square toggles -->
<div class="field-check">
  <input type="checkbox" id="automationUseCondition">
  <span>Use condition</span>
</div>
```

Checkboxes MUST align to the **left** unless a layout explicitly asks otherwise. Prefer `.field-check`. Do not put a lone checkbox as a stretched child of a column `.field` (browsers center the square in the full-width control).

## Enabled controls are not gray

**NEVER** gray any input, select, textarea, or button that is enabled and editable.

Do **not** use gray / muted / chrome-idle fills or muted text for:

- Enabled buttons (not `:disabled` / `.is-busy` / `.is-disabled`)
- Enabled inputs, selects, and textareas that are **not** `readonly` / `:read-only` / `:disabled`

Those controls MUST use normal interactive colors (`--surface` or accent primary, `--text`, `--border` / `--accent` as appropriate) so they read as editable and clickable. Style `textarea` the same as enabled text inputs — never leave browser-default gray fills on enabled textareas.

Gray / muted / chrome-idle styling is reserved for **disabled** or **readonly** controls only (so operators can tell they cannot edit).

```css
/* BAD — enabled control looks disabled */
button:not(:disabled) { background: var(--chrome-idle); color: var(--muted); }
input:not(:disabled):not(:read-only) { background: color-mix(... var(--muted) ...); }
textarea { /* unstyled → browser gray */ }

/* GOOD — enabled vs readonly */
button:not(:disabled) { background: var(--surface); color: var(--text); }
input, select, textarea { background: var(--bg); color: var(--text); }
input:read-only, input:disabled, textarea:read-only, textarea:disabled {
  background: color-mix(...); color: var(--muted);
}
```

## No pre-add of new entities

ALWAYS add a **new** entity to a list, collection, store, dropdown, cache, table, or any other place **ONLY after the first successful Save**.

### Why

If Add/create persists (or injects) the entity before Save, Cancel is not enough: a page reload still shows the orphan, and the user cannot remove it via Cancel.

### Required pattern

1. **Add** opens an editor with local/in-memory state only (empty name/defaults as designed).
2. **Cancel** discards that state. No create, no delete-of-placeholder, no list row.
3. **Save** is the first API/store write that inserts the entity; then refresh lists from the server/store.
4. Do **not** auto-generate placeholder names (`rule-1`, `Console`, etc.) just to create early.
5. Do **not** inject the unsaved name into other pickers, caches, or sibling dropdowns.

### Forbidden

```text
Add → POST/create in store → open editor → Cancel/reload leaves orphan in collection
```

### Required

```text
Add → open editor (memory only) → Save → then appear in lists/collections everywhere
```

## Recycle-bin remove buttons

When a screen has **many** remove/delete controls (table rows, list rows, action rows, parameter rows, and similar), NEVER use a text button labeled **Remove**, **Delete**, **Remove row**, or similar.

ALWAYS use a **small recycle-bin icon button** (e.g. `🗑` with class `.console-widget-delete-btn` or an equivalent compact icon button). Keep a confirm dialog before deleting persisted entities.

```text
BAD:  [Remove] [Remove] [Remove] …
GOOD: [🗑] [🗑] [🗑] …
```

Text "Delete" / "Remove" on a **single** primary dialog action (e.g. one footer Delete for the whole entity) is allowed when it is not a repeated per-row control.
