// OSTEP, chapter 39, sections 39.3 & 39.6 (fsync_write.c).
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    const char *buffer = "hello\n";
    int size = (int)strlen(buffer);

    int fd = open("foo", O_CREAT | O_WRONLY | O_TRUNC, S_IRUSR | S_IWUSR);
    assert(fd > -1);
    int rc = (int)write(fd, buffer, size);
    assert(rc == size);
    rc = fsync(fd);
    assert(rc == 0);
    close(fd);

    printf("open fd = %d, wrote %d bytes to foo, fsync rc = %d\n", fd, size, rc);
    return 0;
}
