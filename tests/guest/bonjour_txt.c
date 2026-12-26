// sdk: 10.6
#include <dns_sd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void bytes(const void *p, int n)
{
    const unsigned char *b = p;
    for (int k = 0; k < n; ++k) printf(b[k] > 32 && b[k] < 127 ? "%c" : "<%d>", b[k]);
    printf("\n");
}

static void record(const char *title, const TXTRecordRef *t)
{
    printf("%s %d: ", title, TXTRecordGetLength(t));
    bytes(TXTRecordGetBytesPtr(t), TXTRecordGetLength(t));
}

int main(void)
{
    TXTRecordRef t;
    char room[24];
    TXTRecordCreate(&t, 0, 0);
    record("empty", &t);
    printf("set %d", TXTRecordSetValue(&t, "players", 1, "4"));
    printf(" %d", TXTRecordSetValue(&t, "map", 6, "castle"));
    printf(" %d", TXTRecordSetValue(&t, "open", 0, 0));
    printf(" %d\n", TXTRecordSetValue(&t, "blank", 0, ""));
    record("four", &t);
    printf("again %d\n", TXTRecordSetValue(&t, "MAP", 3, "sea"));
    record("replaced", &t);
    printf("remove %d", TXTRecordRemoveValue(&t, "players"));
    printf(" %d\n", TXTRecordRemoveValue(&t, "players"));
    record("removed", &t);
    char longest[300];
    memset(longest, 'x', sizeof(longest));
    printf("wrong %d", TXTRecordSetValue(&t, "", 1, "a"));
    printf(" %d", TXTRecordSetValue(&t, "a=b", 1, "a"));
    printf(" %d", TXTRecordSetValue(&t, "tab\t", 1, "a"));
    printf(" %d", TXTRecordSetValue(&t, "k", 254, longest));
    printf(" %d", TXTRecordSetValue(&t, "k", 253, longest));
    printf(" %d", TXTRecordSetValue(&t, "k", 252, longest));
    printf(" %d", TXTRecordGetLength(&t));
    printf(" %d\n", TXTRecordRemoveValue(&t, "k"));

    const void *data = TXTRecordGetBytesPtr(&t);
    uint16_t length = TXTRecordGetLength(&t);
    printf("count %d contains %d %d %d %d\n", TXTRecordGetCount(length, data), TXTRecordContainsKey(length, data, "map"),
           TXTRecordContainsKey(length, data, "Open"), TXTRecordContainsKey(length, data, "ma"), TXTRecordContainsKey(length, data, ""));
    static const char *const names[] = {"map", "open", "blank", "none"};
    for (int k = 0; k < 4; ++k) {
        uint8_t size = 77;
        const char *value = TXTRecordGetValuePtr(length, data, names[k], &size);
        printf("value %s %d %d ", names[k], value != 0, size);
        bytes(value, value ? size : 0);
    }
    for (int k = 0; k < 5; ++k) {
        char key[8] = "unset";
        uint8_t size = 77;
        const void *value = (void *)1;
        int r = TXTRecordGetItemAtIndex(length, data, k, sizeof(key), key, &size, &value);
        printf("item %d: %d %s %d %d ", k, r, key, size, value ? value == (void *)1 ? 1 : 2 : 0);
        bytes(value, r || !value ? 0 : size);
    }
    char tiny[3] = "un";
    uint8_t size = 77;
    const void *value = 0;
    printf("small key %d %.3s\n", TXTRecordGetItemAtIndex(length, data, 0, sizeof(tiny), tiny, &size, &value), tiny);
    printf("empty record %d %d\n", TXTRecordGetCount(0, 0), TXTRecordGetCount(1, ""));
    static const char torn[] = "\5a=1\3b=2";
    printf("torn %d %d\n", TXTRecordGetCount(4, torn), TXTRecordGetCount(sizeof(torn) - 1, torn));
    TXTRecordDeallocate(&t);

    TXTRecordCreate(&t, sizeof(room), room);
    TXTRecordSetValue(&t, "one", 5, "12345");
    printf("own buffer %d\n", TXTRecordGetBytesPtr(&t) == room);
    TXTRecordSetValue(&t, "two", 9, "123456789");
    printf("own buffer %d\n", TXTRecordGetBytesPtr(&t) == room);
    TXTRecordSetValue(&t, "three", 9, "123456789");
    printf("own buffer %d\n", TXTRecordGetBytesPtr(&t) == room);
    record("grown", &t);
    TXTRecordDeallocate(&t);

    static const char *const parts[][3] = {
        {"My Game", "_game._tcp", "local"}, {"My Game", "_game._tcp.", "local."}, {"dots. and \\ here", "_game._udp", "example.com."},
        {0, "_game._tcp", "local"}, {"", "_game._tcp", "local"}, {"caf\303\251 \001", "_g._tcp", "local"}, {"a", "game", "local"},
        {"a", "_game", "local"}, {"a", "_game._sctp", "local"}, {"a", "_game._tcp", ""}, {"a", "_game._tcp", 0}, {"a", "", "local"},
    };
    for (int k = 0; k < (int)(sizeof(parts) / sizeof(parts[0])); ++k) {
        char full[kDNSServiceMaxDomainName] = "untouched";
        int r = DNSServiceConstructFullName(full, parts[k][0], parts[k][1], parts[k][2]);
        printf("name %d ", r);
        bytes(full, (int)strlen(full));
    }
    uint32_t version = 0, room_for = sizeof(version);
    int r = DNSServiceGetProperty(kDNSServiceProperty_DaemonVersion, &version, &room_for);
    printf("property %d %d %d\n", r, version > 1000000, (int)room_for);
    return 0;
}
