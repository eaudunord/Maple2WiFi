import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.bba_stats import summarize


class BroadbandStats(unittest.TestCase):
    def test_summary(self):
        report = (" UT_DC_US polls=60 tx_polls=30 queued_polls=17 fit=12 rejects=1 "
                  "depth_max=4 busy=0/0/0 rx=1/5/5 submit=")
        lines = ["10" + report + "30/10/21",
                 "11" + report + "2/1/1",
                 "12" + report + "1/4/5 paired=14 batch=3/4/5",
                 "13 SERVICE_US net=4000 dc_net=3000 slow=2",
                 "14 LATENCY_US poll=10/15000/19000 serial=10/1/2/0/0/1",
                 "15 LATENCY_US poll=20/16667/17000",
                 "16" + report + "1/4/5 paired=1 batch=2/1/0",
                 "17" + report + "1/4/5 paired=2"]
        text = "\n".join(summarize(lines, "11", "17"))
        for value in ("uploads=60", "multi-frame=14/30 two=7 three=3 four=4",
                      "partial final frame=5", "submit samples=3 mean~2.0",
                      "poll samples=20", "net=4000 dc_net=3000", "skipped=1"):
            self.assertIn(value, text)


if __name__ == "__main__":
    unittest.main()
