"""Tests of flog2dblog.py: converts a UniqLogger file log into a SQLite database.

Run: python3 scripts/test_flog2dblog.py [-v]
  or python3 -m unittest discover -s scripts -p 'test_*.py'
Each test writes its log and database in a temporary folder.
"""
import os
import sqlite3
import subprocess
import sys
import tempfile
import unittest

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "flog2dblog.py")

LEVELS = [("FATAL", 0), ("EMERGENCY", 5), ("ALARM", 8), ("CRITICAL", 10), ("ERROR", 50),
          ("WARNING", 100), ("NOTICE", 500), ("INFO", 1000), ("DEBUG", 10000),
          ("FULL DEBUG", 100000), ("MONITOR", -10), ("FORCED", -100)]

LIB_DDL = [
    "CREATE TABLE IF NOT EXISTS  ul_level (id INTEGER PRIMARY KEY, level_name VARCHAR(40), "
    "level_value INTEGER UNIQUE);",
    "CREATE TABLE IF NOT EXISTS  ul_event (id INTEGER PRIMARY KEY, tstamp TIMESTAMP, "
    "module VARCHAR(40) NOT NULL, level INTEGER NOT NULL REFERENCES ul_level(level_value), "
    "message VARCHAR(5000));",
]
LIB_LEVELS = [("FATAL", 0), ("CRITICAL", 10), ("WARNING", 100), ("INFO", 1000), ("DEBUG", 10000),
              ("FULL DEBUG", 100000), ("FORCED", -100)]


class Flog2DbTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.log = os.path.join(self._tmp.name, "in.log")
        self.db = os.path.join(self._tmp.name, "out.db")

    def write_log(self, data):
        if isinstance(data, str):
            data = data.encode("utf-8")
        with open(self.log, "wb") as f:
            f.write(data)

    def run_script(self, *extra, log=True, db=True):
        args = [sys.executable, SCRIPT] + list(extra)
        if log:
            args.append(self.log)
        if db:
            args.append(self.db)
        return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=self._tmp.name, universal_newlines=True, encoding="utf-8")

    def query(self, sql):
        conn = sqlite3.connect(self.db)
        try:
            return conn.execute(sql).fetchall()
        finally:
            conn.close()

    def events(self):
        return self.query("SELECT tstamp, module, level, message FROM ul_event ORDER BY id")

    def test_01_single_line(self):
        self.write_log("[2026-12-01 10:00:00] [core] [INFO] hello world\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", "core", 1000, "hello world")])

    def test_02_multiline(self):
        self.write_log("[2026-12-01 10:00:00] [core] [INFO] first line\nsecond line\nthird line\n"
                       "[2026-12-01 10:00:01] [core] [ERROR] next\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:00", "core", 1000, "first line\nsecond line\nthird line"),
            ("2026-12-01 10:00:01", "core", 50, "next")])

    def test_03_crlf(self):
        self.write_log(b"[2026-12-01 10:00:00] [core] [INFO] one\r\ntwo\r\n"
                       b"[2026-12-01 10:00:01] [core] [INFO] three\r\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        rows = self.events()
        self.assertEqual(rows[0][3], "one\ntwo")
        self.assertEqual(rows[1][3], "three")
        for row in rows:
            for value in row:
                self.assertNotIn("\r", str(value))

    def test_04_module_with_quotes(self):
        self.write_log('[2026-12-01 10:00:00] [my "net" module] [INFO] msg\n')
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", 'my "net" module', 1000, "msg")])

    def test_05_injection(self):
        module = 'x", 0, "injected row"), ("1999-01-01", "fake'
        self.write_log("[2026-12-01 10:00:00] [%s] [INFO] msg\n" % module)
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", module, 1000, "msg")])
        self.assertEqual(self.query("SELECT count(*) FROM ul_event WHERE level = 0"), [(0,)])

    def test_06_all_levels(self):
        self.write_log("".join("[2026-12-01 10:00:00] [m] [%s] text %s\n" % (n, n) for n, _ in LEVELS))
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(),
                         [("2026-12-01 10:00:00", "m", v, "text " + n) for n, v in LEVELS])
        self.assertEqual(sorted(self.query("SELECT level_name, level_value FROM ul_level")),
                         sorted(LEVELS))

    def test_07_unknown_level(self):
        self.write_log("[2026-12-01 10:00:00] [m] [INFO] good one\n"
                       "[2026-12-01 10:00:01] [m] [UNKNOWN] bad\ncontinuation of bad\n"
                       "[2026-12-01 10:00:02] [m] [BOGUS] made up name\n"
                       "[2026-12-01 10:00:03] [m] [ERROR] good two\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        # UNKNOWN is a header that cannot be stored: skipped with its continuation, lines 2-3.
        # The BOGUS line (line 4) matches no known level: it continues the skipped message.
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:00", "m", 1000, "good one"),
            ("2026-12-01 10:00:03", "m", 50, "good two")])
        self.assertIn("lines 2-4", r.stderr)

    def test_07b_made_up_level_is_continuation(self):
        self.write_log("[2026-12-01 10:00:00] [m] [INFO] good one\n"
                       "[2026-12-01 10:00:02] [m] [BOGUS] made up name\n"
                       "[2026-12-01 10:00:03] [m] [ERROR] good two\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:00", "m", 1000,
             "good one\n[2026-12-01 10:00:02] [m] [BOGUS] made up name"),
            ("2026-12-01 10:00:03", "m", 50, "good two")])

    def test_07c_unknown_stderr_lines(self):
        self.write_log("[2026-12-01 10:00:00] [m] [INFO] a\n"
                       "[2026-12-01 10:00:01] [m] [UNKNOWN] bad\n"
                       "[2026-12-01 10:00:02] [m] [INFO] b\n"
                       "[2026-12-01 10:00:03] [m] [UNKNOWN] bad again\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(len(self.events()), 2)
        self.assertIn("line 2", r.stderr)
        self.assertIn("line 4", r.stderr)

    def test_08_instance_tag(self):
        self.write_log("[box1] [2026-12-01 10:00:10] [core] [INFO] tagged\n"
                       "[2026-12-01 10:00:11] [core] [INFO] [a] [b] text\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:10", "core", 1000, "tagged"),
            ("2026-12-01 10:00:11", "core", 1000, "[a] [b] text")])

    def test_09_repeated(self):
        self.write_log("[2026-12-01 10:00:00 - 2026-12-01 10:00:09] [core] [INFO] "
                       "link down [repeated 5 times]\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:00", "core", 1000, "link down [repeated 5 times]")])

    def test_09b_custom_tstamp_with_dash(self):
        # a custom time stamp format may contain " - ": only a start - end pair is cut
        self.write_log("[01/12/2026 - 10:00] [core] [INFO] custom\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("01/12/2026 - 10:00", "core", 1000, "custom")])

    def test_10_utf8(self):
        module, msg = "Modulo-è€", "€ Ω Ж 中文 \U0001f600 è"
        self.write_log("[2026-12-01 10:00:00] [%s] [INFO] %s\n" % (module, msg))
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", module, 1000, msg)])
        self.assertEqual(self.query("SELECT length(message) FROM ul_event"), [(len(msg),)])

    def test_11_latin1(self):
        self.write_log("[2026-12-01 10:00:00] [Modulo-è] [INFO] caffè à\n".encode("latin-1"))
        r = self.run_script()
        self.assertEqual(r.returncode, 3)
        self.assertIn("--encoding latin-1", r.stderr)
        self.assertEqual(self.query("SELECT count(*) FROM ul_event"), [(0,)])
        r = self.run_script("--encoding", "latin-1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(),
                         [("2026-12-01 10:00:00", "Modulo-è", 1000, "caffè à")])

    def test_12_twice(self):
        self.write_log("[2026-12-01 10:00:00] [core] [INFO] hello\n")
        self.assertEqual(self.run_script().returncode, 0)
        self.assertEqual(self.run_script().returncode, 0)
        self.assertEqual(self.query("SELECT count(*) FROM ul_level"), [(12,)])
        self.assertEqual(len(self.events()), 2)

    def test_13_library_database(self):
        conn = sqlite3.connect(self.db)
        for ddl in LIB_DDL:
            conn.execute(ddl)
        conn.executemany("INSERT INTO ul_level (level_name, level_value) VALUES (?,?)", LIB_LEVELS)
        conn.commit()
        conn.close()
        self.write_log("[2026-12-01 10:00:00] [core] [NOTICE] hello\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(self.query("SELECT level_name, level_value FROM ul_level")),
                         sorted(LEVELS))
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", "core", 500, "hello")])

    def test_14_lines_before_first_message(self):
        self.write_log("garbage one\ngarbage two\n[2026-12-01 10:00:00] [core] [INFO] hello\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [("2026-12-01 10:00:00", "core", 1000, "hello")])
        self.assertIn("lines 1-2: skipped", r.stderr)

    def test_14b_run_separator(self):
        sep = "=" * 80
        self.write_log("[2026-12-01 10:00:00] [core] [INFO] before restart\n\n" + sep + "\n"
                       "[2026-12-01 10:05:00] [core] [INFO] after restart\n"
                       "[2026-12-01 10:06:00] [core] [INFO] cut by a crash\n" + sep + "\n"
                       "[2026-12-01 10:07:00] [core] [INFO] last\n\n" + sep + "\n")
        r = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.events(), [
            ("2026-12-01 10:00:00", "core", 1000, "before restart"),
            ("2026-12-01 10:05:00", "core", 1000, "after restart"),
            ("2026-12-01 10:06:00", "core", 1000, "cut by a crash"),
            ("2026-12-01 10:07:00", "core", 1000, "last")])
        self.assertNotIn("skipped", r.stderr)

    def test_15_usage_and_missing_file(self):
        r = self.run_script(log=False, db=False)
        self.assertEqual(r.returncode, 1)
        r = subprocess.run([sys.executable, SCRIPT, os.path.join(self._tmp.name, "nope.log"), self.db],
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
