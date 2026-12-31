#define _POSIX_C_SOURCE 200809L
#define ERAN_APP_LIB

#include "../apps/calc.c"
#include "../apps/devmgr.c"
#include "../apps/photos.c"
#include "../apps/taskmgr.c"
#include "../apps/updater.c"
#include "../apps/assistant.c"
#include "../apps/installer.c"
#include "../apps/files.c"
#include "../desktop/eran_desktop.c"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void make_tmpdir(char *tmpl) {
    char *res = mkdtemp(tmpl);
    assert(res != NULL);
}

static void test_calc(void) {
    calc_state_t st;
    eran_win_t *w = calc_create_window(&st, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    eran_win_render_now(w);
    eran_win_dispatch_key(w, ERAN_KEY_NONE, "sqrt(81)+5^2", 0);
    eran_win_dispatch_key(w, ERAN_KEY_RETURN, "", 0);
    assert(strcmp(st.input.buf, "34") == 0);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_calc.png") == 0);
    eran_win_destroy(w);
    printf("PASS C Calculator GUI & parser\n");
}

static void test_devmgr(void) {
    devmgr_state_t st;
    eran_win_t *w = devmgr_create_window(&st, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    for (int i = 0; i < 7; i++) {
        assert(st.sections[i].title && st.sections[i].body && st.sections[i].body[0]);
    }
    eran_win_render_now(w);
    eran_win_dispatch_key(w, ERAN_KEY_DOWN, "", 0);
    assert(st.selected == 1);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_devmgr.png") == 0);
    devmgr_free_sections(&st);
    eran_win_destroy(w);
    printf("PASS C Device Manager (7 live sections)\n");
}

static void test_taskmgr(void) {
    taskmgr_state_t st;
    eran_win_t *w = taskmgr_create_window(&st, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    assert(st.proc_len >= 1);
    uint64_t self_pid = (uint64_t)getpid();
    int found_self = 0;
    for (size_t i = 0; i < st.proc_len; i++) {
        if (st.procs[i].pid == self_pid) found_self = 1;
    }
    assert(found_self == 1);
    assert(st.res_len >= 2);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_taskmgr.png") == 0);
    eran_win_dispatch_key(w, ERAN_KEY_NONE, "systemd", 0);
    assert(st.filtered_len <= st.proc_len);
    size_t procs_n = st.proc_len;
    taskmgr_free(&st);
    eran_win_destroy(w);
    printf("PASS C Task Manager (%zu live processes)\n", procs_n);
}

static void test_photos(void) {
    photos_state_t st;
    eran_win_t *w = photos_create_window(&st, NULL, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    assert(st.img != NULL && st.orig_w > 0 && st.orig_h > 0);
    double s0 = st.scale;
    eran_win_dispatch_key(w, ERAN_KEY_NONE, "+", 0);
    assert(st.scale > s0);
    eran_win_dispatch_key(w, ERAN_KEY_NONE, "r", 0);
    assert(st.angle == 90);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_photos.png") == 0);
    cairo_surface_destroy(st.img);
    eran_win_destroy(w);
    printf("PASS C Photos (zoom, rotate, render)\n");
}

static void test_updater(void) {
    assert(apt_plan_count("") == 0);
    assert(apt_plan_count("Inst alpha (1)\nConf alpha (1)\nInst beta (2)") == 2);
    if (access("/usr/bin/dpkg-query", X_OK) == 0) {
        updater_state_t deb = {.debian = 1};
        updater_load_packages(&deb);
        assert(deb.pkg_len > 0);
        int found = 0;
        for (size_t k = 0; k < deb.pkg_len; k++)
            if (!strcmp(deb.pkgs[k].name, "dpkg")) found = 1;
        assert(found);
        free(deb.pkgs); free(deb.filtered);
    }
    char tmp[] = "/tmp/eran_upd_XXXXXX";
    make_tmpdir(tmp);
    const char *orig_home = getenv("HOME");
    setenv("HOME", tmp, 1);

    updater_state_t st;
    eran_win_t *w = updater_create_window(&st, ERAN_WIN_OFFSCREEN);
    st.debian = 1; st.installed = 0;
    updater_click(w, ID_APT_REFRESH, 0, 0, 1, &st);
    assert(!st.joinable && !st.checking);
    st.debian = 0;
    assert(w != NULL);
    eran_win_render_now(w);
    eran_win_dispatch_click(w, 200, 88, 1); /* Recovery tab */
    assert(st.tab == 1);
    repair_user_folders(&st);
    export_bundle(&st);
    char bundle[PATH_MAX];
    snprintf(bundle, sizeof(bundle), "%s/Documents/eran-support-bundle.txt", tmp);
    assert(access(bundle, R_OK) == 0);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_updater.png") == 0);

    free(st.pkgs);
    free(st.filtered);
    pthread_mutex_destroy(&st.lock);
    eran_win_destroy(w);
    if (orig_home) setenv("HOME", orig_home, 1);
    remove_tree(tmp);
    printf("PASS C Updater & Recovery\n");
}

static void test_assistant(void) {
    assistant_state_t st;
    eran_win_t *w = assistant_create_window(&st, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    assistant_ask(&st, "storage", 0);
    assert(st.transcript && strstr(st.transcript, "Block devices:") != NULL);
    assistant_ask(&st, "open calculator", 0);
    assert(strstr(st.transcript, "Eran Calculator") != NULL);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_assistant.png") == 0);
    free(st.transcript);
    eran_win_destroy(w);
    printf("PASS C Assistant\n");
}

static void test_installer_and_guards(void) {
    char tmp[] = "/tmp/eran_inst_XXXXXX";
    make_tmpdir(tmp);
    char vda[256], part[300], holders[300], phold[340], selfd[256], path[420];
    snprintf(vda, sizeof(vda), "%s/vda", tmp);
    snprintf(part, sizeof(part), "%s/vda1", vda);
    snprintf(holders, sizeof(holders), "%s/holders", vda);
    snprintf(phold, sizeof(phold), "%s/holders", part);
    snprintf(selfd, sizeof(selfd), "%s/self", tmp);
    eran_mkdir_p(holders, 0755);
    eran_mkdir_p(phold, 0755);
    eran_mkdir_p(selfd, 0755);

    snprintf(path, sizeof(path), "%s/dev", vda);
    write_text_file(path, "252:0");
    snprintf(path, sizeof(path), "%s/dev", part);
    write_text_file(path, "252:1");
    snprintf(path, sizeof(path), "%s/partition", part);
    write_text_file(path, "1");
    snprintf(path, sizeof(path), "%s/size", vda);
    write_text_file(path, "2097152");
    snprintf(path, sizeof(path), "%s/ro", vda);
    write_text_file(path, "0");
    snprintf(path, sizeof(path), "%s/mountinfo", selfd);
    write_text_file(path, "24 22 252:10 / /other rw");
    snprintf(path, sizeof(path), "%s/swaps", tmp);
    write_text_file(path, "Filename Type Size Used Priority\n");

    char err[256] = {0};
    assert(eran_validate_target("/dev/vda", tmp, tmp, err, sizeof(err)) == 0);
    assert(eran_validate_target("/dev/vda1", tmp, tmp, err, sizeof(err)) != 0);
    assert(eran_validate_target("/dev/loop0", tmp, tmp, err, sizeof(err)) != 0);
    snprintf(path, sizeof(path), "%s/ro", vda);
    write_text_file(path, "1");
    assert(eran_validate_target("/dev/vda", tmp, tmp, err, sizeof(err)) != 0);
    write_text_file(path, "0");
    snprintf(path, sizeof(path), "%s/mountinfo", selfd);
    write_text_file(path, "24 22 252:1 / / rw");
    assert(eran_validate_target("/dev/vda", tmp, tmp, err, sizeof(err)) != 0);

    installer_state_t st;
    eran_win_t *w = installer_create_window(&st, ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    eran_win_render_now(w);
    assert(eran_win_save_png(w, "build/c_installer.png") == 0);
    int dc = st.disk_count;
    free(st.log_buf);
    pthread_mutex_destroy(&st.lock);
    eran_win_destroy(w);
    remove_tree(tmp);
    printf("PASS C Installer GUI & target guards (%d host block disk(s))\n", dc);
}

static void test_files_and_editor(void) {
    char tmp[] = "/tmp/eran_files_XXXXXX";
    make_tmpdir(tmp);
    const char *orig_home = getenv("HOME");
    setenv("HOME", tmp, 1);

    char sample[PATH_MAX], moved_target[PATH_MAX];
    snprintf(sample, sizeof(sample), "%s/hello.txt", tmp);
    write_text_file(sample, "Eran Afterglow\n");
    assert(move_to_trash(sample) == 0);
    assert(access(sample, F_OK) != 0);

    files_state_t st;
    eran_win_t *w = files_create_window(&st, "--trash", ERAN_WIN_OFFSCREEN);
    assert(w != NULL);
    assert(st.view == VIEW_TRASH && st.trash_len == 1);
    st.selected = 0;
    files_click(w, ID_RESTORE, 0, 0, 1, &st);
    assert(access(sample, F_OK) == 0 && st.trash_len == 0);

    files_free(&st);
    eran_win_destroy(w);

    /* Editor UTF-8 save test */
    snprintf(moved_target, sizeof(moved_target), "%s/note_utf8.txt", tmp);
    files_state_t est;
    eran_win_t *ew = files_create_window(&est, "--editor", ERAN_WIN_OFFSCREEN);
    assert(ew != NULL);
    editor_insert(&est, "Afterglow देवनागरी");
    assert(editor_save(&est, moved_target) == 1);
    char *saved = NULL;
    assert(eran_read_file_alloc(moved_target, &saved, NULL) == 0);
    assert(strcmp(saved, "Afterglow देवनागरी") == 0);
    free(saved);
    eran_win_render_now(ew);
    assert(eran_win_save_png(ew, "build/c_editor.png") == 0);
    files_free(&est);
    eran_win_destroy(ew);

    if (orig_home) setenv("HOME", orig_home, 1);
    remove_tree(tmp);
    printf("PASS C Files, Trash/Restore, and UTF-8 Editor\n");
}

static void test_desktop_and_cli(void) {
    char tmp[] = "/tmp/eran_desk_XXXXXX";
    make_tmpdir(tmp);
    const char *orig_home = getenv("HOME");
    setenv("HOME", tmp, 1);

    desktop_state_t st;
    desktop_init_common(&st, 0, 1);
    eran_callbacks_t cb = {.on_draw = draw_wall_canvas, .on_click = desktop_click, .on_key = desktop_key, .on_timer = desktop_timer, .user = &st};
    st.wall_win = eran_win_create("Preview", 1024, 768, 760, 540, ERAN_WIN_OFFSCREEN, &cb);
    assert(st.wall_win != NULL);
    int toggle = -1;
    for (int i = 0; i < st.app_count; i++) if (!strcmp(st.apps[i].exec_cmd, "@contrast")) toggle = i;
    assert(toggle >= 0);
    st.filtered_apps[0] = toggle; st.filtered_count = 1;
    eran_text_contrast_set(0);
    handle_action(&st, DID_CMD_BASE);
    assert(eran_text_contrast_get() == 1);
    char contrast[8];
    eran_cfg_get("contrast", contrast, sizeof(contrast), "0");
    assert(!strcmp(contrast, "1"));
    eran_text_contrast_set(0);
    on_posix_sig(SIGUSR1);
    desktop_sig(g_pending_sig, &st);
    assert(st.popup_kind == POPUP_COMMANDS);
    handle_action(&st, DID_EDGE_LEFT);
    assert(strcmp(st.edge, "Left") == 0);
    handle_action(&st, DID_SZ_LG);
    assert(st.dock_size == 56);
    handle_action(&st, DID_CLOCK_12);
    assert(strcmp(st.clock_mode, "12-hour") == 0);
    handle_action(&st, DID_OPEN_FOCUS);
    handle_action(&st, DID_FOCUS_TOGGLE);
    assert(st.focus_running == 1);
    desktop_timer(st.wall_win, &st);
    assert(st.focus_left == 1499);
    assert(apply_keyboard_layout(&st, "us,in") == 0);
    assert(apply_keyboard_layout(&st, "invalid") != 0);
    open_popup(&st, POPUP_SETTINGS, SET_APPEARANCE);
    eran_win_render_now(st.wall_win);
    assert(eran_win_save_png(st.wall_win, "build/c_desktop.png") == 0);
    desktop_free(&st);

    char out[4096];
    char *cli_calc[] = {"./native/eran-sys", "calc", "2^10+sqrt(144)", NULL};
    assert(eran_capture_cmd(cli_calc, out, sizeof(out)) == 0 && strcmp(out, "1036") == 0);
    char *cli_mem[] = {"./native/eran-sys", "mem", NULL};
    assert(eran_capture_cmd(cli_mem, out, sizeof(out)) == 0 && strstr(out, "RAM:") != NULL);

    if (orig_home) setenv("HOME", orig_home, 1);
    remove_tree(tmp);
    printf("PASS C Desktop (Settings, Dock, Focus, Keyboard, Preview) & eran-sys CLI\n");
}

int main(void) {
    eran_mkdir_p("build", 0755);
    test_calc();
    test_devmgr();
    test_taskmgr();
    test_photos();
    test_updater();
    test_assistant();
    test_installer_and_guards();
    test_files_and_editor();
    test_desktop_and_cli();
    return 0;
}
