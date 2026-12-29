#!/usr/bin/env python3
"""Unit tests for CI path routing (ci-route.py) and Tizen JS ES2018 guard."""
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
NATIVE_APP = HERE.parent
TOOLS = NATIVE_APP / "tools"
ROUTE_SCRIPT = TOOLS / "ci-route.py"
ES2018_SCRIPT = TOOLS / "check-tizen-js-es2018.py"


def _load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, str(path))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


ci_route = _load_module("ci_route", ROUTE_SCRIPT)
es2018 = _load_module("check_tizen_js_es2018", ES2018_SCRIPT)


class TestCiRouting(unittest.TestCase):
    def assert_route(self, paths, expected, **kwargs):
        actual = ci_route.route_changes(paths, **kwargs)
        self.assertEqual(actual, expected, f"paths={paths!r} kwargs={kwargs!r}")

    def test_docs_only_skips_everything(self):
        docs = [
            "README.md",
            "CHANGELOG.md",
            "docs/HEXAGONAL.md",
            "docs/nested/guide.txt",
            "LICENSE",
            ".github/pull_request_template.md",
            "brand/README.md",
            "native-app/README.md",
        ]
        self.assert_route(
            docs,
            {"app": False, "host": False, "webos": False, "tizen": False, "android": False, "preview": False},
            event="pull_request",
            ref="refs/pull/1/merge",
        )
        self.assert_route(
            docs,
            {"app": False, "host": False, "webos": False, "tizen": False, "android": False, "preview": False},
            event="push",
            ref="refs/heads/main",
        )

    def test_webos_only(self):
        for p in (
            "native-app/webos/main_webos.cpp",
            "homebrew/apps.json",
            "native-app/tools/build-webos.sh",
            "native-app/tools/make-ipk.sh",
            "native-app/tools/make-homebrew.sh",
            "native-app/tools/render-homebrew-description.py",
        ):
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": True, "tizen": False, "android": False, "preview": False},
                event="pull_request",
            )

    def test_tizen_only(self):
        for p in (
            "native-app/tizen/app/platform.js",
            "native-app/tools/build-tizen.sh",
            "native-app/tools/e2e_tizen.py",
            "native-app/tools/e2e-tizen.sh",
            "native-app/tools/check-tizen-js-es2018.py",
            "native-app/tools/containers/tizen-build.Containerfile",
            "native-app/tools/containers/tizen-e2e.Containerfile",
            "native-app/tests/test_tizen.cpp",
            "native-app/tests/test_tizen_packaging.py",
            "native-app/tests/test_e2e_tizen.py",
        ):
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": True, "android": False, "preview": False},
                event="pull_request",
            )
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": True, "android": False, "preview": False},
                event="push",
                ref="refs/heads/main",
            )

    def test_android_only(self):
        for p in (
            "native-app/android/main_android.cpp",
            "native-app/tools/build-android.sh",
            "native-app/tools/e2e_android.py",
            "native-app/tools/e2e-android.sh",
            "native-app/tools/containers/android-build.Containerfile",
            "native-app/tools/containers/android-e2e.Containerfile",
            "native-app/tests/test_android_platform.cpp",
            "native-app/tests/test_android_packaging.py",
            "native-app/tests/test_e2e_android.py",
        ):
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": False, "android": True, "preview": False},
                event="pull_request",
            )
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": False, "android": True, "preview": False},
                event="push",
                ref="refs/heads/main",
            )

    def test_shared_native_code_runs_all(self):
        for p in (
            "native-app/core/domain/title.hpp",
            "native-app/adapters/protocol/xbox/auth.cpp",
            "native-app/app/tv/tv_app.cpp",
            "native-app/licenses/opus.txt",
            "native-app/patches/libdatachannel-openxcloud-transport.patch",
            "native-app/patches/libjuice-openxcloud-stun-rtt-buffers.patch",
            "native-app/THIRD_PARTY_NOTICES.md",
            "brand/openxcloud-app-icon-512.png",
        ):
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": True, "tizen": True, "android": True, "preview": False},
                event="pull_request",
            )

    def test_host_only_tests_and_preview_tools(self):
        for p in (
            "native-app/tests/test_application.cpp",
            "native-app/tests/test_ci_routing.py",
            "native-app/app/host/main_host.cpp",
            "native-app/app/preview/preview.cpp",
            "native-app/tools/render-ui-preview.sh",
            "native-app/tools/check-core-boundaries.sh",
        ):
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": False, "android": False, "preview": False},
                event="pull_request",
            )
            # Host-only push to main must not republish the webOS preview IPK.
            self.assert_route(
                [p],
                {"app": True, "host": True, "webos": False, "tizen": False, "android": False, "preview": False},
                event="push",
                ref="refs/heads/main",
            )

    def test_mixed_platform_paths_union(self):
        self.assert_route(
            ["native-app/tizen/app/platform.js", "native-app/android/main_android.cpp", "README.md"],
            {"app": True, "host": True, "webos": False, "tizen": True, "android": True, "preview": False},
            event="pull_request",
        )
        self.assert_route(
            ["native-app/webos/main_webos.cpp", "native-app/tizen/app/platform.js"],
            {"app": True, "host": True, "webos": True, "tizen": True, "android": False, "preview": True},
            event="push",
            ref="refs/heads/main",
        )

    def test_fail_closed_cases(self):
        all_on = {"app": True, "host": True, "webos": True, "tizen": True, "android": True, "preview": False}
        # Empty diff
        self.assert_route([], all_on, event="pull_request")
        self.assert_route(["", "   "], all_on, event="pull_request")
        # Explicit fail-closed flag
        self.assert_route(["README.md"], all_on, event="pull_request", fail_closed=True)
        # Workflow dispatch forces all
        self.assert_route(["README.md"], all_on, event="workflow_dispatch", ref="refs/heads/main")
        self.assert_route(
            ["README.md"],
            {**all_on, "preview": True},
            event="workflow_dispatch",
            ref="refs/heads/main",
            publish_preview=True,
        )
        # Unknown/unmapped and global force-all paths
        for p in (
            ".github/workflows/ci.yml",
            "native-app/CMakeLists.txt",
            "native-app/tools/fetch-deps.sh",
            "native-app/tools/build-deps.sh",
            "native-app/tools/ci-route.py",
            "VERSION",
            "some-new-top-level/foo.py",
            "native-app/tools/new-shared-tool.sh",
        ):
            self.assert_route([p], all_on, event="pull_request")
            self.assert_route(["README.md", p], {**all_on, "preview": True}, event="push", ref="refs/heads/main")

    def test_deleted_code_moved_to_docs_runs_platform(self):
        # git diff --no-renames reports both the deleted code path and added docs path.
        self.assert_route(
            ["native-app/tizen/old.cpp", "docs/old.md"],
            {"app": True, "host": True, "webos": False, "tizen": True, "android": False, "preview": False},
            event="pull_request",
        )

    def test_draft_pr_skips_builds(self):
        self.assert_route(
            ["native-app/core/domain/title.hpp", ".github/workflows/ci.yml"],
            {"app": False, "host": False, "webos": False, "tizen": False, "android": False, "preview": False},
            event="pull_request",
            draft=True,
        )
        # Push ignores draft flag.
        self.assert_route(
            ["native-app/webos/main_webos.cpp"],
            {"app": True, "host": True, "webos": True, "tizen": False, "android": False, "preview": True},
            event="push",
            ref="refs/heads/main",
            draft=True,
        )

    def test_preview_gating_on_main_only(self):
        self.assert_route(
            ["native-app/webos/main_webos.cpp"],
            {"app": True, "host": True, "webos": True, "tizen": False, "android": False, "preview": True},
            event="push",
            ref="refs/heads/main",
        )
        self.assert_route(
            ["native-app/webos/main_webos.cpp"],
            {"app": True, "host": True, "webos": True, "tizen": False, "android": False, "preview": False},
            event="push",
            ref="refs/heads/feature",
        )
        self.assert_route(
            ["native-app/webos/main_webos.cpp"],
            {"app": True, "host": True, "webos": True, "tizen": False, "android": False, "preview": False},
            event="pull_request",
            ref="refs/heads/main",
        )

    def test_cli_stdin_and_files_from(self):
        res = subprocess.run(
            [sys.executable, str(ROUTE_SCRIPT), "--event", "push", "--ref", "refs/heads/main", "--format", "github"],
            input="native-app/tizen/app/platform.js\n",
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("tizen=true", res.stdout.splitlines())
        self.assertIn("webos=false", res.stdout.splitlines())
        self.assertIn("preview=false", res.stdout.splitlines())

        with tempfile.NamedTemporaryFile("w", encoding="utf-8", delete=True) as tmp:
            tmp.write("native-app/android/main_android.cpp\n")
            tmp.flush()
            res2 = subprocess.run(
                [sys.executable, str(ROUTE_SCRIPT), "--files-from", tmp.name, "--format", "json"],
                capture_output=True,
                text=True,
                check=True,
            )
            data = json.loads(res2.stdout)
            self.assertTrue(data["android"])
            self.assertFalse(data["tizen"])
            self.assertFalse(data["webos"])


class TestTizenJsEs2018(unittest.TestCase):
    def test_catches_forbidden_syntax_and_apis(self):
        samples = [
            ("optional chaining (?.)", "var x = a?.b;"),
            ("nullish coalescing (??)", "var x = a ?? b;"),
            ("logical assignment", "a &&= b; c ||= d; e ??= f;"),
            ("numeric separator", "var n = 1_000_000;"),
            ("BigInt literal", "var b = 123n;"),
            ("private class field", "class Foo { #bar = 1; }"),
            ("Object.fromEntries", "var o = Object.fromEntries(pairs);"),
            ("Object.hasOwn", "var ok = Object.hasOwn(obj, 'k');"),
            ("Array/String.prototype.at", "var last = arr.at(-1);"),
            ("String.prototype.replaceAll", "var s = txt.replaceAll('a', 'b');"),
            ("structuredClone", "var c = structuredClone(obj);"),
            ("Promise.allSettled", "Promise.allSettled([p]);"),
            ("globalThis", "var g = globalThis;"),
            ("top-level await", "await fetch('/x');"),
        ]
        for expected_tag, code in samples:
            hits = es2018.check_js_source(code, "sample.js")
            self.assertTrue(
                any(expected_tag in h for h in hits),
                f"expected {expected_tag!r} for {code!r}, got {hits}",
            )

    def test_ignores_comments_strings_and_regex_literals(self):
        code = (
            "// globalThis a?.b c ?? d Object.hasOwn(x, 'y')\n"
            "/* replaceAll structuredClone 1_000 123n #priv */\n"
            "var url = 'https://example.com/?a=1';\n"
            "var s = \"a?.b ?? c globalThis Object.hasOwn\";\n"
            "var r = /((?:https?|wss?):\\/\\/)[^\\s\"'<>)]+/gi;\n"
            "var t = `template ${1 + 2} ?? not_code`;\n"
            "var frac = ok ? .5 : 1;\n"
            "var div = 10 / 2 / 5;\n"
        )
        hits = es2018.check_js_source(code, "clean.js")
        self.assertEqual(hits, [], f"unexpected false positives: {hits}")

    def test_catches_violation_inside_template_expression(self):
        hits = es2018.check_js_source("var s = `hi ${a?.b}`;", "tmpl.js")
        self.assertTrue(any("optional chaining" in h for h in hits), f"expected hit, got {hits}")

    def test_real_tizen_app_files_pass(self):
        tizen_app = NATIVE_APP / "tizen" / "app"
        violations, count = es2018.check_target_with_count(tizen_app, run_node=True)
        self.assertEqual(violations, [], f"real tizen/app violations: {violations}")
        self.assertGreaterEqual(count, 2)

        runtime_js = NATIVE_APP / "tizen" / "tizen_runtime.js"
        rt_violations = es2018.check_target(runtime_js, run_node=True)
        self.assertEqual(rt_violations, [], f"tizen_runtime.js violations: {rt_violations}")

        res = subprocess.run(
            [sys.executable, str(ES2018_SCRIPT)],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("3 file(s)", res.stdout)

    def test_guarded_globalthis_allowed_and_bare_flagged(self):
        self.assertEqual(
            es2018.check_js_source(
                "var root = (typeof self !== 'undefined') ? self : ((typeof globalThis !== 'undefined') ? globalThis : null);",
                "guard.js",
            ),
            [],
        )
        self.assertEqual(
            es2018.check_js_source(
                'var g = typeof globalThis != "undefined" ? globalThis : window;',
                "guard2.js",
            ),
            [],
        )
        bare_hits = es2018.check_js_source("var g = globalThis;", "bare.js")
        self.assertTrue(any("globalThis" in h for h in bare_hits), bare_hits)
        wrong_branch = es2018.check_js_source(
            "var g = typeof globalThis === 'undefined' ? null : globalThis;",
            "wrong.js",
        )
        self.assertTrue(any("globalThis" in h for h in wrong_branch), wrong_branch)

    def test_nullish_assign_no_duplicate_and_await_edge_cases(self):
        hits = es2018.check_js_source("a ??= b;", "assign.js")
        self.assertEqual(len(hits), 1, f"expected single logical assignment hit, got {hits}")
        self.assertIn("logical assignment", hits[0])
        self.assertEqual(es2018.check_js_source("var x = obj.await;", "prop.js"), [])
        self.assertEqual(es2018.check_js_source("var fn = async () => await g();", "arrow.js"), [])

    def test_build_tizen_forbidden_wasm_opcode_regex(self):
        import re
        script = (TOOLS / "build-tizen.sh").read_text(encoding="utf-8")
        m = re.search(r"forbidden_wasm_re='([^']+)'", script)
        self.assertIsNotNone(m, "forbidden_wasm_re not found in build-tizen.sh")
        pattern = m.group(1)

        forbidden_lines = [
            "  (i64.atomic.load (i32.const 0))",
            "  i64.atomic.store offset=0 align=8",
            "  (memory.copy (i32.const 0) (i32.const 4) (i32.const 8))",
            "  memory.fill",
            "  (memory.init $seg (i32.const 0) (i32.const 0) (i32.const 4))",
            "  (data.drop $seg)",
            "  (v128.const i32x4 0 0 0 0)",
            "  (i32.extend8_s (local.get $0))",
            "  (i32.extend16_s (local.get $0))",
            "  (i64.extend8_s (local.get $0))",
            "  (i64.extend16_s (local.get $0))",
            "  (i64.extend32_s (local.get $0))",
            "  (i32.trunc_sat_f32_s (local.get $0))",
            "  (i64.trunc_sat_f64_u (local.get $0))",
            "  (ref.null func)",
            "  (ref.is_null (local.get $0))",
            "  (ref.func $f)",
        ]
        allowed_lines = [
            "  (i32.atomic.store offset=0 align=4 (local.get $0) (i32.wrap_i64 (local.get $1)))",
            "  (i32.trunc_f32_s (local.get $0))",
            "  (i32.add (local.get $0) (i32.const 1))",
            "  (memory.grow (i32.const 1))",
            '  (data (i32.const 0) "memory.copy v128.const i32.trunc_sat_f32_s")',
        ]
        combined = "\n".join(forbidden_lines + allowed_lines) + "\n"
        cmd = f"grep -nE {json.dumps(pattern)} | grep -vE '^[0-9]+:[[:space:]]*\\(data([[:space:]]|$)' || true"
        res = subprocess.run(["bash", "-c", cmd], input=combined, capture_output=True, text=True, check=True)
        matched_nums = {int(line.split(":", 1)[0]) for line in res.stdout.splitlines() if line.strip()}
        expected_nums = set(range(1, len(forbidden_lines) + 1))
        self.assertEqual(matched_nums, expected_nums, f"grep output:\n{res.stdout}")

    def test_ci_skip_steps_override_working_directory(self):
        workflow_path = NATIVE_APP.parent / ".github" / "workflows" / "ci.yml"
        lines = workflow_path.read_text(encoding="utf-8").splitlines()
        in_jobs = False
        job_name = None
        job_has_workdir = False
        in_steps = False
        current_step = None
        checked_skip_steps = 0

        def finish_step():
            nonlocal checked_skip_steps
            if not current_step or not job_has_workdir:
                return
            name = current_step.get("name", "")
            if name.startswith("Skip "):
                if "run" in current_step:
                    checked_skip_steps += 1
                    self.assertEqual(
                        current_step.get("working-directory"),
                        ".",
                        f"job {job_name!r} step {name!r} runs without checkout under "
                        "non-root job working-directory and must set working-directory: .",
                    )

        for raw in lines:
            stripped = raw.strip()
            if not stripped or stripped.startswith("#"):
                continue
            indent = len(raw) - len(raw.lstrip(" "))
            if indent == 0:
                finish_step()
                current_step = None
                in_jobs = stripped == "jobs:"
                job_name = None
                job_has_workdir = False
                in_steps = False
                continue
            if not in_jobs:
                continue
            if indent == 2 and stripped.endswith(":"):
                finish_step()
                current_step = None
                job_name = stripped[:-1]
                job_has_workdir = False
                in_steps = False
            elif indent == 4 and stripped == "steps:":
                in_steps = True
            elif indent == 8 and stripped.startswith("working-directory:") and not in_steps:
                val = stripped.split(":", 1)[1].strip()
                job_has_workdir = val not in ("", ".")
            elif in_steps and indent == 6 and stripped.startswith("- "):
                finish_step()
                current_step = {}
                rest = stripped[2:].strip()
                if ":" in rest:
                    k, v = rest.split(":", 1)
                    current_step[k.strip()] = v.strip()
            elif in_steps and indent == 8 and current_step is not None and ":" in stripped:
                k, v = stripped.split(":", 1)
                current_step[k.strip()] = v.strip()

        finish_step()
        self.assertGreaterEqual(checked_skip_steps, 2, "expected at least 2 skip steps in ci.yml")

    def test_workflow_cache_keys_include_common_patches(self):
        repo_root = NATIVE_APP.parent
        for wf_name, expected_keys in (
            ("ci.yml", ("host-deps-", "webos-deps-", "tizen-deps-", "android-deps-")),
            ("release.yml", ("webos-deps-", "tizen-deps-", "android-deps-")),
        ):
            lines = (repo_root / ".github" / "workflows" / wf_name).read_text(encoding="utf-8").splitlines()
            seen = set()
            for line in lines:
                stripped = line.strip()
                if not stripped.startswith("key:"):
                    continue
                for prefix in expected_keys:
                    if prefix in stripped:
                        seen.add(prefix)
                        self.assertIn(
                            "'native-app/patches/*'",
                            stripped,
                            f"{wf_name} cache key {stripped!r} must hash native-app/patches/*",
                        )
            self.assertEqual(seen, set(expected_keys), f"missing expected cache keys in {wf_name}")


if __name__ == "__main__":
    unittest.main()
