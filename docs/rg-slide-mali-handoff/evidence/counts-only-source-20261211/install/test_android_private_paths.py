"""CPU Android pm-path validation: retained historical CP2 pm path plus synthetic cases; no ADB or app actions. Retained positive is parsing input, not current-device identity proof."""
import unittest,shlex
from android_private_paths import quoted_private_apk_path

class PrivateAPKPaths(unittest.TestCase):
 def test_valid_randomized_and_legacy(self):
  for path in ['/data/app/~~Gvj0T1dpLxJoKWKUAStYVA==/org.cara.emu.debug-xfjs56l7cmbzRphJnGsd1w==/base.apk','/data/app/~~Ab_c-123==/org.cara.emu.debug-aB~_123+/base.apk','/data/app/org.cara.emu.debug-1/base.apk']:
   with self.subTest(path=path):self.assertEqual(shlex.split(quoted_private_apk_path('package:'+path)),[path])
 def test_reject_wrong_package_or_shell_and_transport(self):
  base='package:/data/app/~~abc==/org.cara.emu.debug-123==/base.apk'
  for value in [None,7,base+'\n',base+'\n'+base,base+';id',base+'\x00',base.replace('org.cara.emu.debug','org.cara.emu'),base.replace('base.apk','split.apk'),base.replace('/data/app/','/data/app/../'),base.replace('~~abc==/','../../'),base.replace('~~abc==/','$(id)/'),base.replace('~~abc==/','`id`/'),base.replace('123==','123= a'),base.replace('123==','123\"'),base.replace('/data/app/','/sdcard/'),base.replace('package:',''),base.replace('org.cara.emu.debug-','org.cara.emu.debugger-'),'x'*4097]:
   with self.subTest(value=repr(value)):
    with self.assertRaises(ValueError):quoted_private_apk_path(value)

if __name__=='__main__':unittest.main()
