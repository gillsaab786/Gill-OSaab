import unittest

from helpers import load

ds = load("usr/libexec/gill-osaab/gosaab-display-scale")


class DisplayScale(unittest.TestCase):
    """Same cases as test_auto_scale() in shell/compositor/tests/test_frame.c: both must agree."""

    def test_auto_matches_windows_recommended(self):
        cases = [((2560, 1600, 217, 136), 2.0), ((1280, 800, 152, 95), 1.0), ((1920, 1080, 155, 87), 1.5),
                 ((1920, 1080, 294, 165), 1.5), ((1920, 1080, 344, 194), 1.25), ((1920, 1080, 531, 299), 1.0),
                 ((3840, 2160, 597, 336), 1.5), ((1920, 1080, 0, 0), 1.0)]
        for args, want in cases:
            self.assertEqual(ds.auto_scale(*args), want, args)
        # built-in panels: the real GPD Win Max 2 reports 890 x 500 mm
        self.assertEqual(ds.auto_scale(2560, 1600, 890, 500, True), 2.0)
        self.assertEqual(ds.auto_scale(1920, 1200, 0, 0, True), 1.5)
        self.assertEqual(ds.auto_scale(1280, 800, 0, 0, True), 1.0)

    def test_fixed_choice_and_wlr_randr_json(self):
        out = {"name": "eDP-1", "enabled": True, "physical_size": {"width": 890, "height": 500},
               "modes": [{"width": 1280, "height": 800, "current": False},
                         {"width": 2560, "height": 1600, "current": True}]}
        self.assertEqual(ds.scale_for(out, "auto"), 2.0)
        self.assertEqual(ds.scale_for(out, "1.25"), 1.25)


if __name__ == "__main__":
    unittest.main()
