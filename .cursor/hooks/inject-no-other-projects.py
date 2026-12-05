#!/usr/bin/env python3
"""Inject never-touch-another-project policy on every user prompt."""

from __future__ import annotations

import json
import sys

CONTEXT = (
    "HARD RULE (all projects, UNVIOLATABLE): NEVER touch another project. "
    "Only edit, build, git, flash, or run tools inside the active workspace "
    "for this chat. Do NOT open, modify, commit, or push sibling repos "
    "(for example zigbee2mqtt / SmartHomeRouter while working in "
    "Humidity_termo_C6). If work belongs elsewhere, stop and tell the human "
    "to open that project in its own chat. A beforeShellExecution hook also "
    "denies foreign-project shell paths — do not bypass."
)


def main() -> int:
    try:
        json.load(sys.stdin)
    except Exception:
        pass
    print(
        json.dumps(
            {
                "continue": True,
                "additional_context": CONTEXT,
            }
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
