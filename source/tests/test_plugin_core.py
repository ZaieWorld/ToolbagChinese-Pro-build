"""Run after build_plugin.bat with a 64-bit Windows Python interpreter."""
import ctypes
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "ToolbagChinese Pro"))
from native_bridge import NativeBridge


class PluginCoreTest(unittest.TestCase):
    def test_dictionary_lifecycle(self):
        bridge = NativeBridge(ROOT / "build" / "plugin" / "ToolbagChinesePlugin.dll")
        dll = bridge.dll
        # Language changes require initialization and reject invalid values.
        self.assertEqual(dll.PluginSetLanguage(1), 1)
        self.assertEqual(dll.PluginSetLanguage(-1), 2)
        self.assertEqual(dll.PluginSetLanguage(2), 2)
        self.assertEqual(dll.PluginInitialize(None), 1)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "dictionary.json"
            # Missing files and invalid dictionaries must leave initialization retryable.
            self.assertEqual(dll.PluginInitialize(str(path)), 2)
            path.write_text('{"translations":{}}', encoding="utf-8")
            self.assertEqual(dll.PluginInitialize(str(path)), 3)
            path.write_text(json.dumps({"translations": {"Open": "打开"}},
                                       ensure_ascii=False), encoding="utf-8")
            self.assertEqual(dll.PluginInitialize(str(path)), 0)
            # English is the original input until Chinese is enabled.
            self.assertEqual(bridge.translate("Open"), "Open")
            bridge.set_language("zh_CN")
            self.assertEqual(bridge.translate("Open"), "打开")
            self.assertEqual(bridge.translate("Unknown"), "Unknown")
            self.assertIsNone(bridge.translate(None))
            bridge.set_language("en_US")
            self.assertEqual(bridge.translate("Open"), "Open")
            # Reinitialization preserves the existing dictionary.
            self.assertEqual(dll.PluginInitialize(str(path) + ".missing"), 0)
            bridge.set_language("zh_CN")
            self.assertEqual(bridge.translate("Open"), "打开")


if __name__ == "__main__":
    unittest.main()
