#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <firmware> [command...]\n", argc > 0 ? argv[0] : "eran-monitor");
        return 2;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (snprintf(addr.sun_path, sizeof(addr.sun_path), "build/%s.sock", argv[1]) >= (int)sizeof(addr.sun_path)) {
        fprintf(stderr, "Socket path too long\n");
        close(fd);
        return 1;
    }

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("connect");
        close(fd);
        return 1;
    }

    struct timespec ts = {0, 400000000L};
    for (int i = 2; i < argc; i++) {
        size_t len = strlen(argv[i]);
        if (write(fd, argv[i], len) != (ssize_t)len || write(fd, "\n", 1) != 1) {
            perror("write");
            close(fd);
            return 1;
        }
        nanosleep(&ts, NULL);
    }

    close(fd);
    return 0;
}
