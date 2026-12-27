
import os
import subprocess
import sys
import vivdeps

from git_urls import BASE_URL, CHROMIUM_URL

SRC = os.path.dirname(os.path.dirname(__file__))

cipd_pick_list = [
  "tools/clang/dsymutil",
  "third_party/esbuild", # in third_party/devtools-frontend/src/
  "third_party/rollup_libs", # in third_party/devtools-frontend/src/
  "buildtools/reclient",
  "third_party/lzma_sdk/bin/host_platform",
  "third_party/lzma_sdk/bin/win64",
  "ui/gl/resources/angle-metal",
  "build/linux/debian_bullseye_amd64-sysroot",
  "build/linux/debian_bullseye_arm64-sysroot",
  "third_party/test_fonts",
  "third_party/subresource-filter-ruleset/data",
  "third_party/node/node_modules",
  "third_party/rust-toolchain",
  "third_party/llvm-build/Release+Asserts",
  "buildtools/win-format",
  "buildtools/mac-format",
  "buildtools/mac_arm64-format",
  "buildtools/linux64-format",
  "third_party/llvm-libclang",
  "third_party/test_fonts/test_fonts",
  "third_party/siso/cipd",
  "third_party/gperf/cipd",
  "buildtools/third_party/mold/cipd",
  "third_party/chromium-bidi/node_modules",
  # Dawn module
  "tools/golang/linux-amd64",
  "tools/golang/linux-arm64",
  "tools/golang/mac-amd64",
  "tools/golang/mac-arm64",
  "tools/golang/windows-amd64",
  "tools/golang/windows-arm64",
  # truetype
  "third_party/typescript/linux-amd64/src",
  "third_party/typescript/mac-amd64/src",
  "third_party/typescript/mac-arm64/src",
  "third_party/typescript/windows-amd64/src",
  ]

exclude_cipd = [
  "buildtools/linux64",
  "buildtools/mac",
  "buildtools/win",
  "tools/skia_goldctl/linux",
  "tools/skia_goldctl/win",
  "tools/skia_goldctl/mac",
  "tools/luci-go",
  "tools/resultdb",
  ]

excluded_modules = [
  "agents/shared",
  "third_party/cros-components/src",
  "third_party/cardboard/src",
  "third_party/libFuzzer/src",
  "third_party/chromium-variations",
  "third_party/speedometer/v3.0",
  "third_party/google-truth/src",
  "testing/libfuzzer/fuzzers/wasm_corpus",
  "third_party/crabbyavif/src",
  "third_party/instrumented_libs",
  "third_party/domato/src",
  "tools/page_cycler/acid3",
  "third_party/webdriver/pylib",
  "third_party/libva-fake-driver/src",
  "third_party/search_engines_data/resources",
  "third_party/speedometer/main",
  "third_party/speedometer/v2.0",
  "third_party/speedometer/v2.1",
  "third_party/speedometer/v3.0",
  "third_party/webpagereplay",
  "chrome/test/data/perf/frame_rate/content",
  "chromiumos/platform/minigbm",
  "third_party/pyelftools",
  "third_party/crossbench",
  "third_party/crossbench-web-tests",
  "third_party/oak/src",
  "third_party/nlohmann_json/src",
  "third_party/libei/src",
  "third_party/litert/src",
  "third_party/node/linux",
  "third_party/node/mac",
  "third_party/node/mac_arm64",
  "third_party/node/win",
  "third_party/aria-practices/src",
  "third_party/fadec/src",
  "third_party/disarm/src",
  "third_party/ds_store/src",
  "third_party/mac_alias/src",
]

include_recursive_deps = [
  "third_party/devtools-frontend/src",
  "third_party/dawn",
  ]

def main():
  variables = vivdeps.get_chromium_variables()
  if variables.get("checkout_android", False):
    variables["checkout_android_native_support"] = True

  # Temp override of Siso version, as v138 version does not work
  # variables["siso_version"] = "git_revision:acfc39d4c923834851300e8676daf8fc47e53a2d"

  deps = vivdeps.ChromiumDeps(variables=variables)

  deps.Load(recurse=True, recurse_deps=include_recursive_deps)

  existing_submodules = []
  only_cipd = True
  pick_list = cipd_pick_list

  if variables.get("checkout_android", False) or variables.get("checkout_ios", False):
    only_cipd = False
    pick_list = None

    result = subprocess.run(["git", "submodule", "status", "--recursive"],
                            capture_output=True,
                            check=True,
                            text=True,
                            cwd=os.path.join(SRC, "chromium"))

    existing_submodules = [x.split()[1] for x in result.stdout.splitlines()]

  deps.UpdateModules(pick_list, existing_submodules + excluded_modules, only_cipd, exclude_cipd)

if __name__ == '__main__':
  sys.exit(main())