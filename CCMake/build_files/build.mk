func main() -> void {
    string mode = @{build_mode};
    string platform = @{target.platform};
    string bin_dir = @{target.bin_dir};
    string object_dir = "out/obj/" + platform + "_debug";
    string cc = @{toolchain.cc};
    string exe_suffix = @{toolchain.exe_suffix};
    list<string> cflags = @{compile.debug};
    list<string> ldflags = @{link.debug};
    list<string> include_flags = @{include.flags};
    list<string> common_sources = @{sources.common};
    list<string> application_sources = @{sources.application};
    list<string> test_sources = @{sources.tests};
    list<string> common_objects = {};
    list<string> application_objects = {};
    list<string> test_objects = {};

    if (mode == "release") {
        object_dir = "out/obj/" + platform + "_release";
        cflags = @{compile.release};
        ldflags = @{link.release};
    }
    mkdir("out");
    mkdir("out/obj");
    mkdir(object_dir);
    mkdir(bin_dir);

    for (string source in common_sources) {
        string object_name = patsubst("%.c", "%.o", basename(source));
        string object_path = object_dir + "/" + object_name;

        command(cc, cflags + include_flags + {"-c", source, "-o", object_path});
        common_objects += object_path;
    }
    for (string source in application_sources) {
        string object_name = patsubst("%.c", "%.o", basename(source));
        string object_path = object_dir + "/" + object_name;

        command(cc, cflags + include_flags + {"-c", source, "-o", object_path});
        application_objects += object_path;
    }
    for (string source in test_sources) {
        string object_name = patsubst("%.c", "%.o", basename(source));
        string object_path = object_dir + "/" + object_name;

        command(cc, cflags + include_flags + {"-c", source, "-o", object_path});
        test_objects += object_path;
    }

    string application_output = bin_dir + "/CrystalFontConv" + exe_suffix;
    string test_output = bin_dir + "/CrystalFontConvTests" + exe_suffix;

    command(cc, common_objects + application_objects + ldflags + {"-o", application_output});
    command(cc, common_objects + test_objects + ldflags + {"-o", test_output});
}
