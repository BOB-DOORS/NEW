import unittest
from pathlib import Path

from tools.rbxl_to_instances import PlaceFormatError, load_place

ROOT = Path(__file__).resolve().parents[1]
BASEPLATE = ROOT / "assets" / "places" / "Baseplate.rbxl.gz"


class BaseplateImportTests(unittest.TestCase):
    def test_imports_actual_binary_baseplate_properties(self):
        result = load_place(BASEPLATE)
        self.assertEqual(result["format"], "instance-scene")
        self.assertEqual(result["version"], 1)
        self.assertEqual(len(result["instances"]), 1)
        part = result["instances"][0]
        self.assertEqual(part["name"], "Baseplate")
        self.assertEqual(part["className"], "Part")
        self.assertEqual(part["shape"], "Block")
        self.assertEqual(part["position"], [0.0, -10.0, 0.0])
        self.assertEqual(part["size"], [512.0, 20.0, 512.0])
        self.assertEqual(part["rotation"], [0.0, 0.0, 0.0])
        self.assertEqual(part["color"], [0.388235, 0.372549, 0.384314])
        self.assertEqual(part["roughness"], 0.78)

    def test_rejects_non_place_input(self):
        with self.assertRaises(PlaceFormatError):
            from tools.rbxl_to_instances import convert_place
            convert_place(b"not a Roblox place")


if __name__ == "__main__":
    unittest.main()
