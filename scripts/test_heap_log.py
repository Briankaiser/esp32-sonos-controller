#!/usr/bin/env python3
"""Tests for heap_log.py analysis (stdlib unittest, no hardware)."""
import datetime
import json
import os
import tempfile
import unittest

import heap_log as hl


def rec(ts_min, up, **kw):
    base = {"ts": (datetime.datetime(2026, 12, 8, 12, 0).astimezone()
                   + datetime.timedelta(minutes=ts_min)).isoformat(timespec="seconds"),
            "device_id": "dev1", "room": "Bath", "ip": "10.0.0.2", "fw": "v1", "uptime_s": up,
            "heap_internal_free": 70000, "heap_internal_min_free": 20000,
            "heap_internal_largest": 31000, "psram_free": 3000000, "psram_largest": 3000000,
            "dip_count": 0, "alloc_fail_count": 0}
    base.update(kw)
    return base


class Analysis(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        hl.LOG_DIR = self.tmp.name
        self.old_report = hl.REPORT_FILE
        hl.REPORT_FILE = os.path.join(self.tmp.name, "report.txt")
        self.addCleanup(setattr, hl, "REPORT_FILE", self.old_report)

    def write(self, recs):
        with open(os.path.join(self.tmp.name, "heap-dev1.jsonl"), "w") as f:
            for r in recs:
                f.write(json.dumps(r) + "\n")

    def test_dips_survive_ring_rollover(self):
        d1 = {"up_s": 100, "dur_ms": 200, "floor": 1000, "largest": 3000, "new_low": True, "active": ["lyrics_tls"]}
        d2 = {"up_s": 900, "dur_ms": 150, "floor": 2000, "largest": 3000, "new_low": False, "active": []}
        recs = [rec(0, 200, dip_count=1, heap_dips=[d1]),
                rec(5, 800, dip_count=1, heap_dips=[]),   # ring emptied
                rec(10, 1400, dip_count=2, heap_dips=[d2])]
        self.assertEqual([d["up_s"] for d in hl.merged_dips(recs)], [100, 900])

    def test_stack_lows_and_flag(self):
        ts = lambda art: {"Art": {"size": 12288, "min_free": art}, "Web": {"size": 8192, "min_free": 5000}}
        recs = [rec(0, 100, task_stacks=ts(9000)), rec(5, 700, task_stacks=ts(700))]
        low, size = hl.stack_lows(recs)
        self.assertEqual(low, {"Art": 700, "Web": 5000})
        self.assertEqual(size["Art"], 12288)
        self.write(recs)
        report, flags = hl.analyze()
        self.assertIn("Art=700/12288", report)
        self.assertTrue(any("Art stack only 700 B" in f for f in flags))

    def test_healthy_stacks_no_flag(self):
        recs = [rec(0, 100, task_stacks={"Art": {"size": 12288, "min_free": 5400}})]
        self.write(recs)
        _, flags = hl.analyze()
        self.assertFalse([f for f in flags if "stack" in f])

    def test_update_summary_and_pending_flag(self):
        ou = lambda r, p=False: {"enabled": True, "channel": "prerelease", "last_result": r,
                                 "latest_version": "0.1.0", "install_source": "online", "pending_verify": p}
        recs = [rec(0, 100, online_update=ou("none")), rec(5, 700, online_update=ou("downgrade_refused")),
                rec(10, 1400, online_update=ou("downgrade_refused", True))]
        self.assertEqual(hl.update_summary(recs), ["none", "downgrade_refused"])
        self.write(recs)
        report, flags = hl.analyze()
        self.assertIn("update results this boot: none -> downgrade_refused", report)
        self.assertTrue(any("pending verification" in f for f in flags))

    def test_old_samples_without_new_fields(self):
        self.write([rec(0, 100), rec(5, 700)])
        report, flags = hl.analyze()
        self.assertNotIn("stack headroom", report)
        self.assertNotIn("online update", report)


if __name__ == "__main__":
    unittest.main()
