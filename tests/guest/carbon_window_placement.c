/* A window is made where the program asks for it, also when that is on no screen: its structure is around its content. */
#include <stdio.h>

extern int CreateNewWindow(unsigned cls, unsigned attributes, const short *bounds, void **window);
extern int GetWindowBounds(void *window, unsigned short region, short *bounds);

int main(void)
{
    static const short at[][2] = {{100, 120}, {100, 9000}, {100, -9000}, {5000, 120}, {5000, 9000}};
    for (int k = 0; k < 5; ++k) {
        short bounds[4] = {at[k][0], at[k][1], (short)(at[k][0] + 240), (short)(at[k][1] + 320)}, s[4], c[4];
        void *window = NULL;
        int err = CreateNewWindow(6, 0, bounds, &window);
        GetWindowBounds(window, 32, s);
        GetWindowBounds(window, 33, c);
        printf("window %d, content at %d,%d, inside the structure %d\n", err, c[1], c[0],
               s[0] <= c[0] && s[1] <= c[1] && s[2] >= c[2] && s[3] >= c[3]);
    }
    return 0;
}
