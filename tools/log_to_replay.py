#!/usr/bin/env python3
"""Turn a QZ debug log into a CSV that tst/Devices/TestLogReplay.cpp plays through the driver.

    python3 tools/log_to_replay.py domyosbike debug-....log tst/Devices/data/replay-domyos-eb900b.csv

Only the packets listed in DRIVERS and the numbers QZ printed for them are written, with the characteristic and the
milliseconds from the first packet: no names, addresses, dates, user ids or anything else of the log. A log with a
heart rate in these packets is refused.

A new driver needs its entry here and a test in TestLogReplay.cpp. Status packets that come in two parts, as on some
Domyos consoles, are not supported.
"""

import argparse
import sys

# driver: (start of the packets to keep, byte of the packet with the heart rate, {column: text before the number},
#          the characteristics the driver can listen to: with more than one, the log says which one the machine has)
DRIVERS = {
    "domyosbike": (
        "f0 bc",
        18,
        {
            "speed": "Current speed: ",
            "cadence": "Current cadence: ",
            "resistance": "Current resistance: ",
            "watts": "Current Watt: ",
        },
        ("49535343-1e4d-4bd9-ba61-23c647249616",),
    ),
    # 02 51 is the status. 02 52 01 is left out on purpose: it carries the id of the user
    "fitshowtreadmill": (
        "02 51",
        13,
        {
            "speed": "Current speed: ",
            "inclination": "Current incline: ",
            "steps": "Current step countl: ",
        },
        ("0000fff1-0000-1000-8000-00805f9b34fb", "0000ffe4-0000-1000-8000-00805f9b34fb",
         "0000ae02-0000-1000-8000-00805f9b34fb"),
    ),
}


def packet_of(line):
    """The bytes of a line like '... " << 17 02 51 03 ... 03"', or None."""
    start = line.find('" << ')
    if start < 0:
        return None
    words = line[start + 5:].split('"')[0].split()
    if len(words) < 2 or not words[0].isdigit() or int(words[0]) != len(words) - 1:
        return None
    for word in words[1:]:
        if len(word) != 2 or any(c not in "0123456789abcdef" for c in word):
            return None
    return " ".join(words[1:])


def time_of(line):
    """The milliseconds QZ writes before the level of the message."""
    return int(line.split(" Debug:")[0].split()[-1])


def rows_of(lines, driver):
    start, _, columns, characteristics = DRIVERS[driver]
    characteristic = characteristics[0] if len(characteristics) == 1 else None
    rows = []
    current = None
    for line in lines:
        if characteristic is None and '"c -> "' in line:
            for uuid in characteristics:
                if uuid in line:
                    characteristic = uuid
        packet = packet_of(line)
        if packet is not None:
            current = None
            if packet.startswith(start):
                current = {"ms": time_of(line), "characteristic": characteristic, "packet": packet}
                rows.append(current)
            continue
        if current is None:
            continue
        for column, text in columns.items():
            at = line.find('"' + text)
            if at >= 0 and column not in current:
                current[column] = float(line[at + 1 + len(text):].split('"')[0])
    return rows


def has_heart_rate(rows, driver):
    at = DRIVERS[driver][1]
    for row in rows:
        words = row["packet"].split()
        if len(words) > at and words[at] != "00":
            return True
    return False


def fitshow_numbers(rows):
    """QZ prints the fields of the packet, not what the driver makes of them. The belt moves only in status 3. A short
    packet has no numbers: with status 0 (idle), 5, 6, 7 (error, safety, study) or 8 (Tunturi T80) the driver sets
    speed and inclination to 0, with another one, like the countdown, it keeps them. 0 steps means the console has not
    counted yet: the driver estimates them meanwhile."""
    speed = inclination = 0.0
    for row in rows:
        status = row["packet"].split()[2]
        if "speed" not in row:
            if status in ("00", "05", "06", "07", "08"):
                speed = inclination = 0.0
            row["speed"] = speed
            row["inclination"] = inclination
        elif status != "03":
            row["speed"] = 0.0
        speed = row["speed"]
        inclination = row.get("inclination", inclination)
        if row.get("steps") == 0:
            del row["steps"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("driver", choices=sorted(DRIVERS))
    parser.add_argument("log")
    parser.add_argument("csv")
    parser.add_argument("--skip", type=int, default=0, help="leave out this many packets at the start")
    args = parser.parse_args()

    with open(args.log, encoding="utf-8", errors="replace") as log:
        rows = rows_of(log, args.driver)[args.skip:]
    columns = list(DRIVERS[args.driver][2])
    if not any(c in row for row in rows for c in columns):
        sys.exit("no packets of %s with numbers in this log" % args.driver)
    if rows[0]["characteristic"] is None:
        sys.exit("the log does not name the characteristic: it has to begin before the connection")
    if has_heart_rate(rows, args.driver):
        sys.exit("the packets have a heart rate: use another log")
    if args.driver == "fitshowtreadmill":
        fitshow_numbers(rows)

    with open(args.csv, "w", encoding="ascii", newline="\n") as out:
        out.write(",".join(["ms", "characteristic", "packet"] + columns) + "\n")
        for row in rows:
            out.write(",".join([str(row["ms"] - rows[0]["ms"]), row["characteristic"],
                                row["packet"].replace(" ", "")] +
                               ["%g" % row[c] if c in row else "" for c in columns]) + "\n")
    print("%d packets" % len(rows))


if __name__ == "__main__":
    main()
