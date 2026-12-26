extern int demo_counter;
extern const char *demo_label;
int demo_ctor_ran(void);
int demo_apply(int which, int a, int b);
int demo_call(int (*fn)(int), int x);
const char *demo_name(void);
unsigned long long demo_div(unsigned long long a, unsigned long long b);
void demo_print(const char *what);
