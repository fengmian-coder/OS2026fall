#ifndef UCORE_CHALLENGE_H
#define UCORE_CHALLENGE_H
#include <sched.h>
extern struct sched_class fifo_class, sjf_class, hrrn_class, priority_class;
extern struct sched_class srtf_class, preprio_class;
#endif
