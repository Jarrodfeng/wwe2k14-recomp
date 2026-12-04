// S112 HOTFIXVER (Jarrod: hotfix releases get a real four-part number, v0.5.2.1, on both platforms): the launchers' update checks
// read four-part tags and order them, through the production functions of src\launcher\update_check.h: IsNewer (the compare),
// ReadRelease (the PC's "latest release" answer) and ReadAndroidRelease (the phone's pick from GitHub's release list; only
// "android-v" tags, never the PC's). std + nlohmann only. Build + run: run_hotfix_version.py (+ planted faults).
#include <cstdio>
#include <string>

#include "update_check.h"

static int fails = 0, checks = 0;
static void Check(bool ok, const char* what) {
  ++checks;
  if (!ok) ++fails, std::printf("FAIL %s\n", what);
}

static std::string AndroidRelease(const std::string& tag, bool pre) {
  return "{\"tag_name\":\"" + tag + "\",\"name\":\"" + tag + "\",\"draft\":false,\"prerelease\":" + (pre ? "true" : "false") +
         ",\"html_url\":\"https://github.com/Jarrodfeng/wwe2k14-recomp/releases/tag/" + tag + "\",\"body\":\"notes\",\"assets\":[" +
         "{\"name\":\"wwe2k14-" + tag + ".apk\",\"browser_download_url\":\"https://github.com/Jarrodfeng/wwe2k14-recomp/releases/download/" +
         tag + "/wwe2k14-" + tag + ".apk\",\"size\":123,\"digest\":\"sha256:ab\"}]}";
}
static std::string PcRelease(const std::string& tag) {
  return "{\"tag_name\":\"" + tag + "\",\"name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false,\"html_url\":" +
         "\"https://github.com/Jarrodfeng/wwe2k14-recomp/releases/tag/" + tag + "\",\"body\":\"notes\",\"assets\":[" +
         "{\"name\":\"wwe2k14-recomp-" + tag + ".zip\",\"browser_download_url\":\"https://github.com/Jarrodfeng/wwe2k14-recomp/releases/download/" +
         tag + "/wwe2k14-recomp-" + tag + ".zip\",\"size\":9,\"digest\":\"sha256:cd\"}]}";
}

int main() {
  using launcher::IsNewer;
  using launcher::UpdateInfo;
  // The compare.
  Check(IsNewer("v0.5.2.1", "v0.5.2"), "0.5.2.1 > 0.5.2");
  Check(IsNewer("v0.5.3", "v0.5.2.1"), "0.5.3 > 0.5.2.1");
  Check(IsNewer("v0.5.2.2", "v0.5.2.1"), "0.5.2.2 > 0.5.2.1");
  Check(IsNewer("v0.6.0", "v0.5.2.9"), "0.6.0 > 0.5.2.9");
  Check(!IsNewer("v0.5.2", "v0.5.2.1"), "0.5.2 not > 0.5.2.1");
  Check(!IsNewer("v0.5.2.1", "v0.5.2.1"), "0.5.2.1 not > itself");
  Check(!IsNewer("v0.5.2.1", "v0.5.3"), "0.5.2.1 not > 0.5.3");
  Check(!IsNewer("v0.5.2.1", "v0.5.2.1+dev"), "0.5.2.1 not > its own dev build");
  Check(IsNewer("v0.5.2.1", "v0.5.2.1-playtest"), "0.5.2.1 > its playtest");

  // The PC: GitHub's latest full release.
  Check(launcher::ReadRelease(PcRelease("v0.5.2.1"), "v0.5.2").state == UpdateInfo::kAvailable, "PC: v0.5.2.1 offered to v0.5.2");
  Check(launcher::ReadRelease(PcRelease("v0.5.2.1"), "v0.5.2.1").state == UpdateInfo::kLatest, "PC: v0.5.2.1 not offered to itself");
  Check(launcher::ReadRelease(PcRelease("v0.5.2.1"), "v0.5.3").state == UpdateInfo::kLatest, "PC: v0.5.2.1 not offered to v0.5.3");

  // The phone: the release list (newest first, as GitHub gives it) with the PC's releases in it.
  const std::string list = "[" + PcRelease("v0.5.9") + "," + AndroidRelease("android-v0.5.2.1", true) + "," +
                           AndroidRelease("android-v0.5.2", true) + "," + PcRelease("v0.5.2") + "," +
                           AndroidRelease("android-v0.5.1", true) + "]";
  UpdateInfo u = launcher::ReadAndroidRelease(list, "android-v0.5.2");
  Check(u.state == UpdateInfo::kAvailable && u.tag == "android-v0.5.2.1", "phone: android-v0.5.2.1 offered to android-v0.5.2");
  Check(u.asset_name == "wwe2k14-android-v0.5.2.1.apk", "phone: the hotfix's APK picked");
  Check(launcher::ReadAndroidRelease(list, "android-v0.5.2.1").state == UpdateInfo::kLatest, "phone: nothing offered to android-v0.5.2.1");
  Check(launcher::ReadAndroidRelease(list, "android-v0.5.1").tag == "android-v0.5.2.1", "phone: android-v0.5.1 sees the hotfix as newest");
  // A later 0.5.3 listed after the hotfix still wins (the pick orders, it does not take the first).
  const std::string later = "[" + AndroidRelease("android-v0.5.2.1", true) + "," + AndroidRelease("android-v0.5.3", true) + "]";
  u = launcher::ReadAndroidRelease(later, "android-v0.5.2.1");
  Check(u.state == UpdateInfo::kAvailable && u.tag == "android-v0.5.3", "phone: android-v0.5.3 offered to android-v0.5.2.1");
  // Only PC releases newer than us: nothing for the phone.
  const std::string pc_only = "[" + PcRelease("v0.5.9") + "," + PcRelease("v0.5.2.1") + "]";
  Check(launcher::ReadAndroidRelease(pc_only, "android-v0.5.2").state == UpdateInfo::kLatest, "phone: PC tags never offered");

  std::printf("hotfix_version: %d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
