
import glob
import os
import subprocess
import concurrent.futures

sourcedir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

chromium_dir = os.path.join(sourcedir, "chromium")

libcxx_dir = os.path.join(chromium_dir, "third_party/libc++/src/src")
libcxxabi_dir = os.path.join(chromium_dir, "third_party/libc++abi/src/src")
clang_cxx = os.path.join(chromium_dir, "third_party/llvm-build/Release+Asserts/bin/clang++")
llvm_ar = os.path.join(chromium_dir, "third_party/llvm-build/Release+Asserts/bin/llvm-ar")

excluded_source_files = [
        "cxa_noexception.cpp",
        "stdlib_new_delete.cpp",
    ]

def source_filter(filepath):
    return os.path.basename(filepath) not in excluded_source_files

def compile_source(src, obj_dir):
    obj_name = os.path.splitext(os.path.basename(src))[0]+".o"
    cmd = [
        clang_cxx,
        "-c",
        "-std=c++26", "-fPIC", "-fexceptions", "-frtti", "-nostdinc++",
        "-D_LIBCPP_BUILDING_LIBRARY",
        "-DLIBCXX_BUILDING_LIBCXXABI",
        "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG",
        "-D_LIBCXXABI_USE_FUTEX",
        "-DLIBCXXABI_SILENT_TERMINATE",
        "-Wno-pragma-clang-attribute", "-Wno-ignored-attributes",
        "-isystem", os.path.join(chromium_dir, "buildtools/third_party/libc++"),
        "-isystem", os.path.join(chromium_dir, "third_party/libc++/src/include"),
        "-isystem", os.path.join(chromium_dir, "third_party/libc++abi/src/include"),
        f"-I{libcxx_dir}",
        f'-I{os.path.join(chromium_dir, "third_party/llvm-libc/src")}',
        src, "-o", os.path.join(obj_dir, obj_name),
      ]

    subprocess.check_call(cmd, text=True)

    assert os.access(os.path.join(obj_dir, obj_name), os.F_OK), f"Could not find expected object file {obj_name}"

def link(target, source_dir):
    cmd = [
        llvm_ar,
        "-rcs",
        target,
    ] + glob.glob(
        os.path.join(source_dir, "*.o"),
    )

    subprocess.check_call(cmd, text=True)

    assert os.access(target, os.F_OK), f"Could not find expected lib file {target}"

def build_cxx_libs(gn_workdir, ):

    libcxx_out_dir = os.path.join(gn_workdir, "libcxx")
    libcxx_a = os.path.join(libcxx_out_dir, "libcxx.a")
    libcxx_obj_dir = os.path.join(libcxx_out_dir, "obj")

    os.makedirs(libcxx_obj_dir, exist_ok=True)

    sources = []
    sources.extend(glob.glob(os.path.join(libcxx_dir, "*.cpp" )))
    sources.extend(glob.glob(os.path.join(libcxx_dir, "filesystem", "*.cpp" )))
    sources.extend(glob.glob(os.path.join(libcxx_dir, "ryu", "*.cpp" )))
    sources.extend(glob.glob(os.path.join(libcxxabi_dir, "*.cpp" )))

    sources = list(filter(source_filter, sources))
    assert sources, "No source files found"

    with concurrent.futures.ThreadPoolExecutor() as executor:
        commands = [executor.submit(compile_source, src, libcxx_obj_dir) for src in sources]
        concurrent.futures.wait(commands, return_when=concurrent.futures.FIRST_EXCEPTION)

    link(libcxx_a, libcxx_obj_dir)

    print("Completed building libcxx")

    return [
        dict(
            CXX = clang_cxx,
            CXXFLAGS = "-nostdinc++" +
                      " -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG" +
                      " -isystem" + os.path.join(chromium_dir, "buildtools/third_party/libc++") +
                      " -isystem" + os.path.join(chromium_dir, "third_party/libc++/src/include") +
                      " -isystem" + os.path.join(chromium_dir, "third_party/libc++abi/src/include"),
            LDFLAGS= "-nostdlib++",
            AR= llvm_ar,
        ),
        [ "--no-static-libstdc++",
          "--link-lib", libcxx_a
        ]
    ]
