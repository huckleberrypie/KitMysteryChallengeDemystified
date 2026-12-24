//! Packs a folder into a .tar.gz for Linux. "zig build package" runs it:
//!
//!     tar OUT.tar.gz FOLDER NAME
//!
//! NAME is the folder that appears when somebody unpacks the file.
//! Windows does not know which files may be run, so this goes by their first bytes instead.

const std = @import("std");
const flate = std.compress.flate;

const Entry = struct {
    path: []const u8, // with /, relative to FOLDER
    is_folder: bool,

    fn before(_: void, a: Entry, b: Entry) bool {
        return std.mem.lessThan(u8, a.path, b.path);
    }
};

pub fn main(init: std.process.Init) !void {
    const io = init.io;
    const arena = init.arena.allocator();
    const args = try init.minimal.args.toSlice(arena);
    if (args.len != 4) return error.ThreeArgumentsNeeded;
    const out_path, const folder_path, const name = .{ args[1], args[2], args[3] };

    var folder = try std.Io.Dir.cwd().openDir(io, folder_path, .{ .iterate = true });
    defer folder.close(io);
    const entries = try list(io, arena, folder);

    const out = try std.Io.Dir.cwd().createFile(io, out_path, .{});
    defer out.close(io);
    var out_buffer: [64 * 1024]u8 = undefined;
    var out_writer = out.writer(io, &out_buffer);

    const gzip = try arena.create(flate.Compress);
    gzip.* = try .init(&out_writer.interface, try arena.alloc(u8, flate.max_window_len), .gzip, .best);

    const now: u64 = @intCast(std.Io.Clock.real.now(io).toSeconds());
    var tar: std.tar.Writer = .{ .underlying_writer = &gzip.writer };
    try tar.writeDir(name, .{ .mode = 0o755, .mtime = now });
    tar.prefix = name;
    for (entries) |e| {
        if (e.is_folder) {
            try tar.writeDir(e.path, .{ .mode = 0o755, .mtime = now });
            continue;
        }
        const data = try folder.readFileAlloc(io, e.path, arena, .unlimited);
        const is_program = std.mem.startsWith(u8, data, "\x7fELF");
        try tar.writeFileBytes(e.path, data, .{ .mode = if (is_program) 0o755 else 0o644, .mtime = now });
    }
    try tar.finishPedantically();
    try gzip.finish();
    try out_writer.interface.flush();
}

/// Everything in the folder, sorted, so that a folder comes before its files and the order is the same on every system.
fn list(io: std.Io, arena: std.mem.Allocator, folder: std.Io.Dir) ![]Entry {
    var entries: std.ArrayList(Entry) = .empty;
    var walker = try folder.walk(arena);
    defer walker.deinit();
    while (try walker.next(io)) |e| {
        const path = try arena.dupe(u8, e.path);
        std.mem.replaceScalar(u8, path, '\\', '/');
        try entries.append(arena, .{ .path = path, .is_folder = e.kind == .directory });
    }
    std.mem.sort(Entry, entries.items, {}, Entry.before);
    return entries.items;
}
