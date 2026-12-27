// sdk: 10.6
#include <arpa/inet.h>
#include <ctype.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void show(const char *what, const char *name, struct hostent *h)
{
    struct ifaddrs *all, *i;
    int known = 0, count = 0;
    getifaddrs(&all);
    for (; h && h->h_addr_list[count]; ++count) {
        for (i = all; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
            if (!memcmp(&((struct sockaddr_in *)i->ifa_addr)->sin_addr, h->h_addr_list[count], 4)) break;
        }
        known += i != NULL;
    }
    freeifaddrs(all);
    printf("%s: name %d, type %d, length %d, addresses %d, all of them mine %d, aliases %d\n", what,
           h && !strcasecmp(h->h_name, name), h ? h->h_addrtype : 0, h ? h->h_length : 0, count > 0, known == count,
           h && h->h_aliases[0]);
}

int main(void)
{
    char name[256], upper[256];
    gethostname(name, sizeof(name));
    for (int k = 0; k < 256; ++k) upper[k] = (char)toupper((unsigned char)name[k]);
    show("gethostbyname", name, gethostbyname(name));
    show("capital letters", name, gethostbyname(upper));
    show("gethostbyname2", name, gethostbyname2(name, AF_INET));
    return 0;
}
