import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import log_to_replay as r

HEAD = "Thu Jan 1 00:00:00 2026 1767225600000 Debug: devices/bluetooth.cpp void bluetooth::debug(const QString &) "


def log(*messages):
    return [HEAD + m + "\n" for m in messages]


class LogToReplayTest(unittest.TestCase):
    def test_packet_with_its_numbers(self):
        rows = r.rows_of(log('" << 5 02 51 00 51 03"', '" << 17 02 51 03 0a fb 07 00 00 00 01 00 00 00 00 00 a5 03"',
                             '"Current speed: 1"', '"Current incline: -5"'), "fitshowtreadmill")
        self.assertEqual(rows[0], {"ms": 1767225600000, "characteristic": None, "packet": "02 51 00 51 03"})
        self.assertEqual(rows[1]["speed"], 1)
        self.assertEqual(rows[1]["inclination"], -5)

    def test_domyos(self):
        rows = r.rows_of(log('" << 26 f0 bc 00 00 00 b8 01 21 00 43 00 01 00 00 08 00 01 00 00 00 e4 00 00 00 01 b8"',
                             '"packetReceived!"', '"Current speed: 28.9"', '"Current cadence: 67"',
                             '"Current resistance: 8"', '"Current heart: 0"', '"Current Watt: 134"'), "domyosbike")
        self.assertEqual({k: v for k, v in rows[0].items() if k not in ("ms", "characteristic", "packet")},
                         {"speed": 28.9, "cadence": 67, "resistance": 8, "watts": 134})
        self.assertEqual(rows[0]["characteristic"], "49535343-1e4d-4bd9-ba61-23c647249616")

    def test_characteristic_of_the_log(self):
        write, notify = "0000fff2-0000-1000-8000-00805f9b34fb", "0000fff1-0000-1000-8000-00805f9b34fb"
        rows = r.rows_of(log('"c -> " "{%s}" QFlags(0x10)' % notify, '"c -> " "{%s}" QFlags(0x4)' % write,
                             '" << 5 02 51 00 51 03"'), "fitshowtreadmill")
        self.assertEqual(rows[0]["characteristic"], notify)

    def test_only_the_listed_packets(self):
        # the id of the user, a heart rate belt, the settings and the name of the device
        rows = r.rows_of(log('" << 17 02 52 01 39 30 00 00 01 00 00 00 00 00 00 00 5a 03"', '" << 2 00 48"',
                             '"user_email" QVariant(QString, "someone@example.com")',
                             '"Found new device: FS-123456"'), "fitshowtreadmill")
        self.assertEqual(rows, [])

    def test_numbers_of_another_packet_are_not_taken(self):
        rows = r.rows_of(log('" << 5 02 51 00 51 03"', '" << 2 00 48"', '"Current speed: 7"'), "fitshowtreadmill")
        self.assertEqual(len(rows), 1)
        self.assertNotIn("speed", rows[0])

    def test_wrong_length_is_not_a_packet(self):
        self.assertIsNone(r.packet_of('" << 6 02 51 00 51 03"'))
        self.assertIsNone(r.packet_of('" << 2 02 5x"'))
        self.assertIsNone(r.packet_of('" << f0 b2 0"'))

    def test_packet_without_its_length(self):
        rows = r.rows_of(log('" << f0 b2 01 d3 04 01 01 01 01 01 01 01 01 1f 01 03 02 03 aa"', '"Current speed: 3"',
                             '"Current incline: 0"', '" << f0 b0 01 d3 74"'), "trxappgateusbtreadmill")
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["packet"], "f0 b2 01 d3 04 01 01 01 01 01 01 01 01 1f 01 03 02 03 aa")
        self.assertEqual((rows[0]["speed"], rows[0]["inclination"]), (3, 0))

    def test_heart_rate(self):
        fitshow = "02 51 03 0a fb 07 00 00 00 01 00 00 00 %s 00 a5 03"
        self.assertTrue(r.has_heart_rate([{"packet": fitshow % "48"}], "fitshowtreadmill"))
        self.assertFalse(r.has_heart_rate([{"packet": fitshow % "00"}, {"packet": "02 51 00 51 03"}],
                                          "fitshowtreadmill"))
        domyos = "f0 bc 00 00 00 b8 01 21 00 43 00 01 00 00 08 00 01 00 %s 00 e4 00 00 00 01 b8"
        self.assertTrue(r.has_heart_rate([{"packet": domyos % "8c"}], "domyosbike"))
        self.assertFalse(r.has_heart_rate([{"packet": domyos % "00"}], "domyosbike"))
        # the first part of a packet that comes in two
        self.assertTrue(r.has_heart_rate([{"packet": (domyos % "8c")[:59]}], "domyosbike"))

    def test_heart_rate_of_two_bytes(self):
        toorx = "f0 b2 01 d3 04 01 01 01 01 01 %s %s 01 1f 01 03 02 03 aa"
        self.assertFalse(r.has_heart_rate([{"packet": toorx % ("01", "01")}], "trxappgateusbtreadmill"))
        self.assertTrue(r.has_heart_rate([{"packet": toorx % ("01", "5a")}], "trxappgateusbtreadmill"))
        self.assertTrue(r.has_heart_rate([{"packet": toorx % ("02", "01")}], "trxappgateusbtreadmill"))

    def test_no_heart_rate_in_the_packets(self):
        self.assertFalse(r.has_heart_rate([{"packet": "f8 a2 01 21 01 00 00 09 00 00 00 00 00 0e 32 00 00 00 0e fd"}],
                                          "kingsmithr1protreadmill"))

    def test_fitshow_numbers(self):
        rows = [{"packet": "02 51 04 1b 00", "speed": 2.7, "inclination": 3.0, "steps": 238.0},
                {"packet": "02 51 03 08 00", "speed": 0.8, "steps": 0.0}, {"packet": "02 51 00 51 03"}]
        r.fitshow_numbers(rows)
        self.assertEqual(rows[0], {"packet": "02 51 04 1b 00", "speed": 0, "inclination": 3, "steps": 238})
        self.assertEqual(rows[1], {"packet": "02 51 03 08 00", "speed": 0.8})
        self.assertEqual(rows[2], {"packet": "02 51 00 51 03", "speed": 0, "inclination": 0})

    def test_fitshow_countdown_keeps_the_values(self):
        rows = [{"packet": "02 51 03 0a", "speed": 1.0, "inclination": -5.0}, {"packet": "02 51 02 03 50 03"},
                {"packet": "02 51 08 59 03"}]
        r.fitshow_numbers(rows)
        self.assertEqual((rows[1]["speed"], rows[1]["inclination"]), (1, -5))
        self.assertEqual((rows[2]["speed"], rows[2]["inclination"]), (0, 0))

    def test_ftms_bike(self):
        data, other = "00002ad2-0000-1000-8000-00805f9b34fb", "00002ada-0000-1000-8000-00805f9b34fb"
        lines = log('"{%s}" 8 " << " "44 00 e4 0c 78 00 4d 00"' % data, '"Current Speed: 33"', '"Current Cadence: 60"',
                    '"Current Resistance: 12"', '"Current Watt: 77"', '"{%s}" 2 " << " "04 01"' % other,
                    '"Current Watt: 5"')
        rows = r.rows_of(lines, "ftmsbike")
        self.assertEqual(len(rows), 1)
        self.assertEqual((rows[0]["characteristic"], rows[0]["packet"]), (data, "44 00 e4 0c 78 00 4d 00"))
        r.ftms_bike_numbers(rows, lines)
        self.assertEqual({k: rows[0].get(k) for k in ("speed", "cadence", "resistance", "watts")},
                         {"speed": 33, "cadence": 60, "resistance": None, "watts": 77})
        r.ftms_bike_numbers(rows, log('"speed_power_based" QVariant(bool, true)'))
        self.assertNotIn("speed", rows[0])

    def test_ftms_bike_with_two_packets(self):
        rows = [{"packet": "01 08 00 00"},
                {"packet": "44 00 e4 0c 78 00 4d 00", "speed": 33.0, "cadence": 60.0, "watts": 77.0},
                {"packet": "01 08 54 00", "resistance": 12.0}]
        r.ftms_bike_numbers(rows, [])
        self.assertEqual(rows[0], {"packet": "01 08 00 00"})
        self.assertEqual(rows[2], {"packet": "01 08 54 00", "speed": 33, "cadence": 60, "watts": 77})

    def test_ftms_bike_that_nobody_pedals(self):
        rows = [{"packet": "44 00 2c 02 00 00 67 00", "cadence": 0.0, "watts": 103.0}]
        r.ftms_bike_numbers(rows, [])
        self.assertEqual((rows[0]["cadence"], rows[0]["watts"]), (0, 0))

    def test_ftms_bike_fields(self):
        packet = "fe 1f c0 08 e8 08 78 00 7a 00 b7 04 00 08 00 4f 00 50 00 1d 00 26 02 09 %s 4f bf 00 00 00"
        self.assertEqual(r.ftms_bike_fields(packet % "00"),
                         {"speed": 2, "average speed": 4, "cadence": 6, "average cadence": 8, "distance": 10,
                          "resistance": 13, "watts": 15, "average watts": 17, "energy": 19, "heart": 24})
        self.assertFalse(r.has_heart_rate([{"packet": packet % "00"}], "ftmsbike"))
        self.assertTrue(r.has_heart_rate([{"packet": packet % "5a"}], "ftmsbike"))
        # the second packet of a bike that sends its data in two: no speed, and none of these fields
        self.assertEqual(r.ftms_bike_fields("01 08 54 00 52 00"), {})


if __name__ == "__main__":
    unittest.main()
