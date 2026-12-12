"""Checked, shell-quoted base APK path for one exact private Android package."""
import re
import shlex

def quoted_private_apk_path(output):
    if not isinstance(output,str) or len(output)>4096:
        raise ValueError('Invalid pm path size/type')
    # Android API21 direct and modern randomized base-APK layouts; exact package.
    match=re.fullmatch(r'package:(/data/app/(?:~~[A-Za-z0-9_+=~-]+/)?org\.cara\.emu\.debug-[A-Za-z0-9_+=~-]+/base\.apk)',output)
    if not match:
        raise ValueError('Unexpected private package base APK path')
    return shlex.quote(match.group(1))
