#define _POSIX_C_SOURCE 200809L

#include "eran_native.h"
#include "eran_ui.h"
#include "eran_util.h"

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint64_t pid;
    uint64_t jiffies;
    char name[128];
    char user[48];
    char state[8];
    double cpu_pct;
    uint64_t rss_kib;
} proc_row_t;

typedef struct {
    char col0[64];
    char col1[64];
    char col2[160];
} res_row_t;

typedef struct {
    uint64_t prev_total;
    uint64_t prev_idle;
    uint64_t *prev_pids;
    uint64_t *prev_jiffs;
    size_t prev_count;

    uint64_t prev_rx;
    uint64_t prev_tx;
    double prev_net_time;

    double cpu_pct;
    double mem_pct;
    char cpu_str[32];
    char mem_str[64];
    char net_str[96];
    char sys_str[64];
    char cpu_model[128];
    char status[160];

    proc_row_t *procs;
    size_t proc_len;
    size_t *filtered;
    size_t filtered_len;

    res_row_t *res;
    size_t res_len;

    int tab; /* 0 = Processes, 1 = Resources & Storage */
    int selected_row;
    int scroll_y;
    int total_h;
    eran_input_t search;
} taskmgr_state_t;

enum {
    ID_TAB_PROCS = 1,
    ID_TAB_RES = 2,
    ID_END = 3,
    ID_KILL = 4,
    ID_SEARCH = 5,
    TASK_ID_ROW_BASE = 100
};

static double mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void fmt_bytes(double n, char *out, size_t cap) {
    static const char *const UNITS[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    size_t u = 0;
    while (n >= 1024.0 && u + 1 < 5) {
        n /= 1024.0;
        u++;
    }
    if (u == 0) snprintf(out, cap, "%d B", (int)n);
    else snprintf(out, cap, "%.1f %s", n, UNITS[u]);
}

static int cmp_proc_cpu_desc(const void *a, const void *b) {
    const proc_row_t *pa = (const proc_row_t *)a;
    const proc_row_t *pb = (const proc_row_t *)b;
    if (pb->cpu_pct > pa->cpu_pct + 0.01) return 1;
    if (pb->cpu_pct + 0.01 < pa->cpu_pct) return -1;
    if (pb->rss_kib != pa->rss_kib) return pb->rss_kib > pa->rss_kib ? 1 : -1;
    return (pa->pid < pb->pid) ? -1 : (pa->pid > pb->pid);
}

static void taskmgr_apply_filter(taskmgr_state_t *st) {
    uint64_t sel_pid = 0;
    if (st->selected_row >= 0 && (size_t)st->selected_row < st->filtered_len) {
        sel_pid = st->procs[st->filtered[st->selected_row]].pid;
    }
    st->filtered_len = 0;
    st->selected_row = -1;
    if (st->proc_len == 0) return;

    free(st->filtered);
    st->filtered = malloc(st->proc_len * sizeof(size_t));
    if (!st->filtered) return;

    for (size_t i = 0; i < st->proc_len; i++) {
        char pid_s[32];
        snprintf(pid_s, sizeof(pid_s), "%llu", (unsigned long long)st->procs[i].pid);
        if (!st->search.buf[0] ||
            eran_strcasestr(pid_s, st->search.buf) ||
            eran_strcasestr(st->procs[i].name, st->search.buf) ||
            eran_strcasestr(st->procs[i].user, st->search.buf)) {
            if (sel_pid && st->procs[i].pid == sel_pid) st->selected_row = (int)st->filtered_len;
            st->filtered[st->filtered_len++] = i;
        }
    }
}

static void read_cpu_model_once(taskmgr_state_t *st) {
    snprintf(st->cpu_model, sizeof(st->cpu_model), "x86_64 processor");
    char *raw = NULL;
    if (eran_dev_system_cpu(&raw) != 0 || !raw) return;
    char *line = raw;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        if (strncmp(line, "CPU Model", 9) == 0) {
            char *colon = strchr(line, ':');
            if (colon) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                snprintf(st->cpu_model, sizeof(st->cpu_model), "%s", colon);
            }
            break;
        }
        line = nl ? nl + 1 : NULL;
    }
    eran_free(raw);
}

static void taskmgr_refresh(taskmgr_state_t *st) {
    uint64_t cur_tot = 0, cur_idle = 0;
    uint64_t d_tot = 1;
    if (eran_read_cpu_times(&cur_tot, &cur_idle) == 0) {
        if (st->prev_total > 0 && cur_tot > st->prev_total) {
            d_tot = cur_tot - st->prev_total;
            uint64_t d_idle = cur_idle >= st->prev_idle ? cur_idle - st->prev_idle : 0;
            st->cpu_pct = 100.0 * (double)(d_tot > d_idle ? d_tot - d_idle : 0) / (double)d_tot;
        } else {
            st->cpu_pct = 0.0;
        }
        if (st->cpu_pct < 0.0) st->cpu_pct = 0.0;
        if (st->cpu_pct > 100.0) st->cpu_pct = 100.0;
        st->prev_total = cur_tot;
        st->prev_idle = cur_idle;
    }
    snprintf(st->cpu_str, sizeof(st->cpu_str), "%.1f%%", st->cpu_pct);

    eran_meminfo_t mem = {0};
    if (eran_read_meminfo(&mem) == 0) {
        uint64_t tot = mem.mem_total_kib ? mem.mem_total_kib : 1;
        uint64_t avail = mem.mem_avail_kib ? mem.mem_avail_kib : mem.mem_free_kib;
        uint64_t used = tot > avail ? tot - avail : 0;
        st->mem_pct = 100.0 * (double)used / (double)tot;
        snprintf(st->mem_str, sizeof(st->mem_str), "%llu / %llu MiB",
                 (unsigned long long)(used / 1024U), (unsigned long long)(tot / 1024U));
    }

    uint64_t rx = 0, tx = 0;
    char *ifaces_tsv = NULL;
    double now = mono_sec();
    if (eran_read_net_stats(&rx, &tx, &ifaces_tsv) == 0) {
        double dt = (st->prev_net_time > 0.0 && now - st->prev_net_time > 0.1) ? (now - st->prev_net_time) : 1.0;
        char rxs[32], txs[32];
        fmt_bytes(st->prev_net_time > 0.0 && rx >= st->prev_rx ? (double)(rx - st->prev_rx) / dt : 0.0, rxs, sizeof(rxs));
        fmt_bytes(st->prev_net_time > 0.0 && tx >= st->prev_tx ? (double)(tx - st->prev_tx) / dt : 0.0, txs, sizeof(txs));
        snprintf(st->net_str, sizeof(st->net_str), "↓ %s/s  ↑ %s/s", rxs, txs);
        st->prev_rx = rx;
        st->prev_tx = tx;
        st->prev_net_time = now;
    }

    double up = 0.0;
    char load1[32] = "0.00";
    if (eran_read_uptime(&up, load1, sizeof(load1)) == 0) {
        unsigned sec = (unsigned)up;
        snprintf(st->sys_str, sizeof(st->sys_str), "Up %02u:%02u:%02u · %s",
                 sec / 3600U, (sec % 3600U) / 60U, sec % 60U, load1);
    }

    int ncpu = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (ncpu < 1) ncpu = 1;
    long page_kb = sysconf(_SC_PAGESIZE) / 1024L;
    if (page_kb < 1) page_kb = 4;

    char *procs_tsv = NULL;
    if (eran_scan_procs(d_tot, st->prev_pids, st->prev_jiffs, st->prev_count, ncpu, page_kb, &procs_tsv) == 0 && procs_tsv) {
        size_t cap = 64, n = 0;
        proc_row_t *arr = malloc(cap * sizeof(*arr));
        char *p = procs_tsv;
        while (arr && *p) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = '\0';
            if (*p) {
                char *f[7] = {0};
                int fc = 0;
                char *cur = p;
                while (fc < 7) {
                    f[fc++] = cur;
                    char *tab = strchr(cur, '\t');
                    if (!tab) break;
                    *tab = '\0';
                    cur = tab + 1;
                }
                if (fc == 7) {
                    if (n == cap) {
                        cap *= 2;
                        arr = realloc(arr, cap * sizeof(*arr));
                        if (!arr) break;
                    }
                    arr[n].pid = strtoull(f[0], NULL, 10);
                    arr[n].jiffies = strtoull(f[1], NULL, 10);
                    snprintf(arr[n].name, sizeof(arr[n].name), "%s", f[2]);
                    snprintf(arr[n].user, sizeof(arr[n].user), "%s", f[3]);
                    snprintf(arr[n].state, sizeof(arr[n].state), "%s", f[4]);
                    arr[n].cpu_pct = strtod(f[5], NULL);
                    arr[n].rss_kib = strtoull(f[6], NULL, 10);
                    n++;
                }
            }
            p = nl ? nl + 1 : "";
        }
        eran_free(procs_tsv);
        if (arr) {
            free(st->prev_pids);
            free(st->prev_jiffs);
            st->prev_pids = malloc(n * sizeof(uint64_t));
            st->prev_jiffs = malloc(n * sizeof(uint64_t));
            st->prev_count = (st->prev_pids && st->prev_jiffs) ? n : 0;
            for (size_t i = 0; i < st->prev_count; i++) {
                st->prev_pids[i] = arr[i].pid;
                st->prev_jiffs[i] = arr[i].jiffies;
            }
            qsort(arr, n, sizeof(*arr), cmp_proc_cpu_desc);
            free(st->procs);
            st->procs = arr;
            st->proc_len = n;
            taskmgr_apply_filter(st);
        }
    }

    /* Populate Resources & Storage tab rows */
    size_t rcap = 16, rn = 0;
    res_row_t *rrows = malloc(rcap * sizeof(*rrows));
    if (rrows) {
        snprintf(rrows[rn].col0, 64, "CPU Cores");
        snprintf(rrows[rn].col1, 64, "%d", ncpu);
        snprintf(rrows[rn].col2, 160, "%s", st->cpu_model);
        rn++;

        snprintf(rrows[rn].col0, 64, "RAM Total / Avail");
        snprintf(rrows[rn].col1, 64, "%llu / %llu MiB",
                 (unsigned long long)(mem.mem_total_kib / 1024U),
                 (unsigned long long)(mem.mem_avail_kib / 1024U));
        snprintf(rrows[rn].col2, 160, "Buffers %llu MiB · Cached %llu MiB",
                 (unsigned long long)(mem.buffers_kib / 1024U),
                 (unsigned long long)(mem.cached_kib / 1024U));
        rn++;

        if (ifaces_tsv) {
            char *p = ifaces_tsv;
            while (*p) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                char iface[48];
                unsigned long long irx = 0, itx = 0;
                if (sscanf(p, "%47[^\t]\t%llu\t%llu", iface, &irx, &itx) == 3) {
                    if (rn == rcap) {
                        rcap *= 2;
                        rrows = realloc(rrows, rcap * sizeof(*rrows));
                    }
                    char srx[32], stx[32];
                    fmt_bytes((double)irx, srx, sizeof(srx));
                    fmt_bytes((double)itx, stx, sizeof(stx));
                    snprintf(rrows[rn].col0, 64, "Net: %.48s", iface);
                    snprintf(rrows[rn].col1, 64, "RX %s", srx);
                    snprintf(rrows[rn].col2, 160, "TX %s", stx);
                    rn++;
                }
                p = nl ? nl + 1 : "";
            }
        }

        char *mnt_tsv = NULL;
        if (eran_scan_mounts(&mnt_tsv) == 0 && mnt_tsv) {
            char *p = mnt_tsv;
            while (*p) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                char mnt[64], dev[64], fs[32];
                unsigned long long used_b = 0, tot_b = 0;
                if (sscanf(p, "%63[^\t]\t%llu\t%llu\t%63[^\t]\t%31s", mnt, &used_b, &tot_b, dev, fs) == 5) {
                    if (rn == rcap) {
                        rcap *= 2;
                        rrows = realloc(rrows, rcap * sizeof(*rrows));
                    }
                    snprintf(rrows[rn].col0, 64, "Mount: %.48s", mnt);
                    snprintf(rrows[rn].col1, 64, "%llu / %llu MiB", used_b >> 20, tot_b >> 20);
                    snprintf(rrows[rn].col2, 160, "%s (%s)", dev, fs);
                    rn++;
                }
                p = nl ? nl + 1 : "";
            }
            eran_free(mnt_tsv);
        }
        free(st->res);
        st->res = rrows;
        st->res_len = rn;
    }
    eran_free(ifaces_tsv);
}

static const char *proc_cell(int row, int col, char *buf, size_t cap, void *user) {
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    const proc_row_t *p = &st->procs[st->filtered[row]];
    switch (col) {
    case 0: snprintf(buf, cap, "%llu", (unsigned long long)p->pid); break;
    case 1: return p->name;
    case 2: return p->user;
    case 3: return p->state;
    case 4: snprintf(buf, cap, "%.1f%%", p->cpu_pct); break;
    case 5: snprintf(buf, cap, "%.1f MiB", (double)p->rss_kib / 1024.0); break;
    }
    return buf;
}

static const char *res_cell(int row, int col, char *buf, size_t cap, void *user) {
    (void)buf;
    (void)cap;
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    const res_row_t *r = &st->res[row];
    if (col == 0) return r->col0;
    if (col == 1) return r->col1;
    return r->col2;
}

static void taskmgr_draw(eran_win_t *win, cairo_t *cr, int w, int h, void *user) {
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    int pad = 14, gap = 10;
    int card_w = (w - pad * 2 - gap * 3) / 4;
    struct { const char *lbl; const char *val; double pct; int bar; } cards[4] = {
        {"CPU Usage", st->cpu_str, st->cpu_pct, 1},
        {"Memory", st->mem_str, st->mem_pct, 1},
        {"Network I/O", st->net_str, 0.0, 0},
        {"System", st->sys_str, 0.0, 0},
    };
    for (int i = 0; i < 4; i++) {
        eran_rect_t c = {pad + i * (card_w + gap), pad, card_w, 78};
        eran_fill_round(cr, c, 12.0, ERAN_COL_CARD, 1.0);
        eran_stroke_round(cr, c, 12.0, ERAN_COL_BORDER, 1.0, 1.0);
        eran_draw_text(cr, (eran_rect_t){c.x + 12, c.y + 8, c.w - 24, 16},
                       cards[i].lbl, 12.0, 0, ERAN_ALIGN_LEFT, ERAN_COL_MUTED, 0);
        eran_draw_text(cr, (eran_rect_t){c.x + 12, c.y + 28, c.w - 24, 24},
                       cards[i].val, 16.0, 1, ERAN_ALIGN_LEFT, ERAN_COL_FG, 0);
        if (cards[i].bar) {
            eran_draw_progress(cr, (eran_rect_t){c.x + 12, c.y + 59, c.w - 24, 8},
                               cards[i].pct, ERAN_COL_ACCENT);
        }
    }

    int ty = pad + 90;
    eran_draw_button(win, cr, (eran_rect_t){pad, ty, 150, 34},
                     "Processes", ERAN_BTN_TAB, ID_TAB_PROCS, st->tab == 0, 13.0);
    eran_draw_button(win, cr, (eran_rect_t){pad + 158, ty, 190, 34},
                     "Resources & Storage", ERAN_BTN_TAB, ID_TAB_RES, st->tab == 1, 13.0);
    if (st->status[0]) {
        eran_draw_text(cr, (eran_rect_t){pad + 360, ty, w - pad * 2 - 360, 34},
                       st->status, 12.5, 0, ERAN_ALIGN_RIGHT, ERAN_COL_WARN, 0);
    }

    if (st->tab == 0) {
        int by = ty + 44;
        eran_input_draw(win, cr, (eran_rect_t){pad, by, w - pad * 2 - 340, 36},
                        &st->search, ID_SEARCH, 13.0, ERAN_ALIGN_LEFT);
        char cnt[48];
        snprintf(cnt, sizeof(cnt), "%zu processes", st->filtered_len);
        eran_draw_text(cr, (eran_rect_t){w - pad - 332, by, 108, 36},
                       cnt, 12.0, 0, ERAN_ALIGN_RIGHT, ERAN_COL_MUTED, 0);
        eran_draw_button(win, cr, (eran_rect_t){w - pad - 216, by, 106, 36},
                         "End Process", ERAN_BTN_DEFAULT, ID_END, 0, 12.5);
        eran_draw_button(win, cr, (eran_rect_t){w - pad - 102, by, 102, 36},
                         "Force Kill", ERAN_BTN_CLEAR, ID_KILL, 0, 12.5);

        static const char *const HDRS[6] = {"PID", "Name", "User", "State", "CPU %", "Memory"};
        static const int WIDTHS[6] = {74, 0, 90, 56, 74, 92};
        eran_rect_t tr = {pad, by + 46, w - pad * 2, h - (by + 46) - pad};
        eran_draw_table(win, cr, tr, 6, HDRS, WIDTHS, (int)st->filtered_len,
                        proc_cell, st, st->selected_row, st->scroll_y, TASK_ID_ROW_BASE, &st->total_h);
    } else {
        static const char *const HDRS[3] = {"Resource", "Current Value", "Details"};
        static const int WIDTHS[3] = {190, 190, 0};
        eran_rect_t tr = {pad, ty + 44, w - pad * 2, h - (ty + 44) - pad};
        eran_draw_table(win, cr, tr, 3, HDRS, WIDTHS, (int)st->res_len,
                        res_cell, st, -1, st->scroll_y, 0, &st->total_h);
    }
}

static void taskmgr_signal(taskmgr_state_t *st, int sig, const char *verb) {
    if (st->selected_row < 0 || (size_t)st->selected_row >= st->filtered_len) {
        snprintf(st->status, sizeof(st->status), "Select a process row first.");
        return;
    }
    const proc_row_t *p = &st->procs[st->filtered[st->selected_row]];
    if (p->pid <= 1) {
        snprintf(st->status, sizeof(st->status), "Refusing to signal init (PID 1).");
        return;
    }
    if (kill((pid_t)p->pid, sig) == 0) {
        snprintf(st->status, sizeof(st->status), "Sent %s to %s (PID %llu).", verb, p->name, (unsigned long long)p->pid);
        taskmgr_refresh(st);
    } else {
        snprintf(st->status, sizeof(st->status), "%s failed: %s", verb, strerror(errno));
    }
}

static void taskmgr_click(eran_win_t *win, int id, int x, int y, int button, void *user) {
    (void)x;
    (void)y;
    if (button != 1) return;
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    st->search.focused = (id == ID_SEARCH || st->search.focused);
    if (id == ID_TAB_PROCS) {
        st->tab = 0;
        st->scroll_y = 0;
    } else if (id == ID_TAB_RES) {
        st->tab = 1;
        st->scroll_y = 0;
    } else if (id == ID_END) {
        taskmgr_signal(st, SIGTERM, "SIGTERM");
    } else if (id == ID_KILL) {
        taskmgr_signal(st, SIGKILL, "SIGKILL");
    } else if (id >= TASK_ID_ROW_BASE && id < TASK_ID_ROW_BASE + (int)st->filtered_len) {
        st->selected_row = id - TASK_ID_ROW_BASE;
    }
    eran_win_invalidate(win);
}

static void taskmgr_key(eran_win_t *win, int special_key, const char *utf8, unsigned mods, void *user) {
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    if (st->tab == 0 && eran_input_handle_key(&st->search, special_key, utf8, mods)) {
        st->scroll_y = 0;
        taskmgr_apply_filter(st);
        eran_win_invalidate(win);
    }
}

static void taskmgr_scroll(eran_win_t *win, int delta_y, int x, int y, void *user) {
    (void)x;
    (void)y;
    taskmgr_state_t *st = (taskmgr_state_t *)user;
    st->scroll_y += delta_y;
    if (st->scroll_y < 0) st->scroll_y = 0;
    eran_win_invalidate(win);
}

static void taskmgr_timer(eran_win_t *win, void *user) {
    taskmgr_refresh((taskmgr_state_t *)user);
    eran_win_invalidate(win);
}

static void taskmgr_free(taskmgr_state_t *st) {
    free(st->prev_pids);
    free(st->prev_jiffs);
    free(st->procs);
    free(st->filtered);
    free(st->res);
}

static eran_win_t *taskmgr_create_window(taskmgr_state_t *st, unsigned flags) {
    memset(st, 0, sizeof(*st));
    st->selected_row = -1;
    eran_input_init(&st->search, "Filter processes by name, PID, or user…");
    st->search.focused = 1;
    eran_read_cpu_times(&st->prev_total, &st->prev_idle);
    read_cpu_model_once(st);
    taskmgr_refresh(st);

    eran_callbacks_t cbs = {
        .on_draw = taskmgr_draw,
        .on_click = taskmgr_click,
        .on_key = taskmgr_key,
        .on_scroll = taskmgr_scroll,
        .on_timer = taskmgr_timer,
        .user = st
    };
    eran_win_t *win = eran_win_create("Eran Task Manager", 880, 580, 660, 440, flags, &cbs);
    if (win && !(flags & ERAN_WIN_OFFSCREEN)) {
        char icon[512];
        if (eran_find_asset("monitor.svg", icon, sizeof(icon))) eran_win_set_icon_svg(win, icon);
        eran_win_set_timer(win, 1500);
    }
    return win;
}

#ifndef ERAN_APP_LIB
int main(void) {
    taskmgr_state_t st;
    eran_win_t *win = taskmgr_create_window(&st, ERAN_WIN_NORMAL);
    if (!win) return 1;
    eran_win_run(win);
    taskmgr_free(&st);
    eran_win_destroy(win);
    return 0;
}
#endif
