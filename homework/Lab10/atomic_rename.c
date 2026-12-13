// OSTEP, chapter 39, section 39.7 (atomic_rename.c).
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    const char *buffer = "new version of foo.txt\n";
    int size = (int)strlen(buffer);

    int fd = open("foo.txt.tmp", O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    assert(fd > -1);
    int rc = (int)write(fd, buffer, size); // write out new version of file
    assert(rc == size);
    rc = fsync(fd);
    assert(rc == 0);
    rc = close(fd);
    assert(rc == 0);
    rc = rename("foo.txt.tmp", "foo.txt");
    assert(rc == 0);

    printf("updated foo.txt atomically (%d bytes)\n", size);
    return 0;
}
