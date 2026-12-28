//! The game for the PS Vita: "zig build vita" makes zig-out/kit-mystery-VERSION-vita.vpk. Zig compiles and links it. The C library, SDL, vitaGL and the
//! programs that pack it come from VitaSDK. The sources of the game are the same as for a PC. What is different is in this folder, see src/vita.h and README.md.

const std = @import("std");
const LazyPath = std.Build.LazyPath;

/// Calls that go to __wrap_NAME in src/ instead of SDL or the system.
const wrapped = [_][]const u8{
    "SDL_CreateWindow",        "SDL_GL_SetAttribute", "SDL_GL_CreateContext", "SDL_GL_GetProcAddress", "SDL_GL_SetSwapInterval", "SDL_GL_SwapWindow",
    "SDL_ShowSimpleMessageBox", // window.c
    "SDL_PollEvent",           "SDL_GetGamepadAxis",  "SDL_GetGamepadType", // input.c
    "sceGxmEndScene", // measure.c; this one is called by vitaGL
};
const own_files = [_][]const u8{ "start.c", "window.c", "gl.c", "compile.c", "input.c", "measure.c", "trophy.c" };
const libraries = [_][]const u8{
    // From "vdpm sdl3 vitaGL", with what they need
    "SDL3",             "vitaGL",            "vitashark",         "SceShaccCgExt",         "taihen_stub",        "mathneon",
    // The system
    "SceShaccCg_stub",  "SceGxm_stub",       "SceDisplay_stub",   "SceCtrl_stub",          "SceTouch_stub",      "SceHid_stub",
    "SceAppMgr_stub",   "SceAppUtil_stub",   "SceAudio_stub",     "SceAudioIn_stub",       "SceSysmodule_stub",  "SceIofilemgr_stub",
    "SceMotion_stub",   "ScePower_stub",     "SceProcessmgr_stub", "SceCommonDialog_stub", "SceKernelDmacMgr_stub", "SceCamera_stub",
    "SceIme_stub",      "SceRtc_stub",       "SceSysmem_stub",    "SceKernelThreadMgr_stub", "SceKernelModulemgr_stub", "SceLibKernel_stub",
    "SceNet_stub",      "SceNetCtl_stub",    "SceNpTrophy_stub",
    // C
    "stdc++",           "m",                 "c",                 "pthread",               "gcc",
};
/// The processor of the Vita, and the rules by which the libraries of VitaSDK were compiled: float values in float registers, enums as small as possible.
/// It can read numbers from any address, and there is a C library. Without a system in the target's name, the compiler counts on neither and calls memcpy() for
/// four bytes and sqrtf() for a square root.
const processor = [_][]const u8{ "-target", "thumb-freestanding-eabihf", "-mcpu=cortex_a9", "-munaligned-access", "-fhosted", "-fno-math-errno", "-fshort-enums", "-D__vita__", "-D__VITA__" };

pub const Options = struct {
    version: []const u8,
    /// The files in src/ and those of Lua, as in ../build.zig
    game: []const []const u8,
    lua: LazyPath,
    lua_files: []const []const u8,
    not_for_players: []const []const u8,
};

const Sdk = struct {
    b: *std.Build,
    folder: []const u8,

    fn tool(sdk: Sdk, name: []const u8) *std.Build.Step.Run {
        const run = sdk.b.addSystemCommand(&.{sdk.b.fmt("{s}/bin/{s}{s}", .{ sdk.folder, name, sdk.b.graph.host.result.exeFileExt() })});
        run.setName(name);
        return run;
    }
    fn zig(sdk: Sdk, command: []const u8, name: []const u8) *std.Build.Step.Run {
        const run = sdk.b.addSystemCommand(&.{ sdk.b.graph.zig_exe, command });
        run.setName(name);
        return run;
    }
    fn compile(sdk: Sdk, file: LazyPath, name: []const u8, include: []const LazyPath, flags: []const []const u8) LazyPath {
        const cc = sdk.zig("cc", sdk.b.fmt("compile {s} for the Vita", .{name}));
        cc.addArgs(&processor);
        cc.addArgs(&.{ "-c", "-O2", "-ffunction-sections", "-fdata-sections", "-fno-sanitize=all", "-fno-stack-protector" });
        cc.addArgs(flags);
        for (include) |i| cc.addPrefixedDirectoryArg("-I", i);
        cc.addArgs(&.{ "-isystem", sdk.b.fmt("{s}/arm-vita-eabi/include", .{sdk.folder}) });
        cc.addFileArg(file);
        cc.addArgs(&.{ "-MMD", "-MF" });
        _ = cc.addDepFileOutputArg(sdk.b.fmt("{s}.d", .{name}));
        cc.addArg("-o");
        return cc.addOutputFileArg(sdk.b.fmt("{s}.o", .{name}));
    }
    /// The folder of GCC inside VitaSDK. Its last part is a version.
    fn gcc(sdk: Sdk) ?[]const u8 {
        const b = sdk.b;
        const io = b.graph.io;
        const parent = b.fmt("{s}/lib/gcc/arm-vita-eabi", .{sdk.folder});
        var dir = std.Io.Dir.cwd().openDir(io, parent, .{ .iterate = true }) catch return null;
        defer dir.close(io);
        var it = dir.iterate();
        while (it.next(io) catch null) |e| if (e.kind == .directory) return b.fmt("{s}/{s}", .{ parent, e.name });
        return null;
    }
};

pub fn addStep(b: *std.Build, o: Options) void {
    const step = b.step("vita", "Pack the game for the PS Vita. Needs VitaSDK with the packages sdl3 and vitaGL, see vita/README.md");
    const folder = b.option([]const u8, "vitasdk", "Folder of VitaSDK (default: the variable VITASDK)") orelse b.graph.environ_map.get("VITASDK") orelse {
        step.dependOn(&b.addFail("Where is VitaSDK? Use: zig build vita -Dvitasdk=FOLDER, or set the variable VITASDK").step);
        return;
    };
    const sdk: Sdk = .{ .b = b, .folder = folder };
    const gcc = sdk.gcc() orelse {
        step.dependOn(&b.addFail(b.fmt("{s} is not the folder of VitaSDK: there is no lib/gcc/arm-vita-eabi in it", .{folder})).step);
        return;
    };
    const lib = b.fmt("{s}/arm-vita-eabi/lib", .{folder});

    const src = b.path("src");
    const here = b.path("vita/src");
    const third_party = b.path("third_party");
    const warnings = [_][]const u8{ "-std=gnu23", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-unused-parameter" };
    const shared = [_][]const u8{ "-std=gnu23", "-w" }; // the build for the PC reports their warnings
    const names = b.fmt("-DPAK_NAMES=0x{x}", .{std.hash.Crc32.hash(@embedFile("../src/pak_names.txt"))});

    var objects: std.ArrayList(LazyPath) = .empty;
    const all = b.allocator;
    for (o.game) |f| {
        // vita/src/start.c has the main() of the program and calls this one.
        const main_flags = [_][]const u8{ "-DSDL_MAIN_HANDLED", "-Dmain=game_main" };
        const flags = std.mem.concat(all, []const u8, &.{ &shared, if (std.mem.eql(u8, f, "main.c")) &main_flags else &.{} }) catch @panic("OOM");
        objects.append(all, sdk.compile(src.path(b, f), f, &.{ o.lua, src, third_party }, flags)) catch @panic("OOM");
    }
    objects.append(all, sdk.compile(src.path(b, "pak.c"), "pak.c", &.{src}, &.{ "-std=gnu23", "-w", names })) catch @panic("OOM");
    objects.append(all, sdk.compile(src.path(b, "svg.c"), "svg.c", &.{ src, third_party }, &.{ "-std=gnu23", "-w" })) catch @panic("OOM");
    objects.append(all, sdk.compile(src.path(b, "ogg.c"), "ogg.c", &.{ src, third_party }, &.{ "-std=gnu23", "-w", "-O3" })) catch @panic("OOM");
    objects.append(all, sdk.compile(src.path(b, "lundump_wf.c"), "lundump_wf.c", &.{ o.lua, src }, &.{ "-std=gnu99", "-w" })) catch @panic("OOM");
    for (o.lua_files) |f| objects.append(all, sdk.compile(o.lua.path(b, f), f, &.{o.lua}, &.{ "-std=gnu99", "-w" })) catch @panic("OOM");
    for (own_files) |f| {
        const fast = [_][]const u8{ "-O3", "-ffast-math" }; // gl.c works out the light of every corner
        const flags = std.mem.concat(all, []const u8, &.{ &warnings, if (std.mem.eql(u8, f, "gl.c")) &fast else &.{} }) catch @panic("OOM");
        objects.append(all, sdk.compile(here.path(b, f), f, &.{ o.lua, src, here }, flags)) catch @panic("OOM");
    }

    // The Vita loads two parts, one with the code and one with the data, and moves them: vita-elf-create needs to know every address (--emit-relocs).
    // Those in the veneers, which lld adds by itself, are not in that list, so they must not depend on the place (--pic-veneer).
    const link = sdk.zig("ld.lld", "link the game for the Vita");
    link.addArgs(&.{ "--emit-relocs", "--strip-debug", "--gc-sections", "--image-base=0x81000000", "-z", "max-page-size=0x10000", "-z", "norelro", "--no-rosegment", "--target2=rel", "--pic-veneer", "-e", "_start" });
    for (wrapped) |w| link.addArg(b.fmt("--wrap={s}", .{w}));
    link.addArgs(&.{ b.fmt("-L{s}", .{lib}), b.fmt("-L{s}", .{gcc}), b.fmt("{s}/crt0.o", .{lib}), b.fmt("{s}/crti.o", .{gcc}), b.fmt("{s}/crtbegin.o", .{gcc}) });
    for (objects.items) |i| link.addFileArg(i);
    link.addArg("--start-group");
    for (libraries) |l| link.addArg(b.fmt("-l{s}", .{l}));
    link.addArgs(&.{ "--end-group", b.fmt("{s}/crtend.o", .{gcc}), b.fmt("{s}/crtn.o", .{gcc}), "-o" });
    const elf = link.addOutputFileArg("kit-mystery.elf");

    const create = sdk.tool("vita-elf-create");
    create.addFileArg(elf);
    const velf = create.addOutputFileArg("kit-mystery.velf");
    const fself = sdk.tool("vita-make-fself");
    fself.addArg("-c");
    fself.addFileArg(velf);
    const eboot = fself.addOutputFileArg("eboot.bin");

    const v = std.SemanticVersion.parse(o.version) catch unreachable;
    const sfo = sdk.tool("vita-mksfoex");
    sfo.addArgs(&.{ "-s", "TITLE_ID=KMCD00001", "-s", b.fmt("APP_VER={d:0>2}.{d}{d}", .{ v.major, v.minor, v.patch }), "-s", "STITLE=Kit Mystery Challenge", "Kit Mystery Challenge: Demystified" });
    const param = sfo.addOutputFileArg("param.sfo");

    const files = b.addWriteFiles();
    const ui = files.addCopyDirectory(b.path("ui"), "ui", .{ .exclude_extensions = o.not_for_players });
    const system = files.addCopyDirectory(b.path("vita/sce_sys"), "sce_sys", .{});

    // The list of the trophies comes from the achievements of the game.
    const tm = b.createModule(.{ .target = b.graph.host, .optimize = .fast, .link_libc = true });
    tm.addCSourceFiles(.{ .files = &.{ "vita/tools/trophies.c", "src/cli.c", "src/xml.c" }, .flags = &.{ "-std=gnu23", "-Wall", "-Wextra" } });
    tm.addCSourceFiles(.{ .files = &.{ "src/svg.c", "src/png.c" }, .flags = &shared });
    tm.addIncludePath(src);
    tm.addIncludePath(third_party);
    const trophies = b.addRunArtifact(b.addExecutable(.{ .name = "trophies", .root_module = tm }));
    trophies.addDirectoryArg(ui);
    trophies.addDirectoryArg(files.addCopyDirectory(b.path("vita/trophy"), "trophy", .{}));
    const trp = trophies.addOutputFileArg("TROPHY.TRP");

    const pack = sdk.tool("vita-pack-vpk");
    pack.addPrefixedFileArg("--sfo=", param);
    pack.addPrefixedFileArg("--eboot=", eboot);
    for ([_]struct { LazyPath, []const u8 }{ .{ ui, "ui" }, .{ system, "sce_sys" } }) |d| {
        pack.addArg("--add");
        pack.addDecoratedDirectoryArg("", d[0], b.fmt("={s}", .{d[1]}));
    }
    for ([_]struct { LazyPath, []const u8 }{
        .{ trp, "sce_sys/trophy/KMCD00001_00/TROPHY.TRP" },
        .{ b.path("LICENSE"), "LICENSE" },
        .{ b.path("THIRD-PARTY-LICENSES.txt"), "THIRD-PARTY-LICENSES.txt" },
        .{ b.path("vita/THIRD-PARTY-LICENSES-vita.txt"), "THIRD-PARTY-LICENSES-vita.txt" },
    }) |f| {
        pack.addArg("--add");
        pack.addFileArg2(f[0], .{ .suffix = b.fmt("={s}", .{f[1]}) });
    }
    const vpk = b.fmt("kit-mystery-{s}-vita.vpk", .{o.version});
    step.dependOn(&b.addInstallFile(pack.addOutputFileArg(vpk), vpk).step);
}
