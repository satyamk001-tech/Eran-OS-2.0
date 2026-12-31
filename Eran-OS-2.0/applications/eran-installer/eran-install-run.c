#include <unistd.h>
#include <sys/types.h>
#include <grp.h>

/* Live image only. Do not inherit caller-controlled interpreter or Qt paths. */
int main(void) {
    if (getuid() != 0 && getuid() != 1000) return 1;
    if (setgroups(0, NULL) || setgid(0) || setuid(0) || chdir("/")) return 1;
    char *const args[] = {
        "/usr/bin/python3", "-I",
        "/usr/share/eran/applications/eran-installer/installer.py", NULL
    };
    char *const env[] = {
        "PATH=/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/root", "LANG=C.UTF-8",
        "DISPLAY=:0", "XAUTHORITY=/run/user/1000/auth",
        "FONTCONFIG_FILE=/etc/fonts.conf", NULL
    };
    execve(args[0], args, env);
    return 1;
}
