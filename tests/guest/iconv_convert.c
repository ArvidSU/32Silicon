#include <errno.h>
#include <iconv.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    iconv_t cd = iconv_open("UCS-2LE", "UTF-8");
    printf("open: %s\n", cd == (iconv_t)-1 ? "failed" : "ok");
    char input[] = "h\xc3\xa9llo";
    unsigned char output[32];
    memset(output, 0xee, sizeof(output));
    char *in = input, *out = (char *)output;
    size_t in_left = strlen(input), out_left = sizeof(output);
    size_t r = iconv(cd, &in, &in_left, &out, &out_left);
    printf("convert: %d in %d left %d out %d left %d\n", (int)r, (int)(in - input), (int)in_left,
           (int)(out - (char *)output), (int)out_left);
    for (int k = 0; k < 10; ++k) printf("%02x", output[k]);
    printf(" %02x\n", output[10]);
    in = input;
    in_left = strlen(input);
    out = (char *)output;
    out_left = 4;
    r = iconv(cd, &in, &in_left, &out, &out_left);
    printf("short: %d errno E2BIG %d in %d left %d\n", (int)r, errno == E2BIG, (int)(in - input), (int)in_left);
    r = iconv(cd, NULL, NULL, NULL, NULL);
    printf("reset: %d\n", (int)r);
    printf("close: %d\n", iconv_close(cd));
    printf("bad open: %s\n", iconv_open("NOT-A-CHARSET", "UTF-8") == (iconv_t)-1 ? "failed" : "ok");
    return 0;
}
