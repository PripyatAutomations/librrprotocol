#!/usr/bin/env python3
"""Offline audit of literal wire commands across the split RustyRig sources.

Run from rrpk/src/librrprotocol:
    python3 tests/audit_wire_sources.py
Only Python build/test tooling; not installed or used at application runtime.
Dynamic command expressions are reported separately for manual review.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = json.loads((ROOT / "wire-schema.json").read_text())
OPS = {
    group["command_key"]: set(group["operations"].values()) - {None}
    for group in SCHEMA["groups"] if group.get("command_key")
}
CALL = re.compile(
    r'\bdict_add\s*\(\s*[A-Za-z_]\w*\s*,\s*"(?P<key>[a-z][\w.-]*\.cmd)"\s*,\s*(?P<expr>.*?)\)\s*;',
    re.S,
)
ADMIN_CALL = re.compile(
    r'\b(?:gtk_admin_command_event|routing_admin_command_event)\s*\(\s*'
    r'(?:[A-Za-z_]\w*|NULL)\s*,\s*(?:[A-Za-z_]\w*|NULL)\s*,\s*"([^"]+)"',
    re.S,
)
ADMIN_LIST = re.compile(r'!strcmp\(command,\s*"([^"]+)"\)')
ADMIN_PREFIX = re.compile(r'!strncmp\(command,\s*"([^"]+)"\s*,\s*\d+\)')
IGNORED = {"build", "debian", "tests", "test", "vendor", "ext", ".git"}


def sources(base):
    for suffix in ("*.c", "*.h", "*.inc"):
        for path in base.rglob(suffix):
            if not any(part in IGNORED for part in path.relative_to(base).parts):
                yield path


def command_literals(expr):
    expr = expr.strip()
    if re.fullmatch(r'"[^"]+"', expr):
        return [expr[1:-1]]
    if "?" in expr and ":" in expr:
        return re.findall(r'[?:]\s*"([^"]+)"', expr)
    return []


def main():
    failures = []
    dynamic = []
    scanned = 0
    roots = [ROOT] + [
        ROOT.parent / name for name in
        ("rustyrig-client", "rustyrig-rrserver", "rustyrig-rrbridge")
        if (ROOT.parent / name).is_dir()
    ]
    dispatch = ROOT.parent / "rustyrig-client/rrclient/events.c"
    admin_known = set()
    admin_prefixes = []
    generic_admin = False
    if dispatch.exists():
        text = dispatch.read_text(errors="replace")
        admin_known = set(ADMIN_LIST.findall(text))
        admin_prefixes = ADMIN_PREFIX.findall(text)
        # A single typed admin operation replaces the old action whitelist.
        generic_admin = ('dict_add(message, "talk.cmd", "admin")' in text
                         and 'dict_add(message, "talk.action", command)' in text)

    for base in roots:
        for file in sources(base):
            scanned += 1
            text = file.read_text(errors="replace")
            rel = f"{base.name}/{file.relative_to(base)}"
            for match in CALL.finditer(text):
                key, expr = match["key"], match["expr"]
                # rigctl is an internal server event, not a wire operation.
                if key == "rigctl.cmd":
                    continue
                if key not in OPS:
                    continue
                literals = command_literals(expr)
                line = text.count("\n", 0, match.start()) + 1
                if not literals:
                    dynamic.append(f"{rel}:{line}: {key} = dynamic expression")
                for value in literals:
                    if value not in OPS[key]:
                        failures.append(f"{rel}:{line}: unknown {key}={value}")
            if base.name == "rustyrig-client" and admin_known and not generic_admin and "/gtk/" in "/" + rel:
                for match in ADMIN_CALL.finditer(text):
                    command = match.group(1)
                    if (command not in admin_known
                            and not any(command.startswith(prefix) for prefix in admin_prefixes)
                            and command not in OPS["talk.cmd"]
                            and command not in OPS["sdr.cmd"]):
                        line = text.count("\n", 0, match.start()) + 1
                        failures.append(f"{rel}:{line}: GUI admin command {command} has no dispatcher mapping")

    for item in failures:
        print("FAIL:", item)
    for item in dynamic:
        print("REVIEW:", item)
    print(f"Audited {scanned} source files across {len(roots)} repositories: "
          f"{len(failures)} literal mismatches, {len(dynamic)} dynamic call sites.")
    if len(roots) == 1:
        print("Note: client/server/bridge siblings unavailable; cross-repository audit skipped.")
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
