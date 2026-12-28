"target": {
    "name": "CrystalFontConv";
    "platform": "windows_amd64";
    "bin_dir": "out/windows_amd64_bin";
};
"build_mode": "debug";
"toolchain": {
    "cc": "gcc";
    "exe_suffix": ".exe";
};
"include": {
    "flags": [
        "-Isrc",
        "-Idepends/CrystalStd-v1.1.1/include",
        "-Idepends/freetype-2.14.1/include"
    ];
};
"compile": {
    "debug": [
        "-std=c11",
        "-O0",
        "-g3",
        "-Wall",
        "-Wextra",
        "-fexec-charset=GBK"
    ];
    "release": [
        "-std=c11",
        "-O2",
        "-DNDEBUG",
        "-DCC_RELEASE",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-fexec-charset=GBK"
    ];
};
"link": {
    "debug": [
        "-Ldepends/freetype-2.14.1/lib/debug/windows/x64",
        "-lfreetyped",
        "-Ldepends/CrystalStd-v1.1.1/windows_amd64_bin",
        "-Wl,--whole-archive",
        "-lCrystalStd",
        "-Wl,--no-whole-archive",
        "-lws2_32",
        "-liphlpapi"
    ];
    "release": [
        "-Ldepends/freetype-2.14.1/lib/release/windows/x64",
        "-lfreetype",
        "-Ldepends/CrystalStd-v1.1.1/windows_amd64_bin",
        "-Wl,--whole-archive",
        "-lCrystalStd",
        "-Wl,--no-whole-archive",
        "-lws2_32",
        "-liphlpapi"
    ];
};
"sources": {
    "common": [
        "src/charset.c",
        "src/ft_extract.c",
        "src/cft_io.c"
    ];
    "application": [
        "src/main.c"
    ];
    "tests": [
        "tests/test_cft_conv.c"
    ];
};
