"""Exercise the dictionary DLL from a simulated host, without patching code."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "ToolbagChinese Pro"))
from native_bridge import NativeBridge


class SimulatedHostTest(unittest.TestCase):
    def test_host_lifecycle(self):
        bridge = NativeBridge(ROOT / "build" / "plugin" / "ToolbagChinesePlugin.dll")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "dictionary.json"
            # A failed initialization leaves the host in English and permits retry.
            self.assertEqual(bridge.dll.PluginInitialize(str(path)), 2)
            self.assertEqual(bridge.dll.PluginSetLanguage(1), 1)
            self.assertEqual(bridge.translate("Open"), "Open")
            path.write_text('{"translations":{}}', encoding="utf-8")
            self.assertEqual(bridge.dll.PluginInitialize(str(path)), 3)
            path.write_text(json.dumps({"translations": {"Open": "打开", "Save": "保存"}},
                                       ensure_ascii=False), encoding="utf-8")
            bridge.initialize(path)
            # Repeated initialization must preserve the loaded dictionary.
            self.assertEqual(bridge.dll.PluginInitialize(str(path) + ".missing"), 0)
            for _ in range(10):
                bridge.set_language("zh_CN")
                self.assertEqual(bridge.translate("Open"), "打开")
                self.assertEqual(bridge.translate("Save"), "保存")
                self.assertEqual(bridge.translate(" Open "), " Open ")
                self.assertEqual(bridge.translate(""), "")
                self.assertIsNone(bridge.translate(None))
                bridge.set_language("en_US")
                self.assertEqual(bridge.translate("Open"), "Open")
            # Concurrent readers may observe either language during a switch.
            barrier = threading.Barrier(5)

            def reader():
                barrier.wait()
                return [bridge.translate("Open") for _ in range(2000)]

            def switcher():
                barrier.wait()
                for _ in range(2000):
                    bridge.set_language("zh_CN")
                    bridge.set_language("en_US")

            with ThreadPoolExecutor(max_workers=5) as pool:
                readers = [pool.submit(reader) for _ in range(4)]
                writer = pool.submit(switcher)
                writer.result()
                for future in readers:
                    values = future.result()
                    self.assertEqual(len(values), 2000)
                    self.assertEqual(set(values) - {"Open", "打开"}, set())
            # Deactivation restores original text for subsequent calls.
            bridge.set_language("en_US")
            self.assertEqual(bridge.translate("Save"), "Save")


if __name__ == "__main__":
    unittest.main()
