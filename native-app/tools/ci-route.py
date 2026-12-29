#!/usr/bin/env python3
"""Fail-closed changed-path router for OpenXCloud GitHub Actions CI.

Reads changed repository paths from stdin or --files-from and emits boolean
outputs (host, webos, tizen, android, preview, app) for $GITHUB_OUTPUT or JSON.
Empty inputs, workflow/shared build edits, workflow_dispatch, and unknown paths
fail closed to all build/test jobs enabled.
"""
import argparse
import fnmatch
import json
import os
import sys
from pathlib import Path

FORCE_ALL_EXACT = frozenset((
    ".github/workflows/ci.yml",
    "native-app/CMakeLists.txt",
    "native-app/tools/fetch-deps.sh",
    "native-app/tools/build-deps.sh",
    "native-app/tools/ci-route.py",
    "VERSION",
))

SHARED_EXACT = frozenset((
    "native-app/THIRD_PARTY_NOTICES.md",
    "native-app/LICENSE",
))

SHARED_PREFIXES = (
    "native-app/core/",
    "native-app/adapters/",
    "native-app/app/tv/",
    "native-app/licenses/",
    "native-app/patches/",
    "brand/",
)

DOCS_EXACT = frozenset((
    "LICENSE",
    ".github/pull_request_template.md",
    "brand/README.md",
))

DOCS_PREFIXES = (
    "docs/",
)

WEBOS_EXACT = frozenset((
    "native-app/tools/build-webos.sh",
    "native-app/tools/make-ipk.sh",
    "native-app/tools/make-homebrew.sh",
    "native-app/tools/render-homebrew-description.py",
))

WEBOS_PREFIXES = (
    "native-app/webos/",
    "homebrew/",
)

TIZEN_EXACT = frozenset((
    "native-app/tools/build-tizen.sh",
    "native-app/tools/e2e_tizen.py",
    "native-app/tools/e2e-tizen.sh",
    "native-app/tools/check-tizen-js-es2018.py",
))

TIZEN_PREFIXES = (
    "native-app/tizen/",
)

TIZEN_GLOBS = (
    "native-app/tools/containers/tizen-*",
)

ANDROID_EXACT = frozenset((
    "native-app/tools/build-android.sh",
    "native-app/tools/e2e_android.py",
    "native-app/tools/e2e-android.sh",
))

ANDROID_PREFIXES = (
    "native-app/android/",
)

ANDROID_GLOBS = (
    "native-app/tools/containers/android-*",
)

HOST_EXACT = frozenset((
    "native-app/tools/render-ui-preview.sh",
    "native-app/tools/check-core-boundaries.sh",
))

HOST_PREFIXES = (
    "native-app/app/host/",
    "native-app/app/preview/",
)


def _normalize_path(raw):
    path = raw.strip().replace("\\", "/")
    while path.startswith("./"):
        path = path[2:]
    return path


def _parse_bool(value):
    text = str(value).strip().lower()
    if text in ("true", "1", "yes"):
        return True
    if text in ("false", "0", "no", ""):
        return False
    raise ValueError(f"invalid boolean value: {value!r}")


def _matches_any_glob(path, patterns):
    return any(fnmatch.fnmatchcase(path, pat) for pat in patterns)


def classify_path(path):
    """Classify a single normalized path into a set of active targets or None if fail-closed."""
    if path in FORCE_ALL_EXACT:
        return {"host", "webos", "tizen", "android"}
    if path in SHARED_EXACT:
        return {"host", "webos", "tizen", "android"}
    if path in DOCS_EXACT or path.startswith(DOCS_PREFIXES):
        return set()
    if path.endswith(".md"):
        return set()
    if path.startswith(SHARED_PREFIXES):
        return {"host", "webos", "tizen", "android"}
    if path in WEBOS_EXACT or path.startswith(WEBOS_PREFIXES):
        return {"host", "webos"}
    if path in TIZEN_EXACT or path.startswith(TIZEN_PREFIXES) or _matches_any_glob(path, TIZEN_GLOBS):
        return {"host", "tizen"}
    if path in ANDROID_EXACT or path.startswith(ANDROID_PREFIXES) or _matches_any_glob(path, ANDROID_GLOBS):
        return {"host", "android"}
    if path.startswith("native-app/tests/"):
        name = path.rsplit("/", 1)[-1]
        if name.startswith(("test_tizen", "test_e2e_tizen")):
            return {"host", "tizen"}
        if name.startswith(("test_android", "test_e2e_android")):
            return {"host", "android"}
        if name.startswith("test_webos"):
            return {"host", "webos"}
        return {"host"}
    if path in HOST_EXACT or path.startswith(HOST_PREFIXES):
        return {"host"}
    return None


def route_changes(paths, event="pull_request", ref="", draft=False, publish_preview=False, fail_closed=False):
    """Compute CI job routing outputs from changed paths and GitHub event metadata."""
    all_targets = {"host", "webos", "tizen", "android"}
    normalized = [_normalize_path(p) for p in paths if _normalize_path(p)]

    if event == "pull_request" and draft:
        active = set()
    elif fail_closed or event == "workflow_dispatch" or not normalized:
        active = set(all_targets)
    else:
        active = set()
        for path in normalized:
            classified = classify_path(path)
            if classified is None:
                active = set(all_targets)
                break
            active.update(classified)

    host = "host" in active
    webos = "webos" in active
    tizen = "tizen" in active
    android = "android" in active
    app = host or webos or tizen or android

    is_main = ref == "refs/heads/main"
    preview = webos and (
        (event == "push" and is_main)
        or (event == "workflow_dispatch" and is_main and publish_preview)
    )

    return {
        "app": app,
        "host": host,
        "webos": webos,
        "tizen": tizen,
        "android": android,
        "preview": preview,
    }


def _bool_str(val):
    return "true" if val else "false"


def build_parser():
    parser = argparse.ArgumentParser(description="Route changed paths to OpenXCloud CI jobs.")
    parser.add_argument("--files-from", help="Read newline-delimited changed paths from file instead of stdin.")
    parser.add_argument("--event", default=os.environ.get("GITHUB_EVENT_NAME", "pull_request"),
                        help="GitHub event name (pull_request, push, workflow_dispatch).")
    parser.add_argument("--ref", default=os.environ.get("GITHUB_REF", ""),
                        help="Git ref (e.g. refs/heads/main).")
    parser.add_argument("--draft", default="false", help="Whether the PR is a draft (true/false).")
    parser.add_argument("--publish-preview", default="false",
                        help="workflow_dispatch publish_preview input (true/false).")
    parser.add_argument("--fail-closed", action="store_true",
                        help="Force all build/test jobs on (used when git diff fails).")
    parser.add_argument("--format", choices=("github", "json"), default="github",
                        help="Output format (default: github key=value lines).")
    return parser


def main(argv=None):
    args = build_parser().parse_args(argv)
    draft = _parse_bool(args.draft)
    publish_preview = _parse_bool(args.publish_preview)
    if args.files_from:
        raw_text = Path(args.files_from).read_text(encoding="utf-8")
    else:
        raw_text = sys.stdin.read()
    paths = raw_text.splitlines()
    result = route_changes(
        paths,
        event=args.event,
        ref=args.ref,
        draft=draft,
        publish_preview=publish_preview,
        fail_closed=args.fail_closed,
    )
    if args.format == "json":
        print(json.dumps(result, sort_keys=True))
    else:
        for key in ("app", "host", "webos", "tizen", "android", "preview"):
            print(f"{key}={_bool_str(result[key])}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
