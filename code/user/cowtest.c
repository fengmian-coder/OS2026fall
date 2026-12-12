#include <error.h>
#include <stdio.h>
#include <ulib.h>

static volatile int data[1024] __attribute__((aligned(4096)));
static int status_slot __attribute__((aligned(4096)));

int main(void)
{
    data[0] = 41;
    status_slot = -1;

    int writer = fork();
    assert(writer >= 0);
    if (writer == 0) {
        assert(data[0] == 41);
        data[0] = 42;
        assert(data[0] == 42);
        exit(23);
    }

    int observer = fork();
    assert(observer >= 0);
    if (observer == 0) {
        for (int i = 0; i < 8; i++) {
            yield();
            assert(data[0] == 41);
            assert(*(volatile int *)&status_slot == -1);
        }
        exit(0);
    }

    // A kernel write to a COW page must be private to this process as well.
    assert(waitpid(writer, &status_slot) == 0);
    assert(status_slot == 23 && data[0] == 41);
    data[0] = 43;
    assert(waitpid(observer, NULL) == 0);

    int reader = fork();
    assert(reader >= 0);
    if (reader == 0) {
        assert(data[0] == 43);
        // A genuine read-only text page must remain protected.
        *(volatile unsigned char *)(uintptr_t)&main = 0;
        panic("write to read-only text unexpectedly succeeded");
    }
    assert(waitpid(reader, &status_slot) == 0 && status_slot == -E_KILLED);
    data[0] = 44;
    assert(data[0] == 44);
    cprintf("cowtest pass.\n");
    return 0;
}
