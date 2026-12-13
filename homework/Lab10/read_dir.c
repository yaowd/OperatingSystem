// OSTEP, chapter 39, section 39.11 (read_dir.c).
#include <assert.h>
#include <dirent.h>
#include <stdio.h>

int main(int argc, char *argv[]) {
    const char *target = (argc > 1) ? argv[1] : ".";
    DIR *dp = opendir(target);
    assert(dp != NULL);
    struct dirent *d;
    while ((d = readdir(dp)) != NULL) {
        printf("%lu %s\n", (unsigned long)d->d_ino, d->d_name);
    }
    closedir(dp);
    return 0;
}
