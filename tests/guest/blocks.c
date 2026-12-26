#include <Block.h>
#include <stdio.h>

typedef int (^counter_t)(void);

static counter_t make_counter(int start)
{
    __block int value = start;
    counter_t stack = ^{ return value++; };
    return Block_copy(stack);
}

int main(void)
{
    counter_t a = make_counter(10), b = make_counter(100);
    printf("a: %d %d %d\n", a(), a(), a());
    printf("b: %d %d\n", b(), b());
    counter_t again = Block_copy(a);
    printf("copy shares state: %d %d, same block %d\n", again(), a(), again == a);
    Block_release(again);
    printf("after one release: %d\n", a());
    int captured = 7;
    int (^add)(int) = ^(int x) { return x + captured; };
    int (^heap)(int) = Block_copy(add);
    captured = 1000;
    printf("captured by value: %d %d\n", add(1), heap(2));
    int (^nested)(void) = Block_copy(^{ return a() + heap(0); });
    printf("nested: %d\n", nested());
    Block_release(nested);
    Block_release(heap);
    Block_release(a);
    Block_release(b);
    static int (^global)(void) = ^{ return 5; };
    printf("global: %d, copy is same %d\n", global(), Block_copy(global) == global);
    return 0;
}
