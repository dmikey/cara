"""Guard the UIKit action ownership that fixed the FF name-confirm crash.

This is a source invariant, not a substitute for a physical iPad replay.
"""

from pathlib import Path
import re
import unittest


SOURCE = (Path(__file__).resolve().parents[1] /
          'emulator/src/ios/software_keyboard.mm').read_text()


class KeyboardActionLifetimeTests(unittest.TestCase):
    def test_action_owns_keyboard_and_request_by_value(self):
        self.assertRegex(SOURCE, re.compile(
            r'MakeAction\(std::shared_ptr<NativeKeyboard> keyboard,\s*'
            r'Frontend::KeyboardConfig request,', re.S))
        self.assertNotIn('auto add = [&]', SOURCE)
        action = SOURCE[SOURCE.index('static UIAlertAction* MakeAction('):]
        self.assertIn('keyboard->Finalize(', action)
        self.assertIn('keyboard->Present(request,', action)
        self.assertNotIn('const Frontend::KeyboardConfig& request', action)


if __name__ == '__main__':
    unittest.main()
