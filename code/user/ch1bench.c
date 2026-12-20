#include <ulib.h>
#include <stdio.h>

// A long job in front of a short job; the third has the highest priority.
int main(void) {
    const int len[] = {12, 2, 6, 4};
    const int weight[] = {1, 2, 4, 3};
    int pid[4], arrival_tick[4], status;
    assert(ch1_fork(0, 1) < 0);
    unsigned start = gettime_msec();
    for (int i = 0; i < 4; i++) {
        arrival_tick[i] = (gettime_msec() - start) / 10;
        pid[i] = ch1_fork(len[i], weight[i]);
        assert(pid[i] >= 0);
        if (!pid[i]) {
            int first = (gettime_msec() - start) / 10;
            while (ch1_ticks() < len[i]) {
                for (volatile int k = 0; k < 500; k++) { }
            }
            int finish = (gettime_msec() - start) / 10;
            exit(first * 10000 + finish);
        }
    }
    for (int i = 0; i < 4; i++) {
        assert(waitpid(pid[i], &status) == 0 && status >= 0);
        cprintf("CH1 job=%d service=%d arrival=%d first=%d finish=%d\n",
                i+1, len[i], arrival_tick[i], status / 10000, status % 10000);
    }
    // A running task creates a more urgent, shorter child after two ticks.
    // Both use their own CPU service counters. The parent waits only at the end.
    int longpid = ch1_fork(12, 1);
    assert(longpid >= 0);
    if (longpid == 0) {
        unsigned base = gettime_msec();
        while (ch1_ticks() < 2) { }
        int arrival = (gettime_msec() - base) / 10;
        int shortpid = ch1_fork(2, 5);
        assert(shortpid >= 0);
        if (shortpid == 0) {
            int first = (gettime_msec() - base) / 10;
            while (ch1_ticks() < 2) { }
            exit(first * 10000 + (gettime_msec() - base) / 10);
        }
        while (ch1_ticks() < 12) { }
        int end = (gettime_msec() - base) / 10;
        int code;
        assert(waitpid(shortpid, &code) == 0 && code >= 0);
        cprintf("LATE arrival=%d first=%d finish=%d long_end=%d\n",
                arrival, code / 10000, code % 10000, end);
        exit(0);
    }
    assert(waitpid(longpid, &status) == 0 && status == 0);
    cprintf("ch1bench pass.\n");
    return 0;
}
