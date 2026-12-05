#!/usr/bin/env python3
"""S112 APPFOLDER twin: check_apk.storage_fails / badging_storage_fails on fixture text (no APK). Planted: the android-v0.5.2 manifest's
three storage permissions and requestLegacyExternalStorage must FAIL; the manifest without them passes."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_apk as c

NS = 'http://schemas.android.com/apk/res/android:'


def perm(name):
    return f'  E: uses-permission (line=1)\n    A: {NS}name(0x01010003)="{name}" (Raw: "{name}")\n'


def app(legacy):
    s = '  E: application (line=2)\n    A: ' + NS + 'hasFragileUserData(0x01010567)=(type 0x12)0xffffffff\n'
    if legacy:
        s += '    A: ' + NS + 'requestLegacyExternalStorage(0x01010603)=(type 0x12)0xffffffff\n'
    return s


OLD = ('N: android=http://schemas.android.com/apk/res/android\n  E: manifest (line=1)\n' + perm('android.permission.VIBRATE')
       + perm('android.permission.MANAGE_EXTERNAL_STORAGE') + perm('android.permission.READ_EXTERNAL_STORAGE')
       + perm('android.permission.WRITE_EXTERNAL_STORAGE') + app(True))
NEW = ('N: android=http://schemas.android.com/apk/res/android\n  E: manifest (line=1)\n' + perm('android.permission.VIBRATE')
       + perm('android.permission.INTERNET') + app(False))
BADGING_OLD = ("package: name='io.github.jarrodfeng.wwe2k14'\nuses-permission: name='android.permission.VIBRATE'\n"
               "uses-permission: name='android.permission.MANAGE_EXTERNAL_STORAGE'\n"
               "uses-permission: name='android.permission.WRITE_EXTERNAL_STORAGE' maxSdkVersion='29'\n")
BADGING_NEW = ("package: name='io.github.jarrodfeng.wwe2k14'\nuses-permission: name='android.permission.VIBRATE'\n"
               "uses-permission: name='android.permission.INTERNET'\n")

cases = [
    ('0.5.2 manifest (planted)', len(c.storage_fails(c.parse_manifest(OLD))), 4),
    ('0.5.3 manifest', len(c.storage_fails(c.parse_manifest(NEW))), 0),
    ('0.5.2 badging (planted)', len(c.badging_storage_fails(BADGING_OLD)), 2),
    ('0.5.3 badging', len(c.badging_storage_fails(BADGING_NEW)), 0),
]
bad = 0
for what, got, want in cases:
    if got != want:
        bad += 1
        print(f'FAIL {what}: {got} storage fail(s), want {want}')
print('check_apk storage twin: ' + ('FAIL' if bad else f'ok ({len(cases)} cases)'))
sys.exit(1 if bad else 0)
