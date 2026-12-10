# Convert a UniqLogger file log into a SQLite database like the one of the library's database writer
"""Usage: flog2dblog.py [--encoding ENC] <logfile> [<dbfile>]

Reads a log written by UniqLogger's file writer and stores each message in the tables ul_level and
ul_event of <dbfile> (default uniqlogger.db), created if missing; an existing database is appended to.
The default encoding is utf-8. Exit codes: 0 ok, 1 bad usage, 2 no such log file, 3 the log cannot be
decoded, 4 database error. On errors 3 and 4 nothing is written to ul_event.

Limits: a line of a message that itself starts with '[a] [b] [c] ' followed by a known level name is
taken as a new message. A time stamp, module name or instance tag that contains ']' is not recognised,
nor are custom encasing or spacing characters set with the library's formatting API. A message whose
level is written as UNKNOWN (a level without a name) cannot be stored: it is skipped and reported.
The separator line the file writer writes when it opens a log file that already holds text (since
1.4.0: a line of 80 '=') is not stored, nor the empty line before it.
"""
import argparse
import os
import re
import sqlite3
import sys
import time

DEFAULT_DB = "uniqlogger.db"

# Level names and values written by the library: lib/src/UniqLogger.cpp, lib/src/unqlog_common.h.
LEVELS = (("FATAL", 0), ("EMERGENCY", 5), ("ALARM", 8), ("CRITICAL", 10), ("ERROR", 50),
          ("WARNING", 100), ("NOTICE", 500), ("INFO", 1000), ("DEBUG", 10000),
          ("FULL DEBUG", 100000), ("MONITOR", -10), ("FORCED", -100))
LEVEL_VALUES = dict(LEVELS)
UNNAMED_LEVEL = "UNKNOWN"  # written for a level without a name; cannot be stored

# [ts] [module] [LEVEL] message, and [tag] [ts] [module] [LEVEL] message with an instance tag.
_FIELDS = r"\[([^\]]*)\] "
_TAIL = r"\[([^\]]*)\](?: (.*))?$"
RE_PLAIN = re.compile(r"^" + _FIELDS + _FIELDS + _TAIL)
RE_TAGGED = re.compile(r"^" + _FIELDS + _FIELDS + _FIELDS + _TAIL)

# Written by the file writer where a new run starts in a file that already holds text: lib/src/FileWriter.cpp,
# FileWriter::changeOutputFile(). It follows a newline, so an empty line can precede it.
RUN_SEPARATOR = "=" * 80

DDL = (
    "CREATE TABLE IF NOT EXISTS ul_level ("
    " id INTEGER PRIMARY KEY,"
    " level_name VARCHAR(40),"
    " level_value INTEGER UNIQUE)",
    "CREATE TABLE IF NOT EXISTS ul_event ("
    " id INTEGER PRIMARY KEY,"
    " tstamp TIMESTAMP,"
    " module VARCHAR(40) NOT NULL,"
    " level INTEGER NOT NULL REFERENCES ul_level(level_value),"
    " message VARCHAR(5000))",
)


class LogDecodeError(Exception):
    pass


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        sys.stderr.write("%s: error: %s\n" % (self.prog, message))
        sys.exit(1)


def open_database(path):
    """Open or create the database, make sure the tables and all levels exist."""
    conn = sqlite3.connect(path)
    for ddl in DDL:
        conn.execute(ddl)
    conn.executemany("INSERT OR IGNORE INTO ul_level (level_name, level_value) VALUES (?, ?)", LEVELS)
    return conn


def read_lines(path, encoding):
    """Yield (line number, text without its line terminator); raise LogDecodeError."""
    with open(path, "rb") as f:
        for number, raw in enumerate(f, 1):
            try:
                line = raw.decode(encoding)
            except UnicodeDecodeError as e:
                raise LogDecodeError(
                    "line %d cannot be read as %s (%s); a log written before UniqLogger 1.4.0 "
                    "may need --encoding latin-1" % (number, encoding, e.reason))
            if line.endswith("\r\n"):
                line = line[:-2]
            elif line.endswith("\n"):
                line = line[:-1]
            yield number, line


def match_header(line):
    """Return (ts, module, level name, message) when the line starts a message, else None."""
    m = RE_PLAIN.match(line)
    if m and (m.group(3) in LEVEL_VALUES or m.group(3) == UNNAMED_LEVEL):
        ts, module, level, message = m.groups()
    else:
        m = RE_TAGGED.match(line)
        if not m or not (m.group(4) in LEVEL_VALUES or m.group(4) == UNNAMED_LEVEL):
            return None
        _tag, ts, module, level, message = m.groups()
    return first_tstamp(ts), module, level, message or ""


def first_tstamp(ts):
    """A merged repeated message has '[first - last]': keep the first time stamp."""
    parts = ts.split(" - ")
    if len(parts) == 2 and len(parts[0]) == len(parts[1]):
        return parts[0]
    return ts


def parse(lines):
    """Yield ("msg", line, ts, module, level value, message) and ("skip", line, count, reason)."""
    current = None  # [first line number, ts, module, level name, [text lines]]
    before = 0      # lines before the first message
    for number, line in lines:
        if line == RUN_SEPARATOR:
            if current and len(current[4]) > 1 and current[4][-1] == "":
                current[4].pop()  # the empty line written before the separator
            elif not current and before:
                before -= 1
            continue
        header = match_header(line)
        if header:
            if current:
                yield _finish(current)
            elif before:
                yield ("skip", 1, before, "before the first message")
                before = 0
            current = [number, header[0], header[1], header[2], [header[3]]]
        elif current:
            current[4].append(line)
        else:
            before += 1
    if current:
        yield _finish(current)
    elif before:
        yield ("skip", 1, before, "before the first message")


def _finish(current):
    number, ts, module, level, text = current
    if level not in LEVEL_VALUES:
        return ("skip", number, len(text), "message with an unknown level")
    return ("msg", number, ts, module, LEVEL_VALUES[level], "\n".join(text))


def convert(logfile, dbfile, encoding):
    """Store the messages of logfile; return (stored, lines read, lines skipped)."""
    stored = skipped = lines = 0

    def counted(source):
        nonlocal lines
        for item in source:
            lines = item[0]
            yield item

    conn = open_database(dbfile)
    try:
        with conn:  # one transaction: commit at the end, rollback on any error
            for event in parse(counted(read_lines(logfile, encoding))):
                if event[0] == "msg":
                    conn.execute("INSERT INTO ul_event (tstamp, module, level, message)"
                                 " VALUES (?, ?, ?, ?)", event[2:])
                    stored += 1
                else:
                    _, first, count, reason = event
                    skipped += count
                    where = "line %d" % first if count == 1 else "lines %d-%d" % (first, first + count - 1)
                    sys.stderr.write("%s: skipped, %s\n" % (where, reason))
    finally:
        conn.close()
    return stored, lines, skipped


def main(argv):
    ap = _Parser(prog="flog2dblog.py", description="Convert a UniqLogger file log to a SQLite database.")
    ap.add_argument("--encoding", default="utf-8", help="encoding of the log (default utf-8)")
    ap.add_argument("logfile")
    ap.add_argument("dbfile", nargs="?", default=DEFAULT_DB, help="default " + DEFAULT_DB)
    args = ap.parse_args(argv)
    if not os.path.isfile(args.logfile):
        sys.stderr.write("No such file: %s\n" % args.logfile)
        return 2
    try:
        "".encode(args.encoding)
    except LookupError:
        ap.error("unknown encoding: %s" % args.encoding)
    t0 = time.time()
    try:
        stored, lines, skipped = convert(args.logfile, args.dbfile, args.encoding)
    except LogDecodeError as e:
        sys.stderr.write("Error: %s; nothing stored\n" % e)
        return 3
    except (sqlite3.Error, OSError) as e:
        sys.stderr.write("Database error: %s; nothing stored\n" % e)
        return 4
    print("%d messages stored, %d lines read, %d lines skipped, %.3f s"
          % (stored, lines, skipped, time.time() - t0))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
