#include "kernel/types.h"
#include "user/user.h"

#define MAX_THREADS 8
#define STACK_SIZE 8192

struct context {
  uint64 ra;
  uint64 sp;
  uint64 s[12];
};

enum thread_state { T_UNUSED, T_RUNNABLE, T_RUNNING, T_ZOMBIE };

struct thread {
  enum thread_state state;
  struct context context;
  void *stack;
  void (*fn)(void *);
  void *arg;
};

static struct thread threads[MAX_THREADS];
static int current;
static int initialized;

extern void thread_switch(struct context *, struct context *);

static void
thread_bootstrap(void)
{
  void (*fn)(void *) = threads[current].fn;
  void *arg = threads[current].arg;
  fn(arg);
  thread_exit();
}

void
thread_init(void)
{
  if (initialized)
    return;
  memset(threads, 0, sizeof(threads));
  threads[0].state = T_RUNNING;
  current = 0;
  initialized = 1;
}

int
thread_create(void (*fn)(void *), void *arg)
{
  if (!initialized)
    thread_init();
  for (int tid = 1; tid < MAX_THREADS; tid++) {
    if (threads[tid].state != T_UNUSED)
      continue;
    void *stack = malloc(STACK_SIZE);
    if (stack == 0)
      return -1;
    threads[tid].state = T_RUNNABLE;
    threads[tid].stack = stack;
    threads[tid].fn = fn;
    threads[tid].arg = arg;
    memset(&threads[tid].context, 0, sizeof(threads[tid].context));
    threads[tid].context.ra = (uint64)thread_bootstrap;
    threads[tid].context.sp = ((uint64)stack + STACK_SIZE) & ~((uint64)15);
    return tid;
  }
  return -1;
}

void
thread_yield(void)
{
  if (!initialized)
    thread_init();
  int old = current;
  int next = -1;
  for (int off = 1; off < MAX_THREADS; off++) {
    int tid = (old + off) % MAX_THREADS;
    if (threads[tid].state == T_RUNNABLE) {
      next = tid;
      break;
    }
  }
  if (next < 0)
    return;
  threads[old].state = T_RUNNABLE;
  threads[next].state = T_RUNNING;
  current = next;
  thread_switch(&threads[old].context, &threads[next].context);
}

void
thread_exit(void)
{
  int old = current;
  if (old == 0)
    exit(0);
  threads[old].state = T_ZOMBIE;
  for (int off = 1; off <= MAX_THREADS; off++) {
    int tid = (old + off) % MAX_THREADS;
    if (threads[tid].state == T_RUNNABLE) {
      threads[tid].state = T_RUNNING;
      current = tid;
      thread_switch(&threads[old].context, &threads[tid].context);
      exit(0);
    }
  }
  exit(0);
}

int
thread_join(int tid)
{
  if (!initialized || tid < 0 || tid >= MAX_THREADS || tid == current ||
      threads[tid].state == T_UNUSED)
    return -1;
  while (threads[tid].state != T_ZOMBIE)
    thread_yield();
  free(threads[tid].stack);
  memset(&threads[tid], 0, sizeof(threads[tid]));
  return 0;
}

int
thread_self(void)
{
  return current;
}

void
mutex_lock(struct mutex *m)
{
  while (__sync_lock_test_and_set(&m->locked, 1))
    thread_yield();
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}
