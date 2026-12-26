extern int shared_total;
extern int shared_tentative;
extern const char *shared_names[];
extern int *shared_total_ptr;
int shared_add(int value);
int shared_hook(void);
__attribute__((visibility("hidden"))) int shared_hidden(int value);
