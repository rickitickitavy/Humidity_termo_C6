#!/usr/bin/env python3
"""Project guard for DeepSeek Harness shell and file-edit hooks.

Port of the Cursor hooks that lived in `.cursor/hooks/`:

* `block-other-projects.py`      -> foreign-project shell / edit paths denied
* `block-master-develop-git.py`  -> git commit/push on protected branches denied
* `block-git-rollback.py`        -> destructive git rollback commands denied
* `ask-before-firmware-upload.py`-> firmware uploads return `ask`

`claude_hook.py` adapts these decisions to the Claude Code PreToolUse protocol
understood by `@deepseek-ai/dsh-hooks-claude-code`.
"""

from __future__ import annotations

import re
import subprocess
from pathlib import Path

PROTECTED = frozenset({"master", "develop", "main"})

NEVER_TOUCH_MSG = (
    "Hard rule: NEVER touch another project. "
    "Stay inside the active workspace only. "
    "Open that project in its own chat if you need to change it. "
    "This cannot be overridden."
)

ROLLBACK_MSG = (
    "Hard rule: NEVER use git for rollback "
    "({reason}). Edit files forward and commit; "
    "do not restore/reset/revert/clean or path-checkout. "
    "This cannot be overridden."
)

# git [-C path] <subcommand>
GIT_PREFIX = r"(?:^|[;&|]\s*|&&\s*)git(?:\s+-C\s+\S+)?"

_ROOT: Path | None = None


def configure_root(root: str | Path) -> Path:
    """Set the active workspace root used by all checks."""
    global _ROOT
    _ROOT = Path(root).expanduser().resolve()
    return _ROOT


def _workspace_root() -> Path:
    if _ROOT is not None:
        return _ROOT
    return Path.cwd().resolve()


def _allow() -> dict:
    return {"permission": "allow", "message": ""}


def _deny(message: str) -> dict:
    return {"permission": "deny", "message": message}


def _ask(message: str) -> dict:
    return {"permission": "ask", "message": message}


def path_outside_workspace(path: Path, roots: list[Path]) -> bool:
    if not roots:
        return False
    try:
        resolved = path.expanduser().resolve()
    except Exception:
        return False
    for root in roots:
        try:
            resolved.relative_to(root)
            return False
        except ValueError:
            continue
    # Only police trees that look like other project checkouts.
    parts = resolved.parts
    if "Projects" not in parts and ".cursor" not in str(resolved):
        return False
    return True


def foreign_paths_in_text(text: str, roots: list[Path]) -> list[str]:
    found: list[str] = []
    # Absolute paths and explicit ../ sibling project references.
    for match in re.finditer(r"(?:/home/[^\s\"';]+|/Users/[^\s\"';]+)", text):
        candidate = match.group(0).rstrip("\"';,)")
        try:
            path = Path(candidate)
        except Exception:
            continue
        if path_outside_workspace(path, roots):
            found.append(candidate)
    # Common sibling under Projects/cpp/home/...
    for match in re.finditer(
        r"(?:^|[\s;|&])(?:cd|pushd)\s+(?:\./)?(?:\.\./)+([A-Za-z0-9._-]+)",
        text,
    ):
        found.append(f"../{match.group(1)}")
    for match in re.finditer(
        r"/Projects/(?:cpp/)?home/([A-Za-z0-9._-]+)",
        text,
    ):
        name = match.group(1)
        for root in roots:
            if root.name == name:
                break
        else:
            found.append(match.group(0))
    return found


def current_branch(cwd: str | None) -> str | None:
    try:
        result = subprocess.run(
            ["git", "rev-parse", "--abbrev-ref", "HEAD"],
            cwd=cwd or None,
            capture_output=True,
            text=True,
            timeout=5,
            check=False,
        )
    except Exception:
        return None
    if result.returncode != 0:
        return None
    name = (result.stdout or "").strip()
    if not name or name == "HEAD":
        return None
    return name


def is_git_commit(command: str) -> bool:
    return bool(
        re.search(rf"{GIT_PREFIX}\s+commit\b", command)
    )


def is_git_push(command: str) -> bool:
    return bool(
        re.search(rf"{GIT_PREFIX}\s+push\b", command)
    )


def push_targets_protected(command: str) -> bool:
    for name in PROTECTED:
        if re.search(rf"(?:^|\s)(?:origin/)?{name}(?:\s|:|$)", command):
            return True
        if re.search(rf":(?:refs/heads/)?{name}\b", command):
            return True
    return False


def is_rollback(command: str) -> str | None:
    """Return a short reason if this is a forbidden git rollback command."""
    if re.search(rf"{GIT_PREFIX}\s+restore\b", command):
        return "git restore"
    if re.search(rf"{GIT_PREFIX}\s+reset\b", command):
        return "git reset"
    if re.search(rf"{GIT_PREFIX}\s+revert\b", command):
        return "git revert"
    if re.search(rf"{GIT_PREFIX}\s+clean\b", command):
        return "git clean"

    if re.search(
        rf"{GIT_PREFIX}\s+(?:checkout|switch)\b[^\n;|&]*?(?:--force|-f|--discard-changes)\b",
        command,
    ):
        return "git checkout/switch -f (discards changes)"

    if re.search(rf"{GIT_PREFIX}\s+checkout\b", command):
        if re.search(rf"{GIT_PREFIX}\s+checkout\b[^\n;|&]*?\s--\s+\S+", command):
            return "git checkout -- <paths> (path restore)"
        if re.search(
            rf"{GIT_PREFIX}\s+checkout\b[^\n;|&]*?(?:--patch|-p)\b",
            command,
        ):
            return "git checkout -p (hunk restore)"

    if re.search(rf"{GIT_PREFIX}\s+switch\b", command):
        if re.search(
            rf"{GIT_PREFIX}\s+switch\b[^\n;|&]*?(?:--discard-changes|-f|--force)\b",
            command,
        ):
            return "git switch -f (discards changes)"

    return None


def is_firmware_upload(command: str) -> bool:
    cmd = command or ""
    if not cmd.strip():
        return False

    # PlatformIO / pio: -t upload, --target upload, uploadfs
    if re.search(r"\b(?:pio|platformio)\b", cmd):
        if re.search(
            r"(?:^|[;&|]\s*|&&\s*)(?:\S+\s+)*(?:-t|--target)\s+upload(?:fs)?\b",
            cmd,
        ):
            return True
        if re.search(r"\brun\b.*\bupload(?:fs)?\b", cmd):
            return True

    # esptool write_flash / erase+write
    if re.search(r"\besptool(?:\.py)?\b", cmd) and re.search(
        r"\b(?:write_flash|erase_flash|erase_region)\b", cmd
    ):
        return True

    # ESP-IDF flash
    if re.search(r"\bidf\.py\b", cmd) and re.search(r"\bflash\b", cmd):
        return True

    # arduino-cli upload
    if re.search(r"\barduino-cli\b", cmd) and re.search(r"\bupload\b", cmd):
        return True

    return False


def bash_decision(command: str, cwd: str | None = None) -> dict:
    """Evaluate one shell command against all project guard rules."""
    if not command or not command.strip():
        return _allow()

    root = _workspace_root()
    roots = [root]

    if isinstance(cwd, str) and cwd.strip():
        cwd_path = Path(cwd).expanduser()
        if path_outside_workspace(cwd_path, roots):
            return _deny(NEVER_TOUCH_MSG + f" (cwd outside workspace: {cwd_path})")

    offenders = foreign_paths_in_text(command, roots)
    if offenders:
        return _deny(NEVER_TOUCH_MSG + f" (foreign path: {offenders[0]})")

    branch = current_branch(cwd)

    if is_git_commit(command):
        if branch in PROTECTED:
            return _deny(
                f"Hard rule: never commit on `{branch}`. "
                "Create/switch to a feature branch first. This cannot be overridden."
            )

    if is_git_push(command):
        if branch in PROTECTED:
            return _deny(
                f"Hard rule: never push while on `{branch}`. "
                "Push from a feature branch only. This cannot be overridden."
            )
        if push_targets_protected(command):
            return _deny(
                "Hard rule: never push to master/develop/main. "
                "Push the feature branch and open a PR. This cannot be overridden."
            )

    reason = is_rollback(command)
    if reason:
        return _deny(ROLLBACK_MSG.format(reason=reason))

    if is_firmware_upload(command):
        return _ask(
            "Hard rule: ask before firmware upload. "
            "Approve only if you want this flash/upload to run on the device now.\n"
            f"Command: {command}"
        )

    return _allow()


def edit_decision(paths: list[str]) -> dict:
    """Deny edits outside the active workspace; allow workspace edits."""
    root = _workspace_root()
    roots = [root]
    for raw in paths:
        if not isinstance(raw, str) or not raw.strip():
            continue
        path = Path(raw).expanduser()
        if not path.is_absolute():
            path = root / path
        if path_outside_workspace(path, roots):
            return _deny(NEVER_TOUCH_MSG + f" (path outside workspace: {raw})")
    return _allow()
