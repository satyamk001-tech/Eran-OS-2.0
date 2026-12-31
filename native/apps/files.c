#define _POSIX_C_SOURCE 200809L

#include "eran_native.h"
#include "eran_ui.h"
#include "eran_util.h"
#include "../tools/eran_sha256.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

enum {
    VIEW_FOLDER = 0,
    VIEW_THIS_PC = 1,
    VIEW_TRASH = 2,
    VIEW_EDITOR = 3
};

enum {
    ID_BACK = 1,
    ID_UP = 2,
    ID_HIDDEN = 3,
    ID_OPEN = 4,
    ID_NEW_FOLDER = 5,
    ID_NEW_FILE = 6,
    ID_TRASH = 7,
    ID_RESTORE = 8,
    ID_PURGE = 9,
    ID_EMPTY_TRASH = 10,
    ID_SAVE = 11,
    ID_ADDR = 12,
    ID_PROMPT = 13,
    ID_PROMPT_OK = 14,
    ID_SIDE_BASE = 30,
    ID_ROW_BASE = 100
};

typedef struct {
    char name[256];
    int is_dir;
    uint64_t size;
    char modified[32];
} file_row_t;

typedef struct {
    char entry_name[256];
    char orig_path[PATH_MAX];
    char deleted_at[48];
    uint64_t size;
} trash_row_t;

typedef struct {
    char name[128];
    char value[96];
    char detail[160];
} pc_row_t;

typedef struct {
    int view;
    int show_hidden;
    char cur_dir[PATH_MAX];
    char hist_dir[PATH_MAX];
    int has_hist;
    eran_input_t addr;

    /* Folder entries */
    file_row_t *files;
    size_t file_len;
    int selected;
    int scroll_y;
    int total_h;

    /* Trash entries */
    trash_row_t *trash;
    size_t trash_len;

    /* This PC entries */
    pc_row_t *pc;
    size_t pc_len;

    /* Inline prompt ("New Folder" / "Save As") */
    int prompt_mode; /* 0=none, 1=mkdir, 2=save_as */
    eran_input_t prompt_in;

    /* Text editor state */
    char edit_path[PATH_MAX];
    char *edit_buf;
    size_t edit_len;
    size_t edit_cap;
    size_t edit_cursor;
    char *undo_buf;
    int edit_dirty;
    int edit_scroll;

    char status[256];
} files_state_t;

static void get_home(char *out, size_t cap) {
    const char *h = getenv("HOME");
    snprintf(out, cap, "%s", (h && h[0]) ? h : "/home/eran");
}

static void fmt_size(uint64_t n, char *out, size_t cap) {
    static const char *const U[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = (double)n;
    size_t i = 0;
    while (v >= 1024.0 && i + 1 < 5) { v /= 1024.0; i++; }
    if (i == 0) snprintf(out, cap, "%llu B", (unsigned long long)n);
    else snprintf(out, cap, "%.1f %s", v, U[i]);
}

static void url_encode_path(const char *src, char *dst, size_t cap) {
    static const char HEX[] = "0123456789ABCDEF";
    size_t di = 0;
    for (size_t i = 0; src[i] && di + 4 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[di++] = (char)c;
        } else {
            dst[di++] = '%';
            dst[di++] = HEX[c >> 4];
            dst[di++] = HEX[c & 0xf];
        }
    }
    dst[di] = '\0';
}

static void url_decode_path(const char *src, char *dst, size_t cap) {
    size_t di = 0;
    for (size_t i = 0; src[i] && di + 1 < cap; i++) {
        if (src[i] == '%' && isxdigit((unsigned char)src[i + 1]) && isxdigit((unsigned char)src[i + 2])) {
            char hx[3] = {src[i + 1], src[i + 2], '\0'};
            dst[di++] = (char)strtoul(hx, NULL, 16);
            i += 2;
        } else {
            dst[di++] = src[i];
        }
    }
    dst[di] = '\0';
}

static int trash_paths(char *files_dir, size_t fcap, char *info_dir, size_t icap) {
    char home[PATH_MAX - 64];
    get_home(home, sizeof(home));
    snprintf(files_dir, fcap, "%s/.local/share/Trash/files", home);
    snprintf(info_dir, icap, "%s/.local/share/Trash/info", home);
    if (eran_mkdir_p(files_dir, 0755) != 0 || eran_mkdir_p(info_dir, 0755) != 0) return -1;
    return 0;
}

static int remove_tree(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return -1;
    if (!S_ISDIR(st.st_mode)) return unlink(path);
    DIR *dp = opendir(path);
    if (!dp) return -1;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char child[PATH_MAX + 300];
        snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
        remove_tree(child);
    }
    closedir(dp);
    return rmdir(path);
}

static int move_path(const char *src, const char *dst) {
    if (rename(src, dst) == 0) return 0;
    if (errno != EXDEV) return -1;
    char *mv_a[] = {"mv", (char *)src, (char *)dst, NULL};
    return eran_spawn_wait(mv_a) == 0 ? 0 : -1;
}

static int move_to_trash(const char *src_path) {
    char fdir[PATH_MAX], idir[PATH_MAX];
    if (trash_paths(fdir, sizeof(fdir), idir, sizeof(idir)) != 0) return -1;

    char abs[PATH_MAX + 320];
    if (!realpath(src_path, abs)) snprintf(abs, sizeof(abs), "%.4400s", src_path);
    const char *base = strrchr(abs, '/');
    base = base ? base + 1 : abs;

    char target_name[300];
    snprintf(target_name, sizeof(target_name), "%.255s", base);
    char dst_file[PATH_MAX + 320], dst_info[PATH_MAX + 340];
    for (int c = 1; ; c++) {
        snprintf(dst_file, sizeof(dst_file), "%s/%s", fdir, target_name);
        snprintf(dst_info, sizeof(dst_info), "%s/%s.trashinfo", idir, target_name);
        if (access(dst_file, F_OK) != 0 && access(dst_info, F_OK) != 0) break;
        snprintf(target_name, sizeof(target_name), "%.220s_%d", base, c);
    }

    char encoded[PATH_MAX * 3];
    url_encode_path(abs, encoded, sizeof(encoded));
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", &tm_now);

    FILE *fp = fopen(dst_info, "w");
    if (!fp) return -1;
    fprintf(fp, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", encoded, ts);
    fclose(fp);

    if (move_path(abs, dst_file) != 0) {
        unlink(dst_info);
        return -1;
    }
    return 0;
}

static int cmp_file_row(const void *a, const void *b) {
    const file_row_t *fa = (const file_row_t *)a;
    const file_row_t *fb = (const file_row_t *)b;
    if (fa->is_dir != fb->is_dir) return fb->is_dir - fa->is_dir;
    return strcasecmp(fa->name, fb->name);
}

static void reload_folder(files_state_t *st, const char *dir_path, int record_hist) {
    char abs[PATH_MAX];
    if (!realpath(dir_path, abs)) snprintf(abs, sizeof(abs), "%s", dir_path);
    if (record_hist && st->cur_dir[0] && strcmp(st->cur_dir, abs) != 0) {
        snprintf(st->hist_dir, sizeof(st->hist_dir), "%s", st->cur_dir);
        st->has_hist = 1;
    }
    snprintf(st->cur_dir, sizeof(st->cur_dir), "%s", abs);
    eran_input_set(&st->addr, st->cur_dir);
    st->view = VIEW_FOLDER;
    st->selected = -1;
    st->scroll_y = 0;

    DIR *dp = opendir(st->cur_dir);
    free(st->files);
    st->files = NULL;
    st->file_len = 0;
    if (!dp) {
        snprintf(st->status, sizeof(st->status), "Cannot open directory: %s", strerror(errno));
        return;
    }

    size_t cap = 32, n = 0;
    file_row_t *arr = malloc(cap * sizeof(*arr));
    struct dirent *de;
    while (arr && (de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        if (!st->show_hidden && de->d_name[0] == '.') continue;
        char full[PATH_MAX + 300];
        snprintf(full, sizeof(full), "%s/%s", st->cur_dir, de->d_name);
        struct stat sb;
        if (stat(full, &sb) != 0) continue;
        if (n == cap) {
            cap *= 2;
            arr = realloc(arr, cap * sizeof(*arr));
            if (!arr) break;
        }
        snprintf(arr[n].name, sizeof(arr[n].name), "%.255s", de->d_name);
        arr[n].is_dir = S_ISDIR(sb.st_mode);
        arr[n].size = (uint64_t)sb.st_size;
        struct tm mt;
        localtime_r(&sb.st_mtime, &mt);
        strftime(arr[n].modified, sizeof(arr[n].modified), "%Y-%m-%d %H:%M", &mt);
        n++;
    }
    closedir(dp);
    if (arr && n > 1) qsort(arr, n, sizeof(*arr), cmp_file_row);
    st->files = arr;
    st->file_len = n;

    struct statvfs vfs = {0};
    if (statvfs(st->cur_dir, &vfs) == 0) {
        unsigned long long fm = ((unsigned long long)vfs.f_bavail * vfs.f_frsize) >> 20;
        unsigned long long tm = ((unsigned long long)vfs.f_blocks * vfs.f_frsize) >> 20;
        snprintf(st->status, sizeof(st->status), "%zu items  ·  %llu MiB free of %llu MiB", n, fm, tm);
    }
}

static void reload_trash(files_state_t *st) {
    st->view = VIEW_TRASH;
    st->selected = -1;
    st->scroll_y = 0;
    free(st->trash);
    st->trash = NULL;
    st->trash_len = 0;

    char fdir[PATH_MAX], idir[PATH_MAX];
    if (trash_paths(fdir, sizeof(fdir), idir, sizeof(idir)) != 0) return;

    DIR *dp = opendir(fdir);
    if (!dp) return;
    size_t cap = 16, n = 0;
    trash_row_t *arr = malloc(cap * sizeof(*arr));
    struct dirent *de;
    while (arr && (de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char fpath[PATH_MAX + 300], ipath[PATH_MAX + 320];
        snprintf(fpath, sizeof(fpath), "%s/%s", fdir, de->d_name);
        snprintf(ipath, sizeof(ipath), "%s/%s.trashinfo", idir, de->d_name);
        struct stat sb;
        if (lstat(fpath, &sb) != 0) continue;
        if (n == cap) {
            cap *= 2;
            arr = realloc(arr, cap * sizeof(*arr));
            if (!arr) break;
        }
        snprintf(arr[n].entry_name, sizeof(arr[n].entry_name), "%.255s", de->d_name);
        char home[PATH_MAX - 300];
        get_home(home, sizeof(home));
        snprintf(arr[n].orig_path, sizeof(arr[n].orig_path), "%s/%.255s", home, de->d_name);
        arr[n].deleted_at[0] = '\0';
        arr[n].size = (uint64_t)sb.st_size;

        FILE *ifp = fopen(ipath, "r");
        if (ifp) {
            char line[4096];
            while (fgets(line, sizeof(line), ifp)) {
                size_t l = strlen(line);
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
                if (strncmp(line, "Path=", 5) == 0) {
                    url_decode_path(line + 5, arr[n].orig_path, sizeof(arr[n].orig_path));
                } else if (strncmp(line, "DeletionDate=", 13) == 0) {
                    snprintf(arr[n].deleted_at, sizeof(arr[n].deleted_at), "%.47s", line + 13);
                }
            }
            fclose(ifp);
        }
        n++;
    }
    closedir(dp);
    st->trash = arr;
    st->trash_len = n;
    snprintf(st->status, sizeof(st->status), "Eran Trash — %zu deleted item(s)", n);
}

static void reload_this_pc(files_state_t *st) {
    st->view = VIEW_THIS_PC;
    st->selected = -1;
    st->scroll_y = 0;
    free(st->pc);
    st->pc = NULL;
    st->pc_len = 0;

    size_t cap = 32, n = 0;
    pc_row_t *arr = malloc(cap * sizeof(*arr));
    if (!arr) return;

    struct utsname u = {0};
    uname(&u);
    snprintf(arr[n].name, 128, "System");
    snprintf(arr[n].value, 96, "%.40s (%.40s)", u.sysname, u.machine);
    snprintf(arr[n].detail, 160, "Kernel %s · Host %s", u.release, u.nodename);
    n++;

    eran_meminfo_t mem = {0};
    if (eran_read_meminfo(&mem) == 0) {
        snprintf(arr[n].name, 128, "Memory");
        snprintf(arr[n].value, 96, "%llu MiB free / %llu MiB",
                 (unsigned long long)(mem.mem_avail_kib / 1024U),
                 (unsigned long long)(mem.mem_total_kib / 1024U));
        snprintf(arr[n].detail, 160, "Swap %llu / %llu MiB",
                 (unsigned long long)((mem.swap_total_kib - mem.swap_free_kib) / 1024U),
                 (unsigned long long)(mem.swap_total_kib / 1024U));
        n++;
    }

    char *mnt_tsv = NULL;
    if (eran_scan_mounts(&mnt_tsv) == 0 && mnt_tsv) {
        char *p = mnt_tsv;
        while (*p && n < cap) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = '\0';
            char mnt[96], dev[64], fs[32];
            unsigned long long used_b = 0, tot_b = 0;
            if (sscanf(p, "%95[^\t]\t%llu\t%llu\t%63[^\t]\t%31s", mnt, &used_b, &tot_b, dev, fs) == 5) {
                snprintf(arr[n].name, 128, "Volume: %.96s", mnt);
                snprintf(arr[n].value, 96, "%llu / %llu MiB", used_b >> 20, tot_b >> 20);
                snprintf(arr[n].detail, 160, "%s (%s)", dev, fs);
                n++;
            }
            p = nl ? nl + 1 : "";
        }
        eran_free(mnt_tsv);
    }

    st->pc = arr;
    st->pc_len = n;
    snprintf(st->status, sizeof(st->status), "This PC — %zu hardware & storage entries", n);
}

static void editor_set_text(files_state_t *st, const char *path, const char *txt) {
    size_t len = txt ? strlen(txt) : 0;
    size_t need = len + 256;
    free(st->edit_buf);
    free(st->undo_buf);
    st->edit_buf = malloc(need);
    st->undo_buf = strdup(txt ? txt : "");
    if (!st->edit_buf) return;
    memcpy(st->edit_buf, txt ? txt : "", len);
    st->edit_buf[len] = '\0';
    st->edit_len = len;
    st->edit_cap = need;
    st->edit_cursor = len;
    st->edit_dirty = 0;
    st->edit_scroll = 0;
    snprintf(st->edit_path, sizeof(st->edit_path), "%s", path ? path : "");
    st->view = VIEW_EDITOR;
    snprintf(st->status, sizeof(st->status), "Editing %s (Ctrl+S Save)", path && path[0] ? path : "New text");
}

static void editor_insert(files_state_t *st, const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    free(st->undo_buf);
    st->undo_buf = strdup(st->edit_buf ? st->edit_buf : "");
    size_t add = strlen(utf8);
    if (st->edit_len + add + 1 >= st->edit_cap) {
        size_t ncap = st->edit_cap ? st->edit_cap * 2 : 4096;
        while (ncap < st->edit_len + add + 1) ncap *= 2;
        char *p = realloc(st->edit_buf, ncap);
        if (!p) return;
        st->edit_buf = p;
        st->edit_cap = ncap;
    }
    memmove(st->edit_buf + st->edit_cursor + add, st->edit_buf + st->edit_cursor,
            st->edit_len - st->edit_cursor + 1);
    memcpy(st->edit_buf + st->edit_cursor, utf8, add);
    st->edit_len += add;
    st->edit_cursor += add;
    st->edit_dirty = 1;
}

static void editor_backspace(files_state_t *st) {
    if (st->edit_cursor == 0 || !st->edit_buf) return;
    free(st->undo_buf);
    st->undo_buf = strdup(st->edit_buf);
    size_t prev = st->edit_cursor - 1;
    while (prev > 0 && ((unsigned char)st->edit_buf[prev] & 0xC0) == 0x80) prev--;
    size_t d = st->edit_cursor - prev;
    memmove(st->edit_buf + prev, st->edit_buf + st->edit_cursor, st->edit_len - st->edit_cursor + 1);
    st->edit_len -= d;
    st->edit_cursor = prev;
    st->edit_dirty = 1;
}

static int editor_save(files_state_t *st, const char *target_path) {
    const char *p = (target_path && target_path[0]) ? target_path : st->edit_path;
    if (!p[0]) {
        st->prompt_mode = 2;
        char def[PATH_MAX + 32];
        snprintf(def, sizeof(def), "%s/Note.txt", st->cur_dir[0] ? st->cur_dir : "/tmp");
        eran_input_set(&st->prompt_in, def);
        st->prompt_in.focused = 1;
        return 0;
    }
    FILE *fp = fopen(p, "w");
    if (!fp) {
        snprintf(st->status, sizeof(st->status), "Save failed: %s", strerror(errno));
        return -1;
    }
    if (st->edit_buf && st->edit_len > 0) fwrite(st->edit_buf, 1, st->edit_len, fp);
    fclose(fp);
    if (p != st->edit_path) snprintf(st->edit_path, sizeof(st->edit_path), "%s", p);
    st->edit_dirty = 0;
    snprintf(st->status, sizeof(st->status), "Saved %.240s", st->edit_path);
    return 1;
}

static void open_selected(files_state_t *st) {
    if (st->view != VIEW_FOLDER || st->selected < 0 || (size_t)st->selected >= st->file_len) return;
    const file_row_t *r = &st->files[st->selected];
    char full[PATH_MAX + 300];
    snprintf(full, sizeof(full), "%s/%s", st->cur_dir, r->name);
    if (r->is_dir) {
        reload_folder(st, full, 1);
        return;
    }
    const char *ext = strrchr(r->name, '.');
    if (ext && (strcasecmp(ext, ".png") == 0 || strcasecmp(ext, ".jpg") == 0 ||
                strcasecmp(ext, ".jpeg") == 0 || strcasecmp(ext, ".svg") == 0)) {
        char *argv[] = {"eran-photos", full, NULL};
        eran_spawn_detached(argv);
        return;
    }
    struct stat sb;
    if (stat(full, &sb) == 0 && sb.st_size <= 8 * 1024 * 1024) {
        char *txt = NULL;
        if (eran_read_file_alloc(full, &txt, NULL) == 0) {
            editor_set_text(st, full, txt);
            free(txt);
        }
    } else {
        snprintf(st->status, sizeof(st->status), "Select a folder or text file <= 8 MiB.");
    }
}

static const char *folder_cell(int row, int col, char *buf, size_t cap, void *user) {
    files_state_t *st = (files_state_t *)user;
    const file_row_t *r = &st->files[row];
    if (col == 0) return r->name;
    if (col == 1) {
        if (r->is_dir) return "--";
        fmt_size(r->size, buf, cap);
        return buf;
    }
    if (col == 2) return r->is_dir ? "Folder" : "File";
    return r->modified;
}

static const char *trash_cell(int row, int col, char *buf, size_t cap, void *user) {
    files_state_t *st = (files_state_t *)user;
    const trash_row_t *t = &st->trash[row];
    if (col == 0) return t->entry_name;
    if (col == 1) return t->orig_path;
    if (col == 2) return t->deleted_at;
    fmt_size(t->size, buf, cap);
    return buf;
}

static const char *pc_cell(int row, int col, char *buf, size_t cap, void *user) {
    (void)buf;
    (void)cap;
    files_state_t *st = (files_state_t *)user;
    const pc_row_t *p = &st->pc[row];
    if (col == 0) return p->name;
    if (col == 1) return p->value;
    return p->detail;
}

static void files_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    files_state_t *st = (files_state_t *)user;
    eran_fill_round(cr, (eran_rect_t){0, 0, w, 46}, 0.0, 0x1b1f34U, 1.0);

    int bx = 10;
    if (st->view == VIEW_EDITOR) {
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, 82, 32}, "Files", ERAN_BTN_DEFAULT, ID_BACK, 0, 12.5);
        bx += 90;
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, 92, 32}, "Save", ERAN_BTN_PRIMARY, ID_SAVE, 0, 12.5);
        bx += 100;
        eran_draw_text(cr, (eran_rect_t){bx, 7, w - bx - 14, 32},
                       st->edit_path[0] ? st->edit_path : "Untitled (Ctrl+S to save)",
                       13.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
    } else {
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, 62, 32}, "Back", ERAN_BTN_DEFAULT, ID_BACK, 0, 12.5);
        bx += 68;
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, 46, 32}, "Up", ERAN_BTN_DEFAULT, ID_UP, 0, 12.5);
        bx += 52;
        eran_draw_button(win, cr, (eran_rect_t){bx, 7, 72, 32}, "Hidden",
                         st->show_hidden ? ERAN_BTN_PRIMARY : ERAN_BTN_DEFAULT, ID_HIDDEN, st->show_hidden, 12.0);
        bx += 78;
        int right_used = 285;
        eran_input_draw(win, cr, (eran_rect_t){bx, 7, w - bx - right_used, 32},
                        &st->addr, ID_ADDR, 12.5, ERAN_ALIGN_LEFT);
        int rx = w - right_used + 8;
        if (st->view == VIEW_TRASH) {
            eran_draw_button(win, cr, (eran_rect_t){rx, 7, 82, 32}, "Restore", ERAN_BTN_PRIMARY, ID_RESTORE, 0, 12.0);
            eran_draw_button(win, cr, (eran_rect_t){rx + 88, 7, 76, 32}, "Purge", ERAN_BTN_CLEAR, ID_PURGE, 0, 12.0);
            eran_draw_button(win, cr, (eran_rect_t){rx + 170, 7, 96, 32}, "Empty", ERAN_BTN_DEFAULT, ID_EMPTY_TRASH, 0, 12.0);
        } else {
            eran_draw_button(win, cr, (eran_rect_t){rx, 7, 64, 32}, "Open", ERAN_BTN_PRIMARY, ID_OPEN, 0, 12.0);
            eran_draw_button(win, cr, (eran_rect_t){rx + 70, 7, 92, 32}, "New Dir", ERAN_BTN_DEFAULT, ID_NEW_FOLDER, 0, 12.0);
            eran_draw_button(win, cr, (eran_rect_t){rx + 168, 7, 98, 32}, "Trash", ERAN_BTN_CLEAR, ID_TRASH, 0, 12.0);
        }
    }

    int body_y = 46;
    if (st->prompt_mode) {
        eran_fill_round(cr, (eran_rect_t){0, body_y, w, 44}, 0.0, 0x20253dU, 1.0);
        eran_draw_text(cr, (eran_rect_t){12, body_y + 6, 95, 32},
                       st->prompt_mode == 1 ? "Folder name:" : "Save path:",
                       12.5, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
        eran_input_draw(win, cr, (eran_rect_t){110, body_y + 6, w - 205, 32}, &st->prompt_in, ID_PROMPT, 12.5, ERAN_ALIGN_LEFT);
        eran_draw_button(win, cr, (eran_rect_t){w - 86, body_y + 6, 74, 32}, "Confirm", ERAN_BTN_PRIMARY, ID_PROMPT_OK, 0, 12.5);
        body_y += 44;
    }

    int status_h = 28;
    int body_h = h - body_y - status_h;
    int side_w = 175;
    eran_fill_round(cr, (eran_rect_t){0, body_y, side_w, body_h}, 0.0, 0x191d31U, 1.0);

    static const char *const PLACES[7] = {
        "Home", "Desktop", "Documents", "Downloads", "This PC", "Eran Trash", "Filesystem"
    };
    for (int i = 0; i < 7; i++) {
        int active = (st->view == VIEW_THIS_PC && i == 4) || (st->view == VIEW_TRASH && i == 5);
        eran_draw_button(win, cr, (eran_rect_t){8, body_y + 10 + i * 40, side_w - 16, 34},
                         PLACES[i], active ? ERAN_BTN_PRIMARY : ERAN_BTN_GHOST, ID_SIDE_BASE + i, active, 12.5);
    }

    eran_rect_t main_r = {side_w + 10, body_y + 8, w - side_w - 20, body_h - 16};
    if (st->view == VIEW_EDITOR) {
        st->edit_scroll = eran_draw_text_view(win, cr, main_r, st->edit_buf ? st->edit_buf : "",
                                              14.0, 1, st->edit_scroll, &st->total_h);
    } else if (st->view == VIEW_THIS_PC) {
        static const char *const H[3] = {"Component", "Status", "Details"};
        static const int W[3] = {150, 175, 0};
        eran_draw_table(win, cr, main_r, 3, H, W, (int)st->pc_len, pc_cell, st, -1, st->scroll_y, 0, &st->total_h);
    } else if (st->view == VIEW_TRASH) {
        static const char *const H[4] = {"Item", "Original Path", "Deleted", "Size"};
        static const int W[4] = {160, 0, 155, 85};
        eran_draw_table(win, cr, main_r, 4, H, W, (int)st->trash_len, trash_cell, st, st->selected, st->scroll_y, ID_ROW_BASE, &st->total_h);
    } else {
        static const char *const H[4] = {"Name", "Size", "Type", "Modified"};
        static const int W[4] = {0, 90, 75, 135};
        eran_draw_table(win, cr, main_r, 4, H, W, (int)st->file_len, folder_cell, st, st->selected, st->scroll_y, ID_ROW_BASE, &st->total_h);
    }

    eran_fill_round(cr, (eran_rect_t){0, h - status_h, w, status_h}, 0.0, 0x191d31U, 1.0);
    eran_draw_text(cr, (eran_rect_t){12, h - status_h, w - 24, status_h},
                   st->status, 12.0, 0, ERAN_ALIGN_LEFT, 0xb8c0deU, 0);
}

static void files_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    files_state_t *st = (files_state_t *)user;

    if (id == ID_ADDR) { st->addr.focused = 1; st->prompt_in.focused = 0; }
    else if (id == ID_PROMPT) { st->prompt_in.focused = 1; st->addr.focused = 0; }
    else if (id == ID_BACK) {
        if (st->view == VIEW_EDITOR) reload_folder(st, st->cur_dir[0] ? st->cur_dir : "/", 0);
        else if (st->has_hist) reload_folder(st, st->hist_dir, 0);
    } else if (id == ID_UP && st->view == VIEW_FOLDER) {
        char parent[PATH_MAX];
        snprintf(parent, sizeof(parent), "%s", st->cur_dir);
        char *slash = strrchr(parent, '/');
        if (slash && slash != parent) *slash = '\0';
        else strcpy(parent, "/");
        reload_folder(st, parent, 1);
    } else if (id == ID_HIDDEN) {
        st->show_hidden = !st->show_hidden;
        if (st->view == VIEW_FOLDER) reload_folder(st, st->cur_dir, 0);
    } else if (id == ID_OPEN) {
        open_selected(st);
    } else if (id == ID_NEW_FOLDER && st->view == VIEW_FOLDER) {
        st->prompt_mode = 1;
        eran_input_set(&st->prompt_in, "NewFolder");
        st->prompt_in.focused = 1;
        st->addr.focused = 0;
    } else if (id == ID_PROMPT_OK && st->prompt_mode) {
        if (st->prompt_mode == 1 && st->prompt_in.buf[0]) {
            char dst[PATH_MAX + 300];
            snprintf(dst, sizeof(dst), "%s/%.255s", st->cur_dir, st->prompt_in.buf);
            eran_mkdir_p(dst, 0755);
            st->prompt_mode = 0;
            reload_folder(st, st->cur_dir, 0);
        } else if (st->prompt_mode == 2 && st->prompt_in.buf[0]) {
            st->prompt_mode = 0;
            editor_save(st, st->prompt_in.buf);
        }
    } else if (id == ID_TRASH && st->view == VIEW_FOLDER && st->selected >= 0 && (size_t)st->selected < st->file_len) {
        char full[PATH_MAX + 300];
        snprintf(full, sizeof(full), "%s/%s", st->cur_dir, st->files[st->selected].name);
        if (move_to_trash(full) == 0) reload_folder(st, st->cur_dir, 0);
    } else if (id == ID_RESTORE && st->view == VIEW_TRASH && st->selected >= 0 && (size_t)st->selected < st->trash_len) {
        char fdir[PATH_MAX], idir[PATH_MAX], src[PATH_MAX + 300], inf[PATH_MAX + 320];
        if (trash_paths(fdir, sizeof(fdir), idir, sizeof(idir)) == 0) {
            const trash_row_t *tr = &st->trash[st->selected];
            snprintf(src, sizeof(src), "%s/%s", fdir, tr->entry_name);
            snprintf(inf, sizeof(inf), "%s/%s.trashinfo", idir, tr->entry_name);
            char parent[PATH_MAX];
            snprintf(parent, sizeof(parent), "%s", tr->orig_path);
            char *sl = strrchr(parent, '/');
            if (sl && sl != parent) { *sl = '\0'; eran_mkdir_p(parent, 0755); }
            if (move_path(src, tr->orig_path) == 0) unlink(inf);
            reload_trash(st);
        }
    } else if (id == ID_PURGE && st->view == VIEW_TRASH && st->selected >= 0 && (size_t)st->selected < st->trash_len) {
        char fdir[PATH_MAX], idir[PATH_MAX], src[PATH_MAX + 300], inf[PATH_MAX + 320];
        if (trash_paths(fdir, sizeof(fdir), idir, sizeof(idir)) == 0) {
            snprintf(src, sizeof(src), "%s/%s", fdir, st->trash[st->selected].entry_name);
            snprintf(inf, sizeof(inf), "%s/%s.trashinfo", idir, st->trash[st->selected].entry_name);
            remove_tree(src);
            unlink(inf);
            reload_trash(st);
        }
    } else if (id == ID_EMPTY_TRASH && st->view == VIEW_TRASH) {
        char fdir[PATH_MAX], idir[PATH_MAX];
        if (trash_paths(fdir, sizeof(fdir), idir, sizeof(idir)) == 0) {
            for (size_t i = 0; i < st->trash_len; i++) {
                char src[PATH_MAX + 300], inf[PATH_MAX + 320];
                snprintf(src, sizeof(src), "%s/%s", fdir, st->trash[i].entry_name);
                snprintf(inf, sizeof(inf), "%s/%s.trashinfo", idir, st->trash[i].entry_name);
                remove_tree(src);
                unlink(inf);
            }
            reload_trash(st);
        }
    } else if (id == ID_SAVE && st->view == VIEW_EDITOR) {
        editor_save(st, NULL);
    } else if (id >= ID_SIDE_BASE && id < ID_SIDE_BASE + 7) {
        int s = id - ID_SIDE_BASE;
        char home[PATH_MAX], p[PATH_MAX + 64];
        get_home(home, sizeof(home));
        if (s == 0) reload_folder(st, home, 1);
        else if (s == 1) { snprintf(p, sizeof(p), "%s/Desktop", home); reload_folder(st, p, 1); }
        else if (s == 2) { snprintf(p, sizeof(p), "%s/Documents", home); reload_folder(st, p, 1); }
        else if (s == 3) { snprintf(p, sizeof(p), "%s/Downloads", home); reload_folder(st, p, 1); }
        else if (s == 4) reload_this_pc(st);
        else if (s == 5) reload_trash(st);
        else if (s == 6) reload_folder(st, "/", 1);
    } else if (id >= ID_ROW_BASE) {
        int row = id - ID_ROW_BASE;
        if (st->view == VIEW_FOLDER && row < (int)st->file_len) {
            if (st->selected == row) open_selected(st);
            else st->selected = row;
        } else if (st->view == VIEW_TRASH && row < (int)st->trash_len) {
            st->selected = row;
        }
    }
    eran_win_invalidate(win);
}

static void files_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    files_state_t *st = (files_state_t *)user;
    if (st->prompt_mode) {
        if (special_key == ERAN_KEY_RETURN) {
            files_click(win, ID_PROMPT_OK, 0, 0, 1, user);
            return;
        }
        if (special_key == ERAN_KEY_ESCAPE) {
            st->prompt_mode = 0;
            eran_win_invalidate(win);
            return;
        }
        if (eran_input_handle_key(&st->prompt_in, special_key, utf8, mods)) eran_win_invalidate(win);
        return;
    }

    if (st->view == VIEW_EDITOR) {
        if ((mods & ERAN_MOD_CTRL) && utf8 && (utf8[0] == 's' || utf8[0] == 'S')) {
            editor_save(st, NULL);
        } else if ((mods & ERAN_MOD_CTRL) && utf8 && (utf8[0] == 'z' || utf8[0] == 'Z')) {
            if (st->undo_buf) {
                char *swap = st->edit_buf;
                st->edit_buf = st->undo_buf;
                st->undo_buf = swap;
                st->edit_len = strlen(st->edit_buf);
                st->edit_cap = st->edit_len + 1;
                st->edit_cursor = st->edit_len;
                st->edit_dirty = 0;
            }
        } else if (special_key == ERAN_KEY_RETURN) {
            editor_insert(st, "\n");
        } else if (special_key == ERAN_KEY_BACKSPACE) {
            editor_backspace(st);
        } else if (!(mods & (ERAN_MOD_CTRL | ERAN_MOD_ALT | ERAN_MOD_SUPER)) && utf8 && utf8[0]) {
            editor_insert(st, utf8);
        }
        eran_win_invalidate(win);
        return;
    }

    if (st->addr.focused) {
        if (special_key == ERAN_KEY_RETURN) {
            struct stat sb;
            if (stat(st->addr.buf, &sb) == 0 && S_ISDIR(sb.st_mode)) reload_folder(st, st->addr.buf, 1);
        } else if (eran_input_handle_key(&st->addr, special_key, utf8, mods)) {
        }
        eran_win_invalidate(win);
    }
}

static void files_scroll(eran_win_t *win, int delta_y, int x, int y, void *user) {
    (void)x;
    (void)y;
    files_state_t *st = (files_state_t *)user;
    if (st->view == VIEW_EDITOR) {
        st->edit_scroll += delta_y;
        if (st->edit_scroll < 0) st->edit_scroll = 0;
    } else {
        st->scroll_y += delta_y;
        if (st->scroll_y < 0) st->scroll_y = 0;
    }
    eran_win_invalidate(win);
}

static void files_free(files_state_t *st) {
    free(st->files);
    free(st->trash);
    free(st->pc);
    free(st->edit_buf);
    free(st->undo_buf);
}

static eran_win_t *files_create_window(files_state_t *st, const char *arg, unsigned flags) {
    memset(st, 0, sizeof(*st));
    st->selected = -1;
    eran_input_init(&st->addr, "Path…");
    eran_input_init(&st->prompt_in, "");

    char home[PATH_MAX];
    get_home(home, sizeof(home));
    snprintf(st->cur_dir, sizeof(st->cur_dir), "%s", home);

    int editor_mode = (arg && strcmp(arg, "--editor") == 0);
    if (editor_mode) {
        editor_set_text(st, NULL, "");
    } else if (arg && strcmp(arg, "--this-pc") == 0) {
        reload_this_pc(st);
    } else if (arg && strcmp(arg, "--trash") == 0) {
        reload_trash(st);
    } else if (arg && access(arg, F_OK) == 0) {
        struct stat sb;
        if (stat(arg, &sb) == 0 && S_ISREG(sb.st_mode)) {
            char *txt = NULL;
            if (eran_read_file_alloc(arg, &txt, NULL) == 0) {
                editor_set_text(st, arg, txt);
                free(txt);
            }
        } else {
            reload_folder(st, arg, 0);
        }
    } else {
        reload_folder(st, home, 0);
    }

    eran_callbacks_t cbs = {
        .on_draw = files_draw,
        .on_click = files_click,
        .on_key = files_key,
        .on_scroll = files_scroll,
        .user = st
    };
    eran_win_t *win = eran_win_create(editor_mode ? "Text Editor" : "Eran Files",
                                      860, 560, 620, 420, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset(editor_mode ? "editor.svg" : "files.svg", icon, sizeof(icon))) {
            eran_win_set_icon_svg(win, icon);
        }
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(int argc, char **argv) {
    files_state_t st;
    const char *arg = argc > 1 ? argv[1] : NULL;
    eran_win_t *win = files_create_window(&st, arg, ERAN_WIN_NORMAL);
    if (!win) return 1;
    if (argc > 2 && arg && strcmp(arg, "--editor") == 0) {
        char *txt = NULL;
        if (eran_read_file_alloc(argv[2], &txt, NULL) == 0) {
            editor_set_text(&st, argv[2], txt);
            free(txt);
        }
    }
    eran_win_run(win);
    files_free(&st);
    eran_win_destroy(win);
    return 0;
}
#endif
