// sdk: 10.6
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <pthread.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static int made, gone;
struct Counted {
    int value;
    Counted() : value(++made) { if (made == 5) throw 5; }
    ~Counted() { ++gone; }
};

static void plain()
{
    char *volatile a = new char[100];
    memset(a, 1, 100);
    delete[] a;
    int *volatile b = new (std::nothrow) int(4);
    printf("nothrow %d", *b);
    operator delete(b, std::nothrow);
    char *volatile c = new (std::nothrow) char[50];
    printf(" array %d", c != NULL);
    operator delete[](c, std::nothrow);
    void *volatile none = operator new(0);
    printf(" empty %d", none != NULL);
    operator delete(none);
    operator delete(NULL);
    operator delete[](NULL);
    volatile size_t huge = 0xfffffff0u;
    printf(" too big %d %d", operator new(huge, std::nothrow) == NULL, operator new[](huge, std::nothrow) == NULL);
    try { operator new[](huge); printf(" kept\n"); } catch (std::bad_alloc &e) { printf(" thrown %d\n", e.what() != NULL); }
    try { delete[] new Counted[8]; } catch (int n) { printf("array of eight stops at %d, destroyed %d\n", n, gone); }
}

static int asked;
static void more_memory() { if (++asked == 3) std::set_new_handler(NULL); }
static void handler()
{
    std::new_handler old = std::set_new_handler(more_memory);
    volatile size_t huge = 0xfffffff0u;
    void *p = operator new(huge, std::nothrow);
    printf("handler before %d asked %d gave %d\n", old != NULL, asked, p != NULL);
}

static int tries;
struct Late { int n; Late() { if (++tries < 3) throw tries; usleep(2000); n = tries; } };
static Late &late() { static Late one; return one; }
static void *use(void *) { return (void *)(long)late().n; }
static void guards()
{
    for (int k = 0; k < 2; ++k) try { late(); } catch (int n) { printf("static failed %d ", n); }
    pthread_t threads[4];
    long sum = 0;
    for (int k = 0; k < 4; ++k) pthread_create(&threads[k], NULL, use, NULL);
    for (int k = 0; k < 4; ++k) { void *r; pthread_join(threads[k], &r); sum += (long)r; }
    printf("made once %d seen %ld\n", tries, sum);
}

struct Base { Base() { call(); } virtual ~Base() {} void call() { pure(); } virtual void pure() = 0; };
struct Child : Base { virtual void pure() {} };
static void finish() { printf("terminate called\n"); fflush(stdout); _exit(9); }
static void child(const char *name, void (*body)())
{
    fflush(stdout);
    pid_t pid = fork();
    if (!pid) { std::set_terminate(finish); body(); _exit(0); }
    int status = 0;
    waitpid(pid, &status, 0);
    printf("%s: exit %d signal %d\n", name, WIFEXITED(status) ? WEXITSTATUS(status) : -1, WIFSIGNALED(status) ? WTERMSIG(status) : 0);
}
static void aborted(int) { _exit(6); }
static void pure() { signal(SIGABRT, aborted); Child c; }
static void returns(int) { printf("handler returns\n"); }
static void ended() { signal(SIGABRT, aborted); abort(); }
static void ended_anyway() { signal(SIGABRT, returns); abort(); }
static void blocked() { signal(SIGABRT, aborted); sigset_t all; sigfillset(&all); sigprocmask(SIG_SETMASK, &all, NULL); abort(); }
static void uncaught() { throw 1; }
static void quiet() throw() { uncaught(); }

int main()
{
    setvbuf(stdout, NULL, _IONBF, 0);
    plain();
    handler();
    guards();
    child("pure virtual", pure);
    child("abort", ended);
    child("abort, blocked", blocked);
    child("abort, handler returns", ended_anyway);
    child("uncaught", uncaught);
    child("through throw()", quiet);
    return 0;
}
