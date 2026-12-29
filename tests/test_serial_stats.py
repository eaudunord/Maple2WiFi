import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.serial_stats import summaries
from debug_server import decode


class SerialStats(unittest.TestCase):
    def report(self, seq, session=1, counters="4/1/1/1/2/108"):
        packet = (f"M2W1 seq={seq} ms=5000 session={session} ppp=1\n"
                  f"LATENCY_US ms=2100 missed=0 skipped=0 clipped=0 poll=3/16683/17400 serial={counters}\n")
        _, lines = decode(packet.encode())
        return ["2026-12-28T12:30:00.000  " + line for line in lines]

    def test_contiguous_reports(self):
        rows = list(summaries(self.report(3) + self.report(4, counters="6/0/2/0/0/0")))
        self.assertEqual(rows, [("12:30:00", "12:30:00", 1, 10, 1, 3, 1, 2, 108, 6, 100098, 17400, 192)])

    def test_wide(self):
        lines = [line.replace(" serial=", " rx_limit=224 serial=") for line in self.report(1)]
        self.assertEqual(next(summaries(lines))[-1], 224)

    def test_boundaries(self):
        rows = list(summaries(self.report(1) + self.report(3) + self.report(4, session=2)))
        self.assertEqual([(row[2], row[3]) for row in rows], [(1,4),(1,4),(2,4)])

    def test_absent_and_inconsistent(self):
        for bad in ("", "1/0/0/1/0/0", "4/2/3/1/2/14", "0/0/0/0/0/0"):
            self.assertFalse(list(summaries(self.report(1, counters=bad))))


if __name__ == "__main__":
    unittest.main()
