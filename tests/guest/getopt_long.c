// sdk: 10.6
#include <getopt.h>
#include <stdio.h>
#include <string.h>
#include <stringlist.h>
#include <stdlib.h>

static int verbose, seen;

static const struct option options[] = {
    {"verbose", no_argument, &verbose, 7},
    {"quiet", no_argument, &verbose, -1},
    {"width", required_argument, 0, 'w'},
    {"height", required_argument, 0, 'h'},
    {"windowed", optional_argument, 0, 'W'},
    {"help", no_argument, 0, '?' + 256},
    {0, 0, 0, 0},
};

static void parse(const char *title, int argc, const char *const *args, const char *letters, int only)
{
    char *argv[16];
    for (int k = 0; k < argc; ++k) argv[k] = (char *)args[k];
    argv[argc] = 0;
    printf("%s:\n", title);
    opterr = 0, optind = 1, optreset = 1, verbose = 0, optopt = 0;
    for (;;) {
        int index = -1;
        optarg = 0;
        int r = only ? getopt_long_only(argc, argv, letters, options, &index) : getopt_long(argc, argv, letters, options, &index);
        if (r == -1) break;
        ++seen;
        printf("  %d index %d arg %s opt %d", r, index, optarg ? optarg : "none", r == '?' || r == ':' ? optopt : 0);
        printf(" next %d verbose %d\n", optind, verbose);
    }
    printf("  rest from %d:", optind);
    for (int k = optind; k < argc; ++k) printf(" %s", argv[k]);
    printf("\n  order:");
    for (int k = 0; k < argc; ++k) printf(" %s", argv[k]);
    printf("\n");
}

#define PARSE(title, letters, only, ...) \
    do { \
        static const char *const args[] = {"game", __VA_ARGS__}; \
        parse(title, sizeof(args) / sizeof(args[0]), args, letters, only); \
    } while (0)

int main(void)
{
    PARSE("long", "w:h:v", 0, "--width", "640", "--height=480", "--verbose", "map1", "--windowed=yes", "--windowed", "map2", "-w", "800", "-v");
    PARSE("shortened", "", 0, "--wid=1", "--he", "2", "--win", "--w=3", "--q");
    PARSE("wrong", "w:", 0, "--none", "--width", "-x", "--verbose=3", "-w");
    PARSE("colon", ":w:", 0, "--none", "--width");
    PARSE("missing letter argument", ":w:", 0, "-w");
    PARSE("stops at the first word", "+w:", 0, "-w1", "one", "-w2");
    PARSE("words in order", "-w:", 0, "one", "-w2", "two", "--", "three", "-w4");
    PARSE("end of options", "w:", 0, "one", "--verbose", "--", "--width", "two");
    PARSE("one dash", "w:h:v", 1, "-width", "640", "-height=480", "-verbose", "-w", "5", "-v", "-none", "file");
    PARSE("one dash is a word", "w:", 0, "-", "-w", "3", "last");

    StringList *list = sl_init();
    printf("list %d %d %d\n", list->sl_str != 0, (int)list->sl_max, (int)list->sl_cur);
    char *words[] = {"alpha", "beta", "gamma"};
    for (int k = 0; k < 45; ++k)
        if (sl_add(list, k < 3 ? words[k] : "more")) printf("add failed\n");
    printf("list %d %d\n", (int)list->sl_max, (int)list->sl_cur);
    char key[] = "beta";
    printf("find %d %d\n", sl_find(list, key) == words[1], sl_find(list, "delta") == 0);
    sl_free(list, 0);
    printf("words %s %s\n", words[0], words[1]);
    list = sl_init();
    sl_add(list, strdup("own"));
    printf("own %s\n", list->sl_str[0]);
    sl_free(list, 1);
    sl_free(0, 1);
    printf("seen %d\n", seen);
    return 0;
}
