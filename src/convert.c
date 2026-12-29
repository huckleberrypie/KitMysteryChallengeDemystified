/* kit-dstex: turns .dstex textures into PNG pictures and back. */
#include "cli.h"
#include "dstex.h"
#include "png.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>

static const char USAGE[] =
    "kit-dstex FILE... [options]\n"
    "\n"
    "Turns .dstex textures into PNG pictures, and PNG pictures into .dstex textures.\n"
    "FILE can also be a folder. Then all textures or pictures in it are converted.\n"
    "\n"
    "  -o OUT        a file name that ends in .png or .dstex, or else a folder for the\n"
    "                new files. Without this option they go beside the old ones, and\n"
    "                those of a folder into a new one, FOLDER_png or FOLDER_dstex.\n"
    "  -f FORMAT     the format of new textures, see below\n"
    "  --to KIND     png or dstex: what to make from a folder that has both\n"
    "  --overwrite   also replace files that are there already and are different\n"
    "\n"
    "Without -f, a texture gets the smallest format that suits the picture:\n"
    "\n"
    "  pal4, pal16, pal256   4, 16 or 256 colours; pixels are visible or invisible\n"
    "  a5i3                  8 colours, 32 steps of transparency\n"
    "  a3i5                  32 colours, 8 steps of transparency\n"
    "  direct                any number of colours, and the largest files\n"
    "\n"
    "Each side of a texture has 8, 16, 32, 64, 128, 256, 512 or 1024 pixels. Colours\n"
    "are rounded to 32 steps of red, green and blue.\n";

static const struct {
  const char *word, *name;
} FORMATS[8] = {[DSTEX_A3I5] = {"a3i5", "A3I5"},
                [DSTEX_4] = {"pal4", "4 colours"},
                [DSTEX_16] = {"pal16", "16 colours"},
                [DSTEX_256] = {"pal256", "256 colours"},
                [DSTEX_A5I3] = {"a5i3", "A5I3"},
                [DSTEX_DIRECT] = {"direct", "direct colour"}};

static bool overwrite;
static int format, written, same, failed;
[[gnu::format(printf, 1, 2)]] static void problem(const char *f, ...) {
  va_list a;
  va_start(a, f);
  fflush(stdout);
  vfprintf(stderr, f, a);
  va_end(a);
  fputc('\n', stderr);
  failed++;
}

static bool ends(const char *s, const char *with) {
  size_t n = strlen(s), k = strlen(with);
  if (n <= k) return false;
  for (size_t i = 0; i < k; i++) {
    char c = s[n - k + i];
    if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != with[i]) return false;
  }
  return true;
}
static const char *last_part(const char *p) {
  const char *s = p;
  for (const char *c = p; *c; c++)
    if (*c == '/' || *c == '\\') s = c + 1;
  return s;
}

/* A file that is there already and is different may be the user's own work, or
 * the original of the picture. */
static bool may_write(const char *path, const Data *d) {
  Data old;
  if (!read_file(path, &old)) return true;
  bool eq = old.n == d->n && !memcmp(old.d, d->d, d->n);
  free(old.d);
  if (eq) {
    printf("%s was there already\n", path);
    same++;
    return false;
  }
  if (overwrite) return true;
  if (own_window) {
    printf(
        "%s is there already and is different. Replace it? y: yes, n: no, a: all  ",
        path);
    fflush(stdout);
    char b[32];
    if (!fgets(b, sizeof b, stdin)) *b = 0;
    if (*b == 'a' || *b == 'A') overwrite = true;
    if (overwrite || *b == 'y' || *b == 'Y') return true;
    problem("%s was left alone.", path);
    return false;
  }
  problem(
      "%s is there already and is different. It was left alone; --overwrite replaces it.",
      path);
  return false;
}
/* from: a texture or a picture. to: the new file, with any ending; with
 * own_name it is the file the user has named. */
static void convert(const char *from, const char *to, bool own_name) {
  Data in, out = {0};
  if (!read_file(from, &in)) {
    problem("%s cannot be read: %s", from, strerror(errno));
    return;
  }
  bool png = png_is(&in);
  Dstex t = {.format = format};
  u8 *px = NULL;
  char note[160] = "", p[PATH];
  if (!png && !ends(from, ".dstex")) {
    problem("%s is neither a PNG picture nor a .dstex texture.", from);
    goto done;
  }
  if (own_name && !ends(to, png ? ".dstex" : ".png")) {
    problem("%s becomes a %s, so the name after -o has to end in %s.", from,
            png ? "texture" : "picture", png ? ".dstex" : ".png");
    goto done;
  }
  if (png) {
    if (!png_size(&in, &t.w, &t.h)) {
      problem("%s is damaged.", from);
      goto done;
    }
    if (!dstex_side(t.w) || !dstex_side(t.h)) {
      problem(
          "%s has %d x %d pixels. Each side of a texture must have 8, 16, 32, 64, 128, 256, 512 or 1024.",
          from, t.w, t.h);
      goto done;
    }
    if (!(px = png_read(&in, &t.w, &t.h))) {
      problem("%s is damaged.", from);
      goto done;
    }
    out.d = dstex_write(px, &t, &out.n);
    bool partly = false;
    for (int i = 0; i < t.w * t.h; i++)
      partly |= px[i * 4 + 3] > 8 && px[i * 4 + 3] < 247;
    if (t.format != DSTEX_DIRECT && t.before > t.colours)
      snprintf(note, sizeof note, ", reduced from %d colours", t.before);
    if (partly && !dstex_soft(t.format))
      snprintf(note + strlen(note), sizeof note - strlen(note),
               ", partly transparent pixels are now visible or invisible");
  } else {
    if (!(px = dstex_read(in.d, in.n, &t))) {
      problem("%s is damaged, or not a .dstex texture.", from);
      goto done;
    }
    out = png_write(px, t.w, t.h);
  }
  if (!out.d) die("There is not enough memory.");
  const char *dot = strrchr(last_part(to), '.');
  int stem = own_name || !dot ? (int)strlen(to) : (int)(dot - to);
  if (snprintf(p, sizeof p, "%.*s%s", stem, to,
               own_name ? ""
               : png    ? ".dstex"
                        : ".png") >= PATH) {
    problem("The path of %s is too long.", to);
    goto done;
  }
  if (may_write(p, &out)) {
    write_file(p, out.d, out.n);
    written++;
    printf("%s -> %s: %d x %d, %s%s\n", from, p, t.w, t.h,
           FORMATS[t.format].name, note);
  }
done:
  free(in.d);
  free(px);
  free(out.d);
}

/* ---- folders ---- */

static char **list;
static int nlist;
static int by_name(const void *a, const void *b) {
  return strcmp(*(char *const *)a, *(char *const *)b);
}
static void collect(const char *dir) {
  DIR *d = opendir(dir);
  if (!d) {
    problem("The folder %s cannot be read: %s", dir, strerror(errno));
    return;
  }
  for (struct dirent *e; (e = readdir(d));) {
    char p[PATH];
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    if (snprintf(p, sizeof p, "%s" SEP "%s", dir, e->d_name) >= PATH) {
      problem("A path in %s is too long.", dir);
      continue;
    }
    if (is_dir(p))
      collect(p);
    else if (ends(p, ".dstex") || ends(p, ".png")) {
      char **m = realloc(list, sizeof *list * (size_t)(nlist + 1));
      char *s = malloc(strlen(p) + 1);
      if (!m || !s) die("There is not enough memory.");
      list = m;
      list[nlist++] = strcpy(s, p);
    }
  }
  closedir(d);
}
static void convert_folder(const char *dir, const char *out, const char *kind) {
  char own[PATH], p[PATH];
  size_t n = strlen(dir);
  while (n > 1 && (dir[n - 1] == '/' || dir[n - 1] == '\\') &&
         dir[n - 2] != ':')
    n--;
  if (n >= PATH - 8) {
    problem("The path of %s is too long.", dir);
    return;
  }
  snprintf(own, sizeof own, "%.*s", (int)n, dir);
  nlist = 0;
  const char *l = last_part(own);
  if (!out && (!*l || !strcmp(l, ".") || !strcmp(l, ".."))) {
    problem("Say with -o which folder the files from %s shall go into.", dir);
    return;
  }
  collect(own);
  if (nlist) qsort(list, (size_t)nlist, sizeof *list, by_name);
  int tex = 0;
  for (int i = 0; i < nlist; i++) tex += ends(list[i], ".dstex");
  if (!nlist)
    problem("There are no .dstex and no .png files in %s.", dir);
  else if (!kind && tex && tex < nlist)
    problem(
        "%s has %d .dstex and %d .png files. Say with --to png or --to dstex what to make.",
        dir, tex, nlist - tex);
  else {
    bool to_png = kind ? !strcmp(kind, "png") : tex > 0;
    const char *want = to_png ? ".dstex" : ".png";
    if (!(to_png ? tex : nlist - tex))
      problem("There are no %s files in %s.", want, dir);
    for (int i = 0; i < nlist; i++)
      if (ends(list[i], want)) { /* the folders inside stay as they are */
        int k = out ? snprintf(p, sizeof p, "%s%s", out, list[i] + n)
                    : snprintf(p, sizeof p, "%s_%s%s", own,
                               to_png ? "png" : "dstex", list[i] + n);
        if (k >= PATH)
          problem("The path of %s is too long.", list[i]);
        else
          convert(list[i], p, false);
      }
  }
  for (int i = 0; i < nlist; i++) free(list[i]);
}

int main(int argc, char **argv) {
  cli_start(argc, argv);
  const char *out = NULL, *kind = NULL;
  int nfile = 0;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
    if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
      fputs(USAGE, stdout);
      return 0;
    }
    if (!strcmp(a, "--overwrite")) {
      overwrite = true;
      continue;
    }
    bool o = !strcmp(a, "-o"), f = !strcmp(a, "-f"), to = !strcmp(a, "--to");
    if (o || f || to) {
      if (!v) die("%s needs a word behind it. See kit-dstex --help.", a);
      i++;
      if (o)
        out = v;
      else if (to) {
        if (strcmp(v, "png") && strcmp(v, "dstex"))
          die("--to can be png or dstex, not %s.", v);
        kind = v;
      } else {
        for (int k = 1; k < 8; k++)
          if (FORMATS[k].word && !strcmp(v, FORMATS[k].word)) format = k;
        if (!format)
          die("There is no format %s. Possible are pal4, pal16, pal256, a5i3, a3i5 and direct.",
              v);
      }
    } else if (a[0] == '-' && a[1])
      die("There is no option %s. See kit-dstex --help.", a);
    else
      argv[++nfile] = argv[i];
  }
  if (!nfile) {
    fputs(USAGE, stdout);
    if (own_window)
      printf("\nDrop .dstex or .png files, or a folder, on this program.\n");
    leave(2);
  }
  char dir[PATH] = "";
  bool own_name = out && !is_dir(out) &&
                  (ends(out, ".png") ||
                   ends(out, ".dstex")); /* -o names a file, not a folder */
  if (out && !own_name) {
    size_t n = strlen(out);
    while (n > 1 && (out[n - 1] == '/' || out[n - 1] == '\\') &&
           out[n - 2] != ':')
      n--;
    if (snprintf(dir, sizeof dir, "%.*s", (int)n, out) >= PATH)
      die("The path of %s is too long.", out);
  }
  if (own_name && (nfile > 1 || is_dir(argv[1])))
    die("-o has to name a folder here, because there can be more than one new file.");
  for (int i = 1; i <= nfile; i++) {
    const char *f = argv[i];
    char p[PATH];
    if (is_dir(f))
      convert_folder(f, out ? dir : NULL, kind);
    else if (own_name)
      convert(f, out, true);
    else if (!out)
      convert(f, f, false);
    else if (snprintf(p, sizeof p, "%s" SEP "%s", dir, last_part(f)) < PATH)
      convert(f, p, false);
    else
      problem("The path of %s is too long.", f);
  }
  if (written + same + failed > 1)
    printf("%d converted, %d there already, %d not converted\n", written, same,
           failed);
  leave(failed ? 1 : 0);
}
