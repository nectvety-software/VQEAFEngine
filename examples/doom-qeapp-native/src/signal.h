#ifndef NOVA_DOOM_SIGNAL_H
#define NOVA_DOOM_SIGNAL_H
typedef void (*sighandler_t)(int);
#define SIGINT 2
#define SIGTERM 15
#define SIG_DFL ((sighandler_t)0)
sighandler_t signal(int sig, sighandler_t handler);
int raise(int sig);
#endif
