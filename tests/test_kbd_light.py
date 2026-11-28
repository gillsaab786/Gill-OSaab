import tempfile
import unittest
from pathlib import Path

from helpers import load

kl = load("usr/libexec/gill-osaab/gosaab-kbd-light")


class KeyboardLight(unittest.TestCase):
    def leds(self, d, top, cur):
        led = Path(d, "platform::kbd_backlight")
        led.mkdir()
        (led / "max_brightness").write_text(f"{top}\n")
        (led / "brightness").write_text(f"{cur}\n")
        Path(d, "input3::capslock").mkdir()
        return Path(d)

    def test_levels_on_a_three_step_light(self):
        with tempfile.TemporaryDirectory() as d:
            leds = self.leds(d, 3, 2)
            self.assertEqual(kl.find(leds), ("platform::kbd_backlight", 3))
            self.assertEqual([kl.value_for(lv, 3) for lv in ("off", "low", "medium", "high")], [0, 1, 2, 3])
            self.assertEqual(kl.status(leds)["level"], "medium")

    def test_two_step_and_fine_lights(self):
        self.assertEqual(kl.value_for("low", 1), 1)  # on/off light: low is still on
        self.assertEqual([kl.value_for(lv, 255) for lv in ("low", "medium", "high")], [87, 171, 255])
        self.assertEqual(kl.level_for(90, 255), "low")
        self.assertEqual(kl.level_for(0, 255), "off")

    def test_fn_key_only_keyboard(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "input3::capslock").mkdir()
            self.assertFalse(kl.status(Path(d))["available"])


if __name__ == "__main__":
    unittest.main()
