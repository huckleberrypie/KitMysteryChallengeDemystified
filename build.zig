const std = @import("std");
const version = @import("build.zig.zon").version;
const vita = @import("vita/build.zig");

/// The game, except for svg.c and ogg.c, which have other flags, and pak.c, which the extractor shares.
const game_files = [_][]const u8{ "main.c", "vfs.c", "dstex.c", "dss.c", "gfx.c", "script.c", "area.c", "phys.c", "ui.c", "xml.c", "gui.c", "screens.c", "dialog.c", "backdrop.c", "save.c", "play.c", "console.c", "sound.c", "mods.c", "mods_check.c", "zip.c", "prof.c", "achieve.c", "launcher.c" };
/// Stock Lua 5.1.5, except that lundump_wf.c takes the place of lundump.c: it reads the game's bytecode.
const lua_files = [_][]const u8{
    "lapi.c",    "lcode.c",   "ldebug.c", "ldo.c", "lfunc.c", "lgc.c",  "llex.c",    "lmem.c",     "lobject.c", "lopcodes.c", "lparser.c",
    "lstate.c",  "lstring.c", "ltable.c", "ltm.c", "lvm.c",   "lzio.c", "lauxlib.c", "lbaselib.c", "ldblib.c",  "lmathlib.c", "lstrlib.c",
    "ltablib.c", "ldump.c",
};
/// Left out of packages: notes for developers, and logos that a player has put into ui.
const not_for_players = [_][]const u8{ ".md", "THQ.png", "WF.png", "AG.png" };

/// What the Explorer and the Task Manager show for a program: name, version, and an icon, which "icons" makes from ui/NAME.png.
fn describe(b: *std.Build, program: *std.Build.Step.Compile, about: []const u8, icons: *std.Build.Step.Run) void {
    icons.addFileArg(b.path(b.fmt("ui/{s}.png", .{program.name})));
    const icon = icons.addOutputFileArg(b.fmt("{s}.ico", .{program.name}));
    const v = std.SemanticVersion.parse(version) catch unreachable;
    program.root_module.addWin32ResourceFile(.{
        .file = b.path("src/kit.rc"),
        .include_paths = &.{icon.dirname()},
        .flags = &.{
            b.fmt("/dICON_FILE=\"{s}.ico\"", .{program.name}),
            b.fmt("/dPROGRAM=\"{s}\"", .{program.name}),
            b.fmt("/dPROGRAM_FILE=\"{s}.exe\"", .{program.name}),
            b.fmt("/dABOUT=\"{s}\"", .{about}),
            b.fmt("/dVERSION=\"{s}\"", .{version}),
            b.fmt("/dVERSION_NUMBERS={d},{d},{d},0", .{ v.major, v.minor, v.patch }),
        },
    });
}

/// The folder in "package" for this target, or null if the programs would not run on the PCs of most players.
fn packageSystem(target: std.Build.ResolvedTarget) ?[]const u8 {
    const t = target.result;
    // Without -Dtarget, the programs use everything that the processor of this PC can do, and crash on a lesser one.
    if (t.cpu.arch != .x86_64 or target.query.isNativeCpu()) return null;
    if (t.isMinGW()) return "windows";
    // The default for this target. A newer glibc would shut out older systems.
    const newest: std.SemanticVersion = .{ .major = 2, .minor = 31, .patch = 0 };
    if (t.os.tag == .linux and t.isGnuLibC() and t.os.version_range.linux.glibc.order(newest) != .gt) return "linux";
    return null;
}

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    // Every step installs the program, so a plain "zig build check" must not put a slow one in the place of a fast one.
    const optimize = b.option(std.builtin.Optimize, "optimize", "debug, safe (default), fast or small") orelse .safe;
    const sdl = b.dependency("sdl", .{ .target = target, .optimize = .ReleaseFast });
    const lua = b.dependency("lua", .{});

    // pak.c takes in its list of names with #embed. Zig does not see changes there, so the flags carry a checksum of the list.
    const pak_c: std.Build.Module.CSourceFile = .{
        .file = b.path("src/pak.c"),
        .flags = &.{ "-std=gnu23", "-Wall", "-Wextra", b.fmt("-DPAK_NAMES=0x{x}", .{std.hash.Crc32.hash(@embedFile("src/pak_names.txt"))}) },
    };

    const mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    mod.addCSourceFile(pak_c);
    mod.addCSourceFiles(.{
        .root = b.path("src"),
        .files = &game_files,
        .flags = &.{ "-std=gnu23", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-unused-parameter" },
    });
    mod.addCSourceFiles(.{
        .root = lua.path("src"),
        .files = &lua_files,
        .flags = &.{ "-std=gnu99", "-w" },
    });
    mod.addCSourceFile(.{ .file = b.path("src/lundump_wf.c"), .flags = &.{ "-std=gnu99", "-w" } });
    mod.addCSourceFile(.{ .file = b.path("src/svg.c"), .flags = &.{ "-std=gnu23", "-w" } });
    mod.addCSourceFile(.{ .file = b.path("src/ogg.c"), .flags = &.{ "-std=gnu23", "-w", "-O3", "-fno-sanitize=undefined" } }); // holds libvorbis, which shifts negative numbers
    mod.addCMacro("KIT_VERSION", "\"" ++ version ++ "\"");
    mod.addIncludePath(lua.path("src"));
    mod.addIncludePath(b.path("src"));
    mod.addIncludePath(b.path("third_party"));
    mod.linkLibrary(sdl.artifact("SDL3"));

    // Not "kit": NVIDIA has a program with that name, Omniverse Kit. Its driver goes by the name of the file, takes the game for that program and
    // does not let ShadowPlay record it.
    const exe = b.addExecutable(.{ .name = "kit-mystery", .root_module = mod });
    if (target.result.os.tag == .windows) {
        exe.subsystem = .windows; // no console window beside the game; --dev opens one
    }
    b.installArtifact(exe);

    // Takes the game's files out of the ROM.
    const em = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true, .strip = true });
    em.addCSourceFiles(.{ .root = b.path("src"), .files = &.{ "extract.c", "cli.c" }, .flags = &.{ "-std=gnu23", "-Wall", "-Wextra" } });
    em.addCSourceFile(pak_c);
    const extract = b.addExecutable(.{ .name = "kit-extract", .root_module = em, .win32_manifest = b.path("src/cli.manifest") });
    b.installArtifact(extract);

    // Turns textures into PNG pictures and back.
    const xm = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true, .strip = true });
    xm.addCSourceFiles(.{ .root = b.path("src"), .files = &.{ "convert.c", "cli.c", "dstex.c" }, .flags = &.{ "-std=gnu23", "-Wall", "-Wextra" } });
    xm.addCSourceFile(.{ .file = b.path("src/png.c"), .flags = &.{ "-std=gnu23", "-w" } });
    xm.addIncludePath(b.path("third_party"));
    const convert = b.addExecutable(.{ .name = "kit-dstex", .root_module = xm, .win32_manifest = b.path("src/cli.manifest") });
    b.installArtifact(convert);

    if (target.result.os.tag == .windows) {
        const im = b.createModule(.{ .target = b.graph.host, .optimize = .fast, .link_libc = true });
        im.addCSourceFiles(.{ .root = b.path("src"), .files = &.{ "icon.c", "cli.c" }, .flags = &.{ "-std=gnu23", "-Wall", "-Wextra" } });
        im.addCSourceFile(.{ .file = b.path("src/png.c"), .flags = &.{ "-std=gnu23", "-w" } });
        im.addIncludePath(b.path("third_party"));
        // One run for all three. Virus scanners can refuse a new program that is started several times at once.
        const icons = b.addRunArtifact(b.addExecutable(.{ .name = "icon", .root_module = im }));
        describe(b, exe, "Kit Mystery Challenge: Demystified", icons);
        describe(b, extract, "Game file extractor for Kit Mystery Challenge: Demystified", icons);
        describe(b, convert, "Texture converter for Kit Mystery Challenge: Demystified", icons);
    }

    // The interface files go beside the program, where it looks for them. The originals are in ui.
    b.installDirectory(.{ .source_dir = b.path("ui"), .install_dir = .bin, .install_subdir = "ui", .exclude_extensions = &.{".md"} });
    // The sample packages have a repository of their own, which belongs beside this folder. Without it, only their tests are left out.
    // They are switched off until the player wants them. The projects they were made from are not copied.
    const mods_given = b.option([]const u8, "mods", "Folder with the sample packages (default: ../mods, if it is there)");
    const mods: std.Build.LazyPath = if (mods_given) |m| .{ .cwd_relative = m } else b.path("../mods");
    const sample_names = [_][]const u8{ "detective_kit", "meme_plaza", "lilac" };
    const projects = &.{ ".blend", ".blend1", ".svg", ".md" };
    const io = b.graph.io;
    var samples_found: usize = 0;
    if (if (mods_given) |m| std.Io.Dir.cwd().openDir(io, m, .{ .iterate = true }) else b.root.openDir(io, "../mods", .{ .iterate = true })) |dir| {
        b.dependOnDirectoryContents(mods);
        var it = dir.iterate();
        while (it.next(io) catch null) |e| {
            if (e.kind != .directory or e.name[0] == '.') continue;
            b.dependOnDirectoryContents(mods.path(b, b.dupe(e.name)));
            dir.access(io, b.fmt("{s}/mod.xml", .{e.name}), .{}) catch continue;
            b.installDirectory(.{ .source_dir = mods.path(b, b.dupe(e.name)), .install_dir = .bin, .install_subdir = b.fmt("mods/{s}", .{e.name}), .exclude_extensions = projects });
            for (sample_names) |s| samples_found += @intFromBool(std.mem.eql(u8, e.name, s));
        }
    } else |_| {
        if (mods_given) |m| b.getInstallStep().dependOn(&b.addFail(b.fmt("-Dmods: there is no folder {s}", .{m})).step);
        b.graph.poisonCache(); // look again next time
    }
    const with_samples = samples_found == sample_names.len;
    // The credits refer to both.
    b.installBinFile("LICENSE", "LICENSE");
    b.installBinFile("THIRD-PARTY-LICENSES.txt", "THIRD-PARTY-LICENSES.txt");
    const installed = b.graph.path(.install_bin, exe.out_filename);

    // With the originals of the interface files, so that changes to them can be tried with F5. That key needs --dev or --devtilde.
    const run = b.addRunFile(installed);
    run.step.dependOn(b.getInstallStep());
    run.addArgs(&.{ "--devtilde", "--ui" });
    run.addDirectoryArg(b.path("ui"));
    run.addPassthruArgs();
    b.step("run", "Build and start the game").dependOn(&run.step);

    // Packages for players. They are made from the sources and never from zig-out, where players keep files that must not be passed on: gamedata,
    // logos in ui, and packages of other people. The samples are not in them, because their own repository offers them.
    const package = b.step("package", "Pack everything but the game files for players: add -Dtarget=x86_64-windows-gnu or -Dtarget=x86_64-linux-gnu");
    if (packageSystem(target)) |system| {
        const name = b.fmt("kit-mystery-{s}-{s}-x86_64", .{ version, system });
        const files = b.addWriteFiles();
        for ([_]*std.Build.Step.Compile{ exe, extract, convert }) |program| _ = files.addCopyFile(program.getEmittedBin(), program.out_filename);
        _ = files.addCopyDirectory(b.path("ui"), "ui", .{ .exclude_extensions = &not_for_players });
        // recomplauncher.json tells RecompLauncher and others how to set up the game. It only counts if it is in the package, beside the programs.
        for ([_][]const u8{ "LICENSE", "THIRD-PARTY-LICENSES.txt", "recomplauncher.json" }) |f| _ = files.addCopyFile(b.path(f), f);
        _ = files.addCopyDirectory(b.path(b.fmt("package/{s}", .{system})), "", .{});

        const packer = b.createModule(.{ .root_source_file = b.path("package/pack.zig"), .target = b.graph.host, .optimize = .fast });
        const pack = b.addRunArtifact(b.addExecutable(.{ .name = "pack", .root_module = packer }));
        const file_name = b.fmt("{s}{s}", .{ name, if (target.result.os.tag == .windows) ".zip" else ".tar.gz" });
        const archive = pack.addOutputFileArg(file_name);
        pack.addDirectoryArg(files.getDirectory());
        pack.addArg(name);
        package.dependOn(&b.addInstallFile(archive, file_name).step);
    } else package.dependOn(&b.addFail("Packages are for 64-bit Windows and Linux. Use: zig build package -Dtarget=x86_64-windows-gnu (or -Dtarget=x86_64-linux-gnu)").step);

    vita.addStep(b, .{ .version = version, .game = &game_files, .lua = lua.path("src"), .lua_files = &lua_files, .not_for_players = &not_for_players });

    // The player controller against a trace of the original ARM code.
    const tm = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    tm.addCSourceFiles(.{ .files = &.{ "tests/tank_test.c", "src/phys.c" }, .flags = &.{"-std=gnu23"} });
    tm.addIncludePath(lua.path("src"));
    const tank = b.addRunArtifact(b.addExecutable(.{ .name = "tank_test", .root_module = tm }));
    tank.addFileArg(b.path("tests/tank_original.txt"));
    // Textures in every format, written and read back.
    const dm = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    dm.addCSourceFiles(.{ .files = &.{ "tests/dstex_test.c", "src/dstex.c" }, .flags = &.{"-std=gnu23"} });
    const dstex = b.addRunArtifact(b.addExecutable(.{ .name = "dstex_test", .root_module = dm }));
    // Both kinds of packed files, whole and damaged.
    const um = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    um.addCSourceFiles(.{ .files = &.{ "tests/unpack_test.c", "src/zip.c" }, .flags = &.{"-std=gnu23"} });
    um.addCSourceFile(pak_c);
    um.linkLibrary(sdl.artifact("SDL3"));
    const unpack = b.addRunArtifact(b.addExecutable(.{ .name = "unpack_test", .root_module = um }));
    const test_step = b.step("test", "Compare the player controller with the original, write and read textures, unpack whole and damaged files");
    test_step.dependOn(&tank.step);
    test_step.dependOn(&dstex.step);
    test_step.dependOn(&unpack.step);

    const check = b.addRunFile(installed);
    check.step.dependOn(b.getInstallStep());
    check.addArg("--check");
    check.setEnvironmentVariable("WF_HEADLESS", "1"); // errors go to the console, not into a window
    const check_step = b.step("check", if (with_samples) "Load every model, texture, script and interface file, and check the sample packages" else "Load every model, texture, script and interface file");
    check_step.dependOn(&check.step);
    if (with_samples) {
        const samples = b.addRunFile(installed);
        samples.step.dependOn(&check.step); // one after the other, so that their lines do not mix
        samples.addArgs(&.{ "--check", "--mod" });
        samples.addDirectoryArg(mods.path(b, "detective_kit"));
        samples.addArg("--mod");
        samples.addDirectoryArg(mods.path(b, "meme_plaza"));
        samples.addArg("--mod");
        samples.addDirectoryArg(mods.path(b, "lilac"));
        samples.setEnvironmentVariable("WF_HEADLESS", "1");
        check_step.dependOn(&samples.step);
    }

    // The automated player, see tests/play/README.md. The runs go side by side; what they print is shown if one fails.
    const play = b.step("play", if (with_samples) "Play mysteries 2 to 6 and the sample mystery with the automated player, and use the things that need the closer look" else "Play mysteries 2 to 6 with the automated player, and use the things that need the closer look");
    const plays = [_]struct { []const u8, []const u8 }{
        .{ "mystery2", "clicks" },               .{ "mystery3", "clicks" },              .{ "mystery4", "clicks" },
        .{ "mystery5", "clicks" },               .{ "mystery6", "clicks" },              .{ "mystery2-wrong-people", "clicks" },
        .{ "mystery3-other-way", "clicks" },     .{ "mystery4-wrong-people", "clicks" }, .{ "mystery5-wrong-tent", "clicks" },
        .{ "mystery6-wrong-answers", "clicks" }, .{ "mystery2", "classic" },             .{ "mystery3", "classic" },
        .{ "mystery4", "classic" },              .{ "mystery5", "classic" },             .{ "mystery6", "classic" },
        .{ "closer-look", "clicks" },            .{ "closer-look", "classic" },          .{ "closer-look", "buttons" },
        .{ "mystery2-orange-dress", "clicks" },  .{ "achievements", "clicks" },          .{ "map", "clicks" },
        .{ "lilac", "clicks" },                  .{ "lilac", "classic" },                .{ "lilac-wrong-proof", "clicks" },
    };
    for (plays) |p| {
        const lilac = std.mem.startsWith(u8, p[0], "lilac");
        if (lilac and !with_samples) continue;
        const one = b.addRunFile(installed);
        one.step.dependOn(b.getInstallStep());
        one.addArgs(&.{ "--hidden", "--fast", "--quiet", "--controls", p[1] });
        if (lilac) {
            one.addArg("--mod");
            one.addDirectoryArg(mods.path(b, "lilac"));
        }
        one.addArg("--play");
        one.addFileArg(b.path(b.fmt("tests/play/{s}.txt", .{p[0]})));
        one.setEnvironmentVariable("WF_HEADLESS", "1");
        one.setName(b.fmt("{s}, {s} controls", .{ p[0], p[1] }));
        one.expectExitCode(0);
        one.has_side_effects = true;
        play.dependOn(&one.step);
    }
    if (!with_samples) return;
    // Two sample packages together: everything in the plaza that Kit can tap or step on.
    const plaza = b.addRunFile(installed);
    plaza.step.dependOn(b.getInstallStep());
    plaza.addArgs(&.{ "--hidden", "--fast", "--quiet", "--mod" });
    plaza.addDirectoryArg(mods.path(b, "detective_kit"));
    plaza.addArg("--mod");
    plaza.addDirectoryArg(mods.path(b, "meme_plaza"));
    plaza.addArgs(&.{ "--area", "Meme_Plaza", "--auto", "wait:20 tour" });
    plaza.setEnvironmentVariable("WF_HEADLESS", "1");
    plaza.setName("sample packages");
    plaza.expectExitCode(0);
    plaza.has_side_effects = true;
    play.dependOn(&plaza.step);
}
