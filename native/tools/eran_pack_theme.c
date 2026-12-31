#define _POSIX_C_SOURCE 200809L

#include "eran_sha256.h"

#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    const char *asset;
    const char *aliases;
} icon_map_t;

static const icon_map_t ICON_ALIASES[] = {
    {"grid", "view-app-grid xfce4-appfinder system-run"},
    {"files", "Thunar thunar org.xfce.thunar system-file-manager org.gnome.Nautilus"},
    {"web", "firefox firefox-esr chromium web-browser org.mozilla.firefox"},
    {"photos", "ristretto org.xfce.ristretto org.gnome.Loupe"},
    {"calendar", "org.gnome.Calendar x-office-calendar"},
    {"terminal", "xfce4-terminal org.xfce.terminal utilities-terminal org.gnome.Terminal"},
    {"editor", "mousepad org.xfce.mousepad org.gnome.TextEditor accessories-text-editor"},
    {"music", "vlc org.videolan.VLC multimedia-player"},
    {"settings", "org.gnome.Settings xfce4-settings-manager preferences-system"},
    {"notes", "xfce4-notes accessories-notes"},
    {"calc", "qalculate-gtk qalculate org.gnome.Calculator accessories-calculator"},
    {"archive", "file-roller org.gnome.FileRoller"},
    {"pdf", "evince org.gnome.Evince"},
    {"store", "synaptic org.gnome.Software system-software-install"},
    {"monitor", "xfce4-taskmanager utilities-system-monitor org.gnome.SystemMonitor"},
    {"radio", "nm-connection-editor preferences-system-network"},
    {"audio", "pavucontrol multimedia-volume-control"},
    {"focus", "org.gnome.clocks"},
    {"eran", "eran-desktop"},
    {"generic", "application-x-executable"},
};

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    char buf[16384];
    size_t n;
    int err = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            err = 1;
            break;
        }
    }
    if (ferror(in)) err = 1;
    fclose(in);
    if (fclose(out) != 0) err = 1;
    return err ? -1 : 0;
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage: %s <icons-dir> [assets-dir]\n", argv[0]);
        return 2;
    }

    char assets_dir[PATH_MAX];
    if (argc == 3) {
        snprintf(assets_dir, sizeof(assets_dir), "%s", argv[2]);
    } else {
        snprintf(assets_dir, sizeof(assets_dir), "desktop/assets");
    }

    char theme_dir[PATH_MAX + 64], apps_dir[PATH_MAX + 128], index_path[PATH_MAX + 128];
    snprintf(theme_dir, sizeof(theme_dir), "%s/Eran-StreetPop", argv[1]);
    snprintf(apps_dir, sizeof(apps_dir), "%s/scalable/apps", theme_dir);
    if (eran_mkdir_p(apps_dir, 0755) != 0) {
        perror("eran-pack-theme: mkdir");
        return 1;
    }

    snprintf(index_path, sizeof(index_path), "%s/index.theme", theme_dir);
    FILE *fp = fopen(index_path, "w");
    if (!fp) {
        perror("eran-pack-theme: index.theme");
        return 1;
    }
    fputs("[Icon Theme]\n"
          "Name=Eran Street Pop\n"
          "Comment=Afterglow application icons\n"
          "Inherits=Papirus-Dark,Adwaita,hicolor\n"
          "Directories=scalable/apps\n\n"
          "[scalable/apps]\n"
          "Size=64\n"
          "MinSize=12\n"
          "MaxSize=512\n"
          "Type=Scalable\n"
          "Context=Applications\n",
          fp);
    if (fclose(fp) != 0) return 1;

    for (size_t i = 0; i < sizeof(ICON_ALIASES) / sizeof(ICON_ALIASES[0]); i++) {
        char src[PATH_MAX + 64];
        snprintf(src, sizeof(src), "%s/%s.svg", assets_dir, ICON_ALIASES[i].asset);

        char dst[PATH_MAX + 256];
        snprintf(dst, sizeof(dst), "%s/eran-%s.svg", apps_dir, ICON_ALIASES[i].asset);
        if (copy_file(src, dst) != 0) {
            fprintf(stderr, "eran-pack-theme: failed copying %s -> %s\n", src, dst);
            return 1;
        }

        char buf[512];
        snprintf(buf, sizeof(buf), "%s", ICON_ALIASES[i].aliases);
        char *save = NULL;
        for (char *tok = strtok_r(buf, " ", &save); tok; tok = strtok_r(NULL, " ", &save)) {
            snprintf(dst, sizeof(dst), "%s/%s.svg", apps_dir, tok);
            if (copy_file(src, dst) != 0) {
                fprintf(stderr, "eran-pack-theme: failed copying %s -> %s\n", src, dst);
                return 1;
            }
        }
    }

    return 0;
}
