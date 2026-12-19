#!/usr/bin/env python3
# ps5-native-app-boilerplate - Host tooling regression tests.
# Copyright (C) 2026 BlackBearReloaded
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Exercises deployment resolution without a console.

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class ToolTests(unittest.TestCase):
    def test_undeploy_dry_run_resolves_only_current_title(self):
        environment = os.environ.copy()
        environment.update(PS5_HOST="192.0.2.1", DEPLOY_DRY_RUN="1")
        result = subprocess.run(
            ["bash", str(ROOT / "tools/deploy.sh"), "undeploy"],
            cwd=ROOT,
            env=environment,
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        param = json.loads((ROOT / "sce_sys/param.json").read_text(encoding="utf-8"))
        title = param["titleId"]
        self.assertIn(f"/data/homebrew/{title}/", result.stdout)
        # An image left by an older version is still cleaned up.
        self.assertIn(f"{title}.{{ffpkg,ffpfsc}}", result.stdout)
        self.assertIn("no network request was sent", result.stdout)

    def test_deploy_dry_run_uses_mocked_build_and_no_network(self):
        with tempfile.TemporaryDirectory() as directory:
            sandbox = Path(directory)
            (sandbox / "tools").mkdir()
            (sandbox / "sce_sys").mkdir()
            shutil.copy2(ROOT / "tools/deploy.sh", sandbox / "tools/deploy.sh")
            (sandbox / "sce_sys/param.json").write_text(
                '{"titleId":"PPSA12345"}\n', encoding="utf-8"
            )

            mock_bin = sandbox / "mock-bin"
            mock_bin.mkdir()
            mock_make = mock_bin / "make"
            mock_make.write_text(
                "#!/usr/bin/env bash\n"
                "printf '%s\\n' \"$*\" > \"$MOCK_ROOT/make-arguments\"\n"
                "mkdir -p \"$MOCK_ROOT/dist/PPSA12345/sce_sys\"\n"
                "printf eboot > \"$MOCK_ROOT/dist/PPSA12345/eboot.bin\"\n"
                "printf param > \"$MOCK_ROOT/dist/PPSA12345/sce_sys/param.json\"\n",
                encoding="utf-8",
            )
            mock_make.chmod(0o755)

            environment = os.environ.copy()
            environment.update(
                PS5_HOST="192.0.2.1",
                DEPLOY_DRY_RUN="1",
                MOCK_ROOT=str(sandbox),
                PATH=f"{mock_bin}{os.pathsep}{environment['PATH']}",
            )
            result = subprocess.run(
                ["bash", str(sandbox / "tools/deploy.sh")],
                cwd=sandbox,
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("/data/homebrew/PPSA12345/\n", result.stdout)
            self.assertIn("Would publish 2 files", result.stdout)
            self.assertIn("no network request was sent", result.stdout)
            built = sandbox / "make-arguments"
            self.assertEqual(built.read_text(encoding="utf-8").split()[-1], "app")

            # The folder is the only output: an image format is refused before any build.
            built.unlink()
            environment["DEPLOY_FORMAT"] = "ffpkg"
            refused = subprocess.run(
                ["bash", str(sandbox / "tools/deploy.sh")],
                cwd=sandbox,
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(refused.returncode, 2, refused.stdout)
            self.assertIn("DEPLOY_FORMAT", refused.stderr)
            self.assertFalse(built.exists())

    def test_build_label_is_checked_before_anything_is_built(self):
        build = (ROOT / "tools/build.sh").read_text(encoding="utf-8")
        start = build.index("if [[ -n ${BUILD_LABEL:-} ]]; then")
        check = build[start : build.index("\nfi\n", start) + 4]
        cases = {
            "PR 12, 1a2b3c4": 0,
            "pacing_test-2.#1": 0,
            "x" * 40: 0,
            "x" * 41: 2,
            "PR 12; rm -rf": 2,
            "line\nbreak": 2,
            "$(id)": 2,
            "a/b": 2,
        }
        for label, expected in cases.items():
            environment = os.environ.copy()
            environment["BUILD_LABEL"] = label
            result = subprocess.run(
                ["bash", "-c", "set -euo pipefail\n" + check],
                env=environment,
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, expected, label)

    def test_native_writer_anchors_relro_and_checks_load_congruence(self):
        source = (ROOT / "tooling/native/sce_module_writer.cpp").read_text(
            encoding="utf-8"
        )
        # RELRO is anchored at its first section: .data.rel.ro whenever lld
        # keeps it, otherwise the GOT, so a program without relocated
        # read-only data still converts.
        self.assertIn("relro_origin(image, relro_start)", source)
        self.assertIn('if (input.name == ".data.rel.ro")', source)
        self.assertIn("relro_source.file_offset", source)
        self.assertIn(
            "header.offset % header.alignment == header.address % header.alignment",
            source,
        )
        self.assertNotIn("const std::uint64_t relro_file = got.file_offset", source)


if __name__ == "__main__":
    unittest.main()
