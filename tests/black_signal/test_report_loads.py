import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SPEC = importlib.util.spec_from_file_location(
    "report_loads", Path(__file__).resolve().parents[2] / "tools/black_signal/report_loads.py"
)
REPORT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(REPORT)


def record(kind, cycle=1, phase=0, duration=0, elapsed=0):
    return (f"[log] BS_LOAD v=1 event={kind} cycle={cycle} phase={phase} "
            f"duration_us={duration} elapsed_us={elapsed}\n")


class ReportTest(unittest.TestCase):
    def test_complete_cycle_and_tail(self):
        result = REPORT.parse_lines([
            "unrelated log line", record("begin"),
            record("phase", duration=50, elapsed=50),
            record("phase", phase=1, duration=30, elapsed=80),
            record("end", phase=2, duration=80, elapsed=80),
        ])
        self.assertFalse(result["problems"])
        self.assertEqual(result["records_seen"], 4)
        self.assertEqual(result["completed_cycles"][0]["duration_us"], 80)
        self.assertEqual(len(result["completed_cycles"][0]["phases"]), 2)

    def test_crash_does_not_count_as_fast_load(self):
        result = REPORT.parse_lines([record("begin"), record("phase", duration=5, elapsed=5)])
        self.assertFalse(result["completed_cycles"])
        self.assertIn("incomplete", result["problems"][0])

    def test_missing_phase_is_rejected(self):
        result = REPORT.parse_lines([
            record("begin"), record("phase", phase=1, duration=5, elapsed=10),
            record("end", phase=2, duration=10, elapsed=10),
        ])
        self.assertFalse(result["completed_cycles"])
        self.assertTrue(result["problems"])

    def test_invalid_total_is_rejected(self):
        result = REPORT.parse_lines([
            record("begin"), record("phase", duration=5, elapsed=5),
            record("end", phase=1, duration=6, elapsed=6),
        ])
        self.assertFalse(result["completed_cycles"])
        self.assertTrue(result["problems"])

    def test_malformed_record_invalidates_active_cycle(self):
        result = REPORT.parse_lines([
            record("begin"), "BS_LOAD v=9 event=phase", record("phase"),
            record("end", phase=1),
        ])
        self.assertFalse(result["completed_cycles"])

    def test_recovery_after_incomplete_cycle(self):
        result = REPORT.parse_lines([
            record("begin"), record("begin", cycle=2), record("phase", cycle=2),
            record("end", cycle=2, phase=1),
        ])
        self.assertEqual(result["completed_cycles"][0]["cycle"], 2)
        self.assertEqual(len(result["problems"]), 1)

    def test_unmatched_record(self):
        result = REPORT.parse_lines([record("end")])
        self.assertFalse(result["completed_cycles"])
        self.assertTrue(result["problems"])

    def test_no_records_is_not_success(self):
        for lines in ([], ["ordinary engine log\n"]):
            with self.subTest(lines=lines):
                result = REPORT.parse_lines(lines)
                self.assertEqual(result["records_seen"], 0)
                self.assertFalse(result["completed_cycles"])
                self.assertIn("no BS_LOAD records", result["problems"][0])

    def test_cli_no_records_has_nonzero_exit(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "xray.log"
            log.write_text("ordinary engine log\n", encoding="utf-8")
            run = subprocess.run([sys.executable, SPEC.origin, str(log)],
                                 capture_output=True, text=True, check=False)
            self.assertEqual(run.returncode, 1)
            self.assertEqual(json.loads(run.stdout)["records_seen"], 0)

    def test_cli_rejects_output_resolving_to_input_without_changing_it(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "xray.log"
            content = (record("begin") + record("phase") + record("end", phase=1)).encode()
            log.write_bytes(content)
            alternate = log.parent / "unused" / ".." / log.name
            run = subprocess.run([sys.executable, SPEC.origin, str(log), "--output", str(alternate)],
                                 capture_output=True, text=True, check=False)
            self.assertEqual(run.returncode, 2)
            self.assertIn("must not refer to the input log", run.stderr)
            self.assertEqual(log.read_bytes(), content)


if __name__ == "__main__":
    unittest.main()
