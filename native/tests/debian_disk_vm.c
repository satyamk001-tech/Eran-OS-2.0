#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <errno.h>
#include <sys/resource.h>

#define DIR "build/di-test/"
#define DI "build/trixie/di/"
#define ISO "dist/Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso"
#define TOOL DIR "tools/usr/"
#define PLUGIN TOOL "lib/x86_64-linux-gnu/nbdkit/plugins/nbdkit-memory-plugin.so"
static volatile sig_atomic_t stop;
static void cancel(int sig) { stop = sig; }
static int contains(const char *path, const char *word) {
    FILE *fp = fopen(path,"r");
    if (!fp) return 0;
    char buf[2048];
    int seen = 0;
    while (fgets(buf,sizeof(buf),fp)) if (strstr(buf,word)) { seen=1; break; }
    fclose(fp);
    return seen;
}
static int run_guest(const char *drive, int install) {
    const char *log = install ? DIR "install.log" : DIR "reboot.log";
    char serial[256];
    snprintf(serial,sizeof(serial),"stdio,id=console,signal=off,logfile=%s",log);
    FILE *fp=fopen(log,"w");
    if (!fp) return 1;
    fclose(fp);
    const char *args[52]={"qemu-system-x86_64","-accel","tcg","-cpu","Nehalem","-smp","2",
        "-m","896","-no-reboot","-display","none","-monitor","none",
        "-chardev",serial,"-serial","chardev:console","-drive",drive,
        "-drive","if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive","if=pflash,format=raw,file=" DIR "vars.fd",NULL};
    if (install) {
        const char *extra[]={
          "-nic","user,restrict=on,model=virtio-net-pci",
          "-device","virtio-scsi-pci,id=scsi0",
          "-drive","if=none,id=cd,media=cdrom,readonly=on,file=" ISO,
          "-device","scsi-cd,drive=cd,bus=scsi0.0",
          "-kernel",DI "vmlinuz","-initrd",DIR "private-initrd",
          "-append","auto=true priority=critical DEBIAN_FRONTEND=text noapic console=ttyS0,115200 --- console=ttyS0,115200 noapic",NULL};
        size_t n=0;
        while (args[n]) n++;
        memcpy(args+n,extra,sizeof(extra));
    } else {
        const char *extra[]={"-nic","none",NULL};
        size_t n=0;
        while (args[n]) n++;
        memcpy(args+n,extra,sizeof(extra));
    }
    pid_t pid=fork();
    if (!pid) { execvp(args[0],(char *const *)args); _exit(127); }
    if (pid<0) return 1;
    int status=0, done=0;
    for (int sec=0; !stop && sec<(install?3600:600); sec++) {
        pid_t p=waitpid(pid,&status,WNOHANG);
        if (p==pid) { done=1; break; }
        if (!install && contains(log,"ERAN_DISK_VERIFIED")) break;
        sleep(1);
    }
    if (!done) { kill(pid,SIGTERM); while(waitpid(pid,&status,0)<0 && errno==EINTR) {} }
    if (stop || (install && (!done || !WIFEXITED(status) || WEXITSTATUS(status)))) return 1;
    if (install) return !contains(log,"ERAN_DI_TARGET_READY");
    return !contains(log,"ERAN_DISK_VERIFIED") || !contains(log,"/dev/vda") ||
           !contains(log,"uid=1000(testuser)") || !contains(log,"cap_sys_nice");
}
/* No disk argument or existing export is ever accepted. */
int main(int argc,char **argv) {
    (void)argv;
    if (argc!=1 || geteuid()==0) return 2;
    char tmp[]="/tmp/eran-nbd.XXXXXXXX",sock[128],drive[256];
    if (!mkdtemp(tmp)) return 1;
    snprintf(sock,sizeof(sock),"%s/disk.sock",tmp);
    snprintf(drive,sizeof(drive),"file=nbd:unix:%s,format=raw,if=virtio",sock);
    signal(SIGTERM,cancel); signal(SIGINT,cancel);
    pid_t server=fork();
    if (server==0) {
        struct rlimit cap={1750UL<<20,1750UL<<20};
        if (setrlimit(RLIMIT_AS,&cap)) _exit(2);
        execl(TOOL "bin/nbdkit","nbdkit","--exit-with-parent","-f","-t","2","-U",sock,
              PLUGIN,"10G","allocator=zstd",(char*)NULL);
        _exit(127);
    }
    if (server<0) { rmdir(tmp);return 1; }
    int result=1;
    struct stat sb;
    for(int i=0;i<100 && !stop;i++) {
        if(!lstat(sock,&sb) && S_ISSOCK(sb.st_mode)) {
            if(!run_guest(drive,1)) {
                fprintf(stderr,"Installer finished. Booting without installation media.\n");
                result=run_guest(drive,0);
            }
            break;
        }
        nanosleep(&(struct timespec){.tv_nsec=50000000},NULL);
    }
    kill(server,SIGTERM);
    while(waitpid(server,NULL,0)<0 && errno==EINTR) {}
    unlink(sock); rmdir(tmp);
    fprintf(stderr,"%s Debian install and disk-only reboot\n",result?"FAIL":"PASS");
    return result;
}
