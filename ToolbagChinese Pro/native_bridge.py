"""Explicit bridge for the plugin-only dictionary DLL. No automatic loading."""
import ctypes


class NativeBridge:
    def __init__(self, dll_path):
        self.dll = ctypes.CDLL(str(dll_path))
        self.dll.PluginApiVersion.argtypes = []
        self.dll.PluginApiVersion.restype = ctypes.c_int
        if self.dll.PluginApiVersion() != 1:
            raise RuntimeError("原生接口版本不匹配")
        self.dll.PluginInitialize.argtypes = [ctypes.c_wchar_p]
        self.dll.PluginInitialize.restype = ctypes.c_int
        self.dll.PluginSetLanguage.argtypes = [ctypes.c_int]
        self.dll.PluginSetLanguage.restype = ctypes.c_int
        self.dll.PluginTranslate.argtypes = [ctypes.c_char_p]
        self.dll.PluginTranslate.restype = ctypes.c_char_p

    def initialize(self, dictionary_path):
        result = self.dll.PluginInitialize(str(dictionary_path))
        if result != 0:
            raise RuntimeError(f"词库初始化失败，状态 {result}")

    def set_language(self, language):
        value = {"en_US": 0, "zh_CN": 1}[language]
        result = self.dll.PluginSetLanguage(value)
        if result != 0:
            raise RuntimeError(f"语言设置失败，状态 {result}")

    def translate(self, text):
        if text is None:
            return None
        if "\0" in text:
            raise ValueError("文本不能包含空字符")
        return self.dll.PluginTranslate(text.encode("utf-8")).decode("utf-8")

    def configure_hooks(self):
        self.dll.PluginAttachFontHooks.argtypes = [ctypes.c_void_p] * 3
        self.dll.PluginAttachFontHooks.restype = ctypes.c_int
        self.dll.PluginDisableFontHooks.argtypes = []
        self.dll.PluginDisableFontHooks.restype = ctypes.c_int
        self.dll.PluginHookStatus.argtypes = []
        self.dll.PluginHookStatus.restype = ctypes.c_int

    def attach_hooks(self, primary, secondary, measure):
        result = self.dll.PluginAttachFontHooks(primary, secondary, measure)
        if result != 0:
            raise RuntimeError(f"原生 Hook 启用失败，状态 {result}")

    def disable_hooks(self):
        result = self.dll.PluginDisableFontHooks()
        if result != 0:
            raise RuntimeError(f"原生 Hook 停用失败，状态 {result}")

    def configure_toolbag(self):
        self.dll.PluginCheckToolbag.argtypes = []
        self.dll.PluginCheckToolbag.restype = ctypes.c_int
        self.dll.PluginAttachToolbag.argtypes = []
        self.dll.PluginAttachToolbag.restype = ctypes.c_int

    def check_toolbag(self):
        return self.dll.PluginCheckToolbag()

    def attach_toolbag(self):
        result = self.dll.PluginAttachToolbag()
        if result != 0:
            raise RuntimeError(f"八猴版本校验或启用失败，状态 {result}")
