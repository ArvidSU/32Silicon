// sdk: 10.6
#include <locale.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xlocale.h>

static char order[256];

static int compare(const void *a, const void *b)
{
    return strcmp(a, b);
}

static void walk(const void *node, VISIT visit, int depth)
{
    if (visit == postorder || visit == leaf) {
        strcat(order, *(char *const *)node);
        strcat(order, " ");
    }
}

static const char *walked(void *root)
{
    order[0] = '\0';
    twalk(root, walk);
    return order;
}

int main(void)
{
    void *root = NULL;
    const char *words[] = {"m", "c", "x", "a", "e", "z"};
    for (int k = 0; k < 6; ++k) tsearch(words[k], &root, compare);
    char again[] = "e";
    void *found = tsearch(again, &root, compare);
    printf("duplicate keeps the first key %d\n", found && *(char **)found == words[4]);
    printf("find e %d q %d\n", tfind("e", &root, compare) != NULL, tfind("q", &root, compare) != NULL);
    printf("in order %s\n", walked(root));
    printf("delete c %d missing %d\n", tdelete("c", &root, compare) != NULL, tdelete("q", &root, compare) != NULL);
    printf("after c %s find c %d\n", walked(root), tfind("c", &root, compare) != NULL);
    printf("delete root %d\n", tdelete("m", &root, compare) != NULL);
    printf("after m %s\n", walked(root));
    printf("null root %d\n", tsearch("k", NULL, compare) != NULL);

    setlocale(LC_ALL, "C");
    printf("thread uses global %d, messages %s\n", uselocale(NULL) == LC_GLOBAL_LOCALE,
           querylocale(LC_MESSAGES_MASK, LC_GLOBAL_LOCALE));
    locale_t utf8 = newlocale(LC_CTYPE_MASK, "en_US.UTF-8", NULL);
    printf("new %d ctype %s numeric %s\n", utf8 != NULL, querylocale(LC_CTYPE_MASK, utf8),
           querylocale(LC_NUMERIC_MASK, utf8));
    locale_t previous = uselocale(utf8);
    printf("previous global %d now %d ctype %s\n", previous == LC_GLOBAL_LOCALE, uselocale(NULL) == utf8,
           querylocale(LC_CTYPE_MASK, uselocale(NULL)));
    locale_t copy = duplocale(utf8);
    printf("copy %d ctype %s\n", copy != NULL && copy != utf8, querylocale(LC_CTYPE_MASK, copy));
    uselocale(LC_GLOBAL_LOCALE);
    printf("back to global %d\n", uselocale(NULL) == LC_GLOBAL_LOCALE);
    printf("free %d %d\n", freelocale(copy), freelocale(utf8));
    return 0;
}
