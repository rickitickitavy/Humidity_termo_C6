#!/usr/bin/env python3
"""Deny shell work that targets a different project than the active workspace."""

from __future__ import annotations

import json
import os
import re
import sys
from pathlib import Path


MSG = (
    "Hard rule: NEVER touch another project. "
    "Stay inside the active workspace only. "
    "Open that project in its own chat if you need to change it. "
    "This cannot be overridden."
)


def deny(message: str) -> int:
    print(
        json.dumps(
            {
                "permission": "deny",
                "user_message": message,
                "agent_message": message,
            }
        )
    )
    return 0


def allow() -> int:
    print(json.dumps({"permission": "allow"}))
    return 0


def workspace_roots(payload: dict) -> list[Path]:
    roots: list[Path] = []
    for key in ("workspace_roots", "workspaceRoots"):
        value = payload.get(key)
        if isinstance(value, list):
            for item in value:
                if isinstance(item, str) and item.strip():
                    roots.append(Path(item).expanduser().resolve())
        elif isinstance(value, str) and value.strip():
            roots.append(Path(value).expanduser().resolve())
    # Do NOT use PWD — the shell may already be in a foreign tree.
    for env_key in ("CURSOR_PROJECT_DIR", "CURSOR_WORKSPACE"):
        env_val = os.environ.get(env_key)
        if env_val and env_val.strip():
            roots.append(Path(env_val).expanduser().resolve())
    # Deduplicate while preserving order
    unique: list[Path] = []
    seen: set[str] = set()
    for root in roots:
        key = str(root)
        if key not in seen:
            seen.add(key)
            unique.append(root)
    return unique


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
        # ../other-project from workspace parent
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


def main() -> int:
    try:
        payload = json.load(sys.stdin)
    except Exception:
        return allow()

    command = str(payload.get("command") or "")
    cwd_raw = payload.get("cwd") or payload.get("working_directory") or ""
    roots = workspace_roots(payload if isinstance(payload, dict) else {})

    if not command.strip():
        return allow()

    if isinstance(cwd_raw, str) and cwd_raw.strip():
        cwd_path = Path(cwd_raw).expanduser()
        if path_outside_workspace(cwd_path, roots):
            return deny(MSG + f" (cwd outside workspace: {cwd_path})")

    offenders = foreign_paths_in_text(command, roots)
    if offenders:
        return deny(MSG + f" (foreign path: {offenders[0]})")

    return allow()


if __name__ == "__main__":
    raise SystemExit(main())
