#!/usr/bin/env python3
"""Inject never-touch-another-project policy on every user prompt (DSH UserPromptSubmit hook)."""

from __future__ import annotations

import json
import sys

CONTEXT = (
    "HARD RULE (all projects, UNVIOLATABLE): NEVER touch another project. "
    "Only edit, build, git, flash, or run tools inside the active workspace "
    "for this chat. Do NOT open, modify, commit, or push sibling repos "
    "(for example zigbee2mqtt / SmartHomeRouter while working in "
    "Humidity_termo_C6). If work belongs elsewhere, stop and tell the human "
    "to open that project in its own chat. A DSH PreToolUse hook "
    "(.dsh/hooks/claude_hook.py) also denies foreign-project shell paths and "
    "edits — do not bypass."
)


def main() -> int:
    try:
        sys.stdin.read()
    except Exception:
        pass
    print(
        json.dumps(
            {
                "hookSpecificOutput": {
                    "hookEventName": "UserPromptSubmit",
                    "additionalContext": CONTEXT,
                }
            },
            ensure_ascii=False,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
