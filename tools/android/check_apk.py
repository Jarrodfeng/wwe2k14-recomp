#!/usr/bin/env python3
"""Session 95 (piece LIFE): what the built APK must say, read back from the APK itself.

  py tools\\android\\check_apk.py <apk> --build-tools <folder>

Checks (exit 1 and one FAIL line each when wrong):
  - every activity's configChanges holds all the bits a running game must survive (SDL cannot rebuild its activity);
  - android:hasFragileUserData is on: uninstalling asks to keep the data (the saves live in the app's files folder);
  - versionCode is the one android\\VERSION gives and above 502 (android-v0.5.2, the highest code the old three-part sum shipped): a lower
    one fails to install as an update;
  - versionName is android\\VERSION;
  - the native libraries the activities load are in lib/arm64-v8a (Session 98: libviewer.so for ViewerActivity too);
  - (S112 APPFOLDER) no storage permission (MANAGE_EXTERNAL_STORAGE, READ / WRITE_EXTERNAL_STORAGE) and no requestLegacyExternalStorage,
    read from the manifest and from `aapt2 dump badging`: All files access got the APK flagged by six virus scanners (android-v0.5.0);
  - the signing key's SHA-256 is tools\\android\\signing_fingerprint.txt: an APK from another key fails to install as an update,
    and the only way out for a player is to uninstall. --no-signature skips this one (an unsigned APK).
"""
import argparse
import re
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
# S112 HOTFIXVER: the highest versionCode ever shipped, android-v0.5.2 under the old sum major*10000 + minor*100 + patch (18 was the last
# hand-set one before that). Every code the four-part rule gives from android-v0.5.2 on (5020) is above it.
LAST_SHIPPED_CODE = 502
ACTIVITIES = ('LauncherActivity', 'GameActivity', 'TouchEditActivity', 'ViewerActivity')  # Session 98: + the Arena Viewer
# Session 98 (Arena Viewer phone port, stage C): the native libraries every APK must carry (each activity's getLibraries()).
LIBRARIES = ('libc++_shared.so', 'librexruntime.so', 'libmain.so', 'liblauncher.so', 'libviewer.so')
# S112 APPFOLDER (docs\research\s112\APPFOLDER.md): the permissions that got android-v0.5.0 flagged by six virus scanners; the player's files
# live in the app's own folder (UserFolder.java) and FilesProvider shows them in the Files app, so no APK carries these.
STORAGE_PERMISSIONS = ('android.permission.MANAGE_EXTERNAL_STORAGE', 'android.permission.READ_EXTERNAL_STORAGE',
                       'android.permission.WRITE_EXTERNAL_STORAGE')
# android.content.pm.ActivityInfo CONFIG_* (the values aapt writes for the manifest's names).
CONFIG_BITS = {
    'mcc': 0x1, 'mnc': 0x2, 'locale': 0x4, 'touchscreen': 0x8, 'keyboard': 0x10, 'keyboardHidden': 0x20, 'navigation': 0x40,
    'orientation': 0x80, 'screenLayout': 0x100, 'uiMode': 0x200, 'screenSize': 0x400, 'smallestScreenSize': 0x800,
    'density': 0x1000, 'layoutDirection': 0x2000, 'colorMode': 0x4000, 'grammaticalGender': 0x8000,
    'fontWeightAdjustment': 0x10000000, 'fontScale': 0x40000000,
}


def version_code(version: str) -> int:
    """S112 HOTFIXVER (Jarrod: hotfixes get a real four-part number): android-vMAJOR.MINOR.PATCH[.HOTFIX] (HOTFIX 1-9, absent = 0)
    -> major*100000 + minor*1000 + patch*10 + hotfix. The one rule: build_apk.ps1 and bump_version.ps1 ask `--version-code`;
    tools\\build_stamp.cmake (WWE2K14_BUILD_APK) carries the same sum, tools\\android\\test_version_code.py holds the two together."""
    m = re.fullmatch(r'android-v(\d+)\.(\d+)\.(\d+)(?:\.([1-9]))?', version)
    if not m:
        raise ValueError(f'android\\VERSION is not android-vMAJOR.MINOR.PATCH[.HOTFIX] (hotfix 1-9): {version!r}')
    major, minor, patch = (int(g) for g in m.groups()[:3])
    hotfix = int(m.group(4) or 0)
    if minor > 99 or patch > 99:
        raise ValueError(f'android\\VERSION: minor and patch must stay under 100: {version!r}')
    return major * 100000 + minor * 1000 + patch * 10 + hotfix


def parse_manifest(text: str):
    """aapt's xmltree dump -> [(element, {attribute: raw value})] in file order."""
    elements = []
    for line in text.splitlines():
        s = line.strip()
        m = re.match(r'E: (\S+)', s)
        if m:
            elements.append((m.group(1), {}))
            continue
        m = re.match(r'A: (?:http://schemas\.android\.com/apk/res/)?(?:android:)?([A-Za-z]+)(?:\(0x[0-9a-f]+\))?=(.*)', s)
        if m and elements:
            elements[-1][1][m.group(1)] = m.group(2)
    return elements


def int_value(raw: str):
    m = re.search(r'\(type 0x[0-9a-f]+\)(0x[0-9a-f]+)', raw)
    return int(m.group(1), 16) if m else None


def str_value(raw: str):
    m = re.match(r'"([^"]*)"', raw)
    return m.group(1) if m else None


def known_fingerprint() -> str:
    path = HERE / 'signing_fingerprint.txt'
    if not path.is_file():
        return ''
    for line in path.read_text(encoding='ascii').splitlines():
        line = line.strip().lower()
        if re.fullmatch(r'[0-9a-f]{64}', line):
            return line
    return ''


def storage_fails(elements) -> list:
    """S112 APPFOLDER: pure part. A storage permission or requestLegacyExternalStorage in the parsed manifest = one fail each."""
    fails = []
    for e, a in elements:
        if e == 'uses-permission' and str_value(a.get('name', '')) in STORAGE_PERMISSIONS:
            fails.append(f'the manifest asks for {str_value(a["name"])} (scanners flag it; the files live in the app folder)')
        if e == 'application' and int_value(a.get('requestLegacyExternalStorage', '')) not in (None, 0):
            fails.append('android:requestLegacyExternalStorage is on')
    return fails


def badging_storage_fails(text: str) -> list:
    """S112 APPFOLDER: pure part. `aapt2 dump badging` lines `uses-permission: name='...'` naming a storage permission = one fail each
    (badging also lists the permissions Android implies for an old targetSdk: a second reading of the same rule)."""
    fails = []
    for m in re.finditer(r"^uses-permission(?:-sdk-23)?: name='([^']+)'", text, re.M):
        if m.group(1) in STORAGE_PERMISSIONS:
            fails.append(f'aapt2 dump badging lists {m.group(1)}')
    return fails


def check_manifest(text: str, version: str, release: bool = False) -> list:
    fails = []
    elements = parse_manifest(text)
    manifest = next((a for e, a in elements if e == 'manifest'), {})
    application = next((a for e, a in elements if e == 'application'), {})
    want_code = version_code(version)
    code = int_value(manifest.get('versionCode', ''))
    if code != want_code:
        fails.append(f'versionCode is {code}, android\\VERSION gives {want_code}')
    if code is None or code <= LAST_SHIPPED_CODE:
        fails.append(f'versionCode {code} is not above {LAST_SHIPPED_CODE}: it would not install as an update')
    name = str_value(manifest.get('versionName', ''))
    if name not in ((version,) if release else (version, version + '-streamfree')):   # S103 ANS: -streamfree marks a stream-free DEV test APK only; a release APK (--release) says exactly android\\VERSION
        fails.append(f'versionName is {name}, android\\VERSION says {version}')
    if int_value(application.get('hasFragileUserData', '')) in (None, 0):
        fails.append('android:hasFragileUserData is not on')
    want_bits = 0
    for bit in CONFIG_BITS.values():
        want_bits |= bit
    for activity in ACTIVITIES:
        found = [a for e, a in elements if e == 'activity' and (str_value(a.get('name', '')) or '').endswith('.' + activity)]
        if len(found) != 1:
            fails.append(f'{activity}: {len(found)} activities in the manifest')
            continue
        bits = int_value(found[0].get('configChanges', '')) or 0
        missing = [n for n, b in CONFIG_BITS.items() if not bits & b]
        if missing:
            fails.append(f'{activity}: configChanges lacks {"|".join(missing)}')
    fails += storage_fails(elements)
    return fails


STREAM_FREE_MARK = b'the scene host is the poster'   # logged by src/renderer_host/host_start.cpp: only the stream-free build has this string


def check_stream_free(apk: str) -> list:
    """2026-11-18: a release APK is the stream-free build; lib/arm64-v8a/libmain.so must carry a string only that build has."""
    with zipfile.ZipFile(apk) as z:
        try:
            data = z.read('lib/arm64-v8a/libmain.so')
        except KeyError:
            return ['lib/arm64-v8a/libmain.so is missing (cannot tell the build)']
    return [] if STREAM_FREE_MARK in data else ['libmain.so is not the stream-free build (no "the scene host is the poster" string): a release APK is built stream-free']


def release_version_fails(data: bytes, version: str) -> list:
    """S105 ADEV: pure part. A player (release) libmain.so carries the PC version as `vX.Y.Z` and never `vX.Y.Z+dev` (CMake appends +dev unless WWE2K14_RELEASE=ON)."""
    v = version.strip().encode('ascii')
    if v + b'+dev' in data:
        return [f'libmain.so says "{version.strip()}+dev": the game library was not built with -DWWE2K14_RELEASE=ON (build_all.ps1 -Release)']
    if v + b'\0' not in data:
        return [f'libmain.so does not carry the version string "{version.strip()}" (cannot tell the build)']
    return []


def check_release_version(apk: str, pc_version: str) -> list:
    with zipfile.ZipFile(apk) as z:
        try:
            data = z.read('lib/arm64-v8a/libmain.so')
        except KeyError:
            return ['lib/arm64-v8a/libmain.so is missing (cannot tell the build)']
    return release_version_fails(data, pc_version)


def check_libraries(apk: str) -> list:
    with zipfile.ZipFile(apk) as z:
        names = set(z.namelist())
    return [f'lib/arm64-v8a/{n} is not in the APK' for n in LIBRARIES if f'lib/arm64-v8a/{n}' not in names]


SHADER_LIST = 'assets/shader_list.txt'   # S110 ANDROIDREADY: build_apk.ps1 packs db\shaders\shader_list.txt here; GameActivity.installShaderList puts it in the files folder


def shader_list_fails(names, packed, tree) -> list:
    """S110 ANDROIDREADY: pure part. `names` = the APK's entry names, `packed` = assets/shader_list.txt's bytes (None = absent), `tree` = this
    tree's db/shaders/shader_list.txt bytes (None = the tree has none). The APK must carry the tree's list byte for byte: the phone's pipeline
    seed and shader import read only that copy."""
    if tree is None:
        return []
    if SHADER_LIST not in names or packed is None:
        return [f'{SHADER_LIST} is not in the APK (build_apk.ps1 packs db\\shaders\\shader_list.txt): the phone would read no pipeline seed']
    if packed != tree:
        return [f'{SHADER_LIST} ({len(packed)} bytes) is not db\\shaders\\shader_list.txt ({len(tree)} bytes): the APK was packed from another list']
    return []


def check_shader_list(apk: str, tree_path: Path) -> list:
    tree = tree_path.read_bytes() if tree_path.is_file() else None
    with zipfile.ZipFile(apk) as z:
        names = set(z.namelist())
        packed = z.read(SHADER_LIST) if SHADER_LIST in names else None
    return shader_list_fails(names, packed, tree)


def check_signature(apk: str, tools: Path) -> list:
    out = subprocess.run([str(tools / 'apksigner.bat'), 'verify', '--print-certs', apk], capture_output=True, text=True, shell=False)
    m = re.search(r'certificate SHA-256 digest: ([0-9a-f]{64})', out.stdout)
    if out.returncode or not m:
        return [f'apksigner verify failed: {(out.stdout + out.stderr).strip()[:300]}']
    actual = m.group(1)
    print(f'signing key SHA-256: {actual}')
    known = known_fingerprint()
    if not known:
        return ['tools\\android\\signing_fingerprint.txt has no fingerprint']
    if actual != known:
        return [f'signed with another key: {actual}, tools\\android\\signing_fingerprint.txt says {known}']
    return []


def code_command(version: str) -> int:
    """S112 HOTFIXVER: `check_apk.py --version-code android-vX.Y.Z[.H]` prints the versionCode (exit 0); exit 2 = not a version,
    exit 3 = not above LAST_SHIPPED_CODE (it would not install over a shipped APK)."""
    try:
        code = version_code(version)
    except ValueError as e:
        print(f'check_apk: {e}')
        return 2
    if code <= LAST_SHIPPED_CODE:
        print(f'check_apk: versionCode {code} from {version} is not above {LAST_SHIPPED_CODE}: it would not install as an update')
        return 3
    print(code)
    return 0


def main() -> int:
    if len(sys.argv) == 3 and sys.argv[1] == '--version-code':
        return code_command(sys.argv[2])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('apk')
    ap.add_argument('--build-tools', required=True, help="the Android SDK's build-tools folder (aapt, apksigner)")
    ap.add_argument('--no-signature', action='store_true')
    ap.add_argument('--stream-free', action='store_true', help='libmain.so must be the stream-free build (a release APK: S115 STREAMDEL, the one game build; catches an old stream libmain.so packed by mistake)')
    ap.add_argument('--release', action='store_true', help='a release APK: versionName must be exactly android\\VERSION (no -streamfree)')
    ap.add_argument('--version-file', default=str(ROOT / 'android' / 'VERSION'))
    args = ap.parse_args()
    tools = Path(args.build_tools)
    dump = subprocess.run([str(tools / 'aapt.exe'), 'dump', 'xmltree', args.apk, 'AndroidManifest.xml'],
                          capture_output=True, text=True)
    if dump.returncode:
        print(f'check_apk: FAIL aapt: {dump.stderr.strip()[:300]}')
        return 1
    version = Path(args.version_file).read_text(encoding='ascii').strip()
    fails = check_manifest(dump.stdout, version, args.release)
    fails += check_libraries(args.apk)
    badging = subprocess.run([str(tools / 'aapt2.exe'), 'dump', 'badging', args.apk], capture_output=True, text=True)   # S112 APPFOLDER
    fails += [f'aapt2 dump badging failed: {badging.stderr.strip()[:300]}'] if badging.returncode else badging_storage_fails(badging.stdout)
    fails += check_shader_list(args.apk, ROOT / 'db' / 'shaders' / 'shader_list.txt')   # S110 ANDROIDREADY
    if args.release:
        fails += check_release_version(args.apk, (ROOT / 'VERSION').read_text(encoding='ascii').splitlines()[0])
    if args.stream_free:
        fails += check_stream_free(args.apk)
    if not args.no_signature:
        fails += check_signature(args.apk, tools)
    for f in fails:
        print(f'check_apk: FAIL {f}')
    if not fails:
        with zipfile.ZipFile(args.apk) as z:
            kind = 'dev (+dev)' if b'+dev\0' in z.read('lib/arm64-v8a/libmain.so') else 'release (no +dev)'
        print(f'check_apk: ok ({version}, versionCode {version_code(version)}, configChanges and hasFragileUserData as asked, no storage permission, '
              f'{len(LIBRARIES)} native libraries present, {SHADER_LIST} as in the tree, libmain {kind})')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
