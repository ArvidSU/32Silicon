#include <stdio.h>
#include <string.h>

int main(void)
{
    char text[64] = "^1^Initializing Opengl...";
    strcpy(text, text + 3);
    printf("%s\n", text);
    char more[64] = "abc^2def^3ghi";
    char *p;
    while ((p = strchr(more, '^')) != NULL) strcpy(p, p + 2);
    printf("%s\n", more);
    char cat[64] = "hello";
    strcat(cat, " world");
    printf("%s\n", cat);
    int end = (int)(stpcpy(cat, "xy") - cat);
    printf("%s %d\n", cat, end);
    return 0;
}
