"target": {
    "name": "CrystalFontConv";
    "platform": "linux_amd64";
    "bin_dir": "out/linux_amd64_bin";
};
"build_mode": "debug";
"toolchain": {
    "cc": "gcc";
    "exe_suffix": "";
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
        "-Wextra"
    ];
    "release": [
        "-std=c11",
        "-O2",
        "-DNDEBUG",
        "-DCC_RELEASE",
        "-Wall",
        "-Wextra",
        "-Werror"
    ];
};
"link": {
    "debug": [
        "-Ldepends/freetype-2.14.1/lib/debug/linux/x64",
        "-lfreetyped",
        "-Ldepends/CrystalStd-v1.1.1/linux_amd64_bin",
        "-Wl,--whole-archive",
        "-lCrystalStd",
        "-Wl,--no-whole-archive",
        "-lpthread",
        "-ldl",
        "-lm"
    ];
    "release": [
        "-Ldepends/freetype-2.14.1/lib/release/linux/x64",
        "-lfreetype",
        "-Ldepends/CrystalStd-v1.1.1/linux_amd64_bin",
        "-Wl,--whole-archive",
        "-lCrystalStd",
        "-Wl,--no-whole-archive",
        "-lpthread",
        "-ldl",
        "-lm"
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
