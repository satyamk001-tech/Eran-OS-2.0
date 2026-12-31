#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <unistd.h>

/* Installed without setuid. Polkit must authorize this fixed operation.
 * Never forward the GUI's arguments, environment or working directory. */
int main(int argc, char **argv) {
    (void)argv;
    if (argc != 1 || getuid() != 0 || geteuid() != 0) {
        fputs("Requires administrator authorization and no arguments.\n", stderr);
        return 2;
    }
    if (access("/run/live/medium", F_OK) == 0 || chdir("/") != 0) return 3;
    char *const args[] = {"apt-get", "-o", "APT::Update::Error-Mode=any", "update", NULL};
    char *const env[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/root", "LANG=C", NULL};
    execve("/usr/bin/apt-get", args, env);
    perror("apt-get");
    return 1;
}
