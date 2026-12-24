//! Packs a folder for players. "zig build package" runs it:
//!
//!     pack OUT.zip FOLDER NAME
//!     pack OUT.tar.gz FOLDER NAME
//!
//! NAME is the folder that appears when somebody unpacks the file.

const std = @import("std");
const flate = std.compress.flate;
const zip = std.zip;
const Writer = std.Io.Writer;

const Entry = struct {
    path: []const u8, // with /, relative to FOLDER
    data: ?[]const u8, // nothing for a folder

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

    const entries = try read(io, arena, folder_path);
    const out = try std.Io.Dir.cwd().createFile(io, out_path, .{});
    defer out.close(io);
    var out_buffer: [64 * 1024]u8 = undefined;
    var out_writer = out.writer(io, &out_buffer);
    const now: u64 = @intCast(std.Io.Clock.real.now(io).toSeconds());
    if (std.mem.endsWith(u8, out_path, ".zip")) {
        try writeZip(arena, &out_writer.interface, name, entries, now);
    } else {
        try writeTar(arena, &out_writer.interface, name, entries, now);
    }
    try out_writer.interface.flush();
}

/// Everything in the folder, sorted, so that a folder comes before its files and the order is the same on every system.
fn read(io: std.Io, arena: std.mem.Allocator, folder_path: []const u8) ![]Entry {
    var folder = try std.Io.Dir.cwd().openDir(io, folder_path, .{ .iterate = true });
    defer folder.close(io);
    var entries: std.ArrayList(Entry) = .empty;
    var walker = try folder.walk(arena);
    defer walker.deinit();
    while (try walker.next(io)) |e| {
        const path = try arena.dupe(u8, e.path);
        std.mem.replaceScalar(u8, path, '\\', '/');
        const data = if (e.kind == .directory) null else try folder.readFileAlloc(io, e.path, arena, .unlimited);
        try entries.append(arena, .{ .path = path, .data = data });
    }
    std.mem.sort(Entry, entries.items, {}, Entry.before);
    return entries.items;
}

fn compress(arena: std.mem.Allocator, out: *Writer, container: flate.Container) !*flate.Compress {
    const c = try arena.create(flate.Compress);
    c.* = try .init(out, try arena.alloc(u8, flate.max_window_len), container, .best);
    return c;
}

/// For Linux, where a file has to be marked as one that may be run. Windows, where the build may take place, does not know such marks, so this goes by
/// the first bytes.
fn writeTar(arena: std.mem.Allocator, out: *Writer, name: []const u8, entries: []const Entry, now: u64) !void {
    const gzip = try compress(arena, out, .gzip);
    var tar: std.tar.Writer = .{ .underlying_writer = &gzip.writer };
    try tar.writeDir(name, .{ .mode = 0o755, .mtime = now });
    tar.prefix = name;
    for (entries) |e| {
        const data = e.data orelse {
            try tar.writeDir(e.path, .{ .mode = 0o755, .mtime = now });
            continue;
        };
        const may_run = std.mem.startsWith(u8, data, "\x7fELF") or std.mem.startsWith(u8, data, "#!");
        try tar.writeFileBytes(e.path, data, .{ .mode = if (may_run) 0o755 else 0o644, .mtime = now });
    }
    try tar.finishPedantically();
    try gzip.finish();
}

/// For Windows. A zip has each file behind a header of its own, and at the end a list of all headers with their positions.
fn writeZip(arena: std.mem.Allocator, out: *Writer, name: []const u8, entries: []const Entry, now: u64) !void {
    const time, const date = dosTime(now);
    var list: Writer.Allocating = .init(arena);
    var position: usize = 0;
    var count: u16 = 0;
    for (entries) |e| {
        const data = e.data orelse continue; // folders appear with their files
        const path = try std.fmt.allocPrint(arena, "{s}/{s}", .{ name, e.path });
        for (path) |c| if (!std.ascii.isAscii(c)) return error.OnlyAsciiInNames;

        var packed_data: Writer.Allocating = try .initCapacity(arena, 4096);
        const deflate = try compress(arena, &packed_data.writer, .raw);
        try deflate.writer.writeAll(data);
        try deflate.finish();

        const header: zip.LocalFileHeader = .{
            .signature = zip.local_file_header_sig,
            .version_needed_to_extract = 20,
            .flags = .{ .encrypted = false, ._ = 0 },
            .compression_method = .deflate,
            .last_modification_time = time,
            .last_modification_date = date,
            .crc32 = std.hash.Crc32.hash(data),
            .compressed_size = @intCast(packed_data.written().len),
            .uncompressed_size = @intCast(data.len),
            .filename_len = @intCast(path.len),
            .extra_len = 0,
        };
        try out.writeStruct(header, .little);
        try out.writeAll(path);
        try out.writeAll(packed_data.written());

        try list.writer.writeStruct(zip.CentralDirectoryFileHeader{
            .signature = zip.central_file_header_sig,
            .version_made_by = 20,
            .version_needed_to_extract = header.version_needed_to_extract,
            .flags = header.flags,
            .compression_method = header.compression_method,
            .last_modification_time = time,
            .last_modification_date = date,
            .crc32 = header.crc32,
            .compressed_size = header.compressed_size,
            .uncompressed_size = header.uncompressed_size,
            .filename_len = header.filename_len,
            .extra_len = 0,
            .comment_len = 0,
            .disk_number = 0,
            .internal_file_attributes = 0,
            .external_file_attributes = 0,
            .local_file_header_offset = @intCast(position),
        }, .little);
        try list.writer.writeAll(path);
        position += @sizeOf(zip.LocalFileHeader) + path.len + packed_data.written().len;
        count += 1;
    }
    try out.writeAll(list.written());
    try out.writeStruct(zip.EndRecord{
        .signature = zip.end_record_sig,
        .disk_number = 0,
        .central_directory_disk_number = 0,
        .record_count_disk = count,
        .record_count_total = count,
        .central_directory_size = @intCast(list.written().len),
        .central_directory_offset = @intCast(position),
        .comment_len = 0,
    }, .little);
}

/// Time and date as a zip has them, in steps of two seconds and without a time zone
fn dosTime(seconds: u64) struct { u16, u16 } {
    const epoch: std.time.epoch.EpochSeconds = .{ .secs = seconds };
    const clock = epoch.getDaySeconds();
    const year = epoch.getEpochDay().calculateYearDay();
    const month = year.calculateMonthDay();
    return .{
        @as(u16, clock.getHoursIntoDay()) << 11 | @as(u16, clock.getMinutesIntoHour()) << 5 | clock.getSecondsIntoMinute() / 2,
        (@as(u16, year.year) - 1980) << 9 | @as(u16, month.month.numeric()) << 5 | (@as(u16, month.day_index) + 1),
    };
}
