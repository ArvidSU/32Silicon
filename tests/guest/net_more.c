// sdk: 10.6
#include <sys/types.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/ip6.h>
#include <rpc/rpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

enum { HOPOPTS_RFC_3542 = 49 };

int main(void)
{
    struct addrinfo hints, *result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    int r = getaddrinfo("127.0.0.1", "80", &hints, &result);
    struct sockaddr_in *in = result ? (struct sockaddr_in *)result->ai_addr : NULL;
    printf("getaddrinfo v4: %d family %d socktype %d len %d port %d addr %s next %d\n", r, result->ai_family,
           result->ai_socktype, result->ai_addrlen, ntohs(in->sin_port), inet_ntoa(in->sin_addr), result->ai_next != NULL);
    freeaddrinfo(result);
    hints.ai_family = AF_INET6;
    hints.ai_flags = AI_NUMERICHOST | AI_CANONNAME;
    r = getaddrinfo("::1", "8080", &hints, &result);
    char text[64];
    struct sockaddr_in6 *in6 = (struct sockaddr_in6 *)result->ai_addr;
    inet_ntop(AF_INET6, &in6->sin6_addr, text, sizeof(text));
    printf("getaddrinfo v6: %d family %d len %d port %d addr %s\n", r, result->ai_family, result->ai_addrlen,
           ntohs(in6->sin6_port), text);
    freeaddrinfo(result);
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    r = getaddrinfo("localhost", "ssh", &hints, &result);
    int count = 0, ports = 1;
    for (struct addrinfo *a = result; a; a = a->ai_next) {
        ++count;
        ports &= ntohs(((struct sockaddr_in *)a->ai_addr)->sin_port) == 22;
    }
    printf("getaddrinfo localhost: %d some %d ssh port %d\n", r, count > 0, ports);
    freeaddrinfo(result);
    printf("getaddrinfo bad service: %d\n", getaddrinfo("127.0.0.1", "no-such-service-here", &hints, &result) != 0);

    struct sockaddr_in loop;
    memset(&loop, 0, sizeof(loop));
    loop.sin_len = sizeof(loop);
    loop.sin_family = AF_INET;
    loop.sin_port = htons(22);
    loop.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    char host[NI_MAXHOST], serv[NI_MAXSERV];
    r = getnameinfo((struct sockaddr *)&loop, sizeof(loop), host, sizeof(host), serv, sizeof(serv),
                    NI_NUMERICHOST | NI_NUMERICSERV);
    printf("getnameinfo numeric: %d %s %s\n", r, host, serv);
    r = getnameinfo((struct sockaddr *)&loop, sizeof(loop), host, sizeof(host), serv, sizeof(serv), NI_NUMERICHOST);
    printf("getnameinfo service: %d %s\n", r, serv);

    struct hostent *h = gethostbyname2("127.0.0.1", AF_INET);
    printf("gethostbyname2: %d length %d type %d addr %d\n", h != NULL, h ? h->h_length : 0, h ? h->h_addrtype : 0,
           h ? (unsigned char)h->h_addr_list[0][0] : 0);
    int error = 0;
    h = getipnodebyname("::1", AF_INET6, 0, &error);
    printf("getipnodebyname: %d length %d last %d\n", h != NULL, h ? h->h_length : 0,
           h ? (unsigned char)h->h_addr_list[0][15] : 0);
    if (h) freehostent(h);
    struct in_addr local = {htonl(INADDR_LOOPBACK)};
    h = getipnodebyaddr(&local, sizeof(local), AF_INET, &error);
    printf("getipnodebyaddr: %d name %s\n", h != NULL, h ? h->h_name : "-");
    if (h) freehostent(h);

    struct servent *s = getservbyname("ssh", "tcp");
    printf("getservbyname: %s %d %s\n", s->s_name, ntohs(s->s_port), s->s_proto);
    s = getservbyport(htons(80), "tcp");
    printf("getservbyport: %s\n", s ? s->s_name : "-");
    setservent(1);
    s = getservent();
    printf("getservent: %d\n", s != NULL && s->s_name[0] != 0);
    endservent();
    struct protoent *p = getprotobyname("udp");
    printf("getprotobyname: %s %d aliases %d\n", p->p_name, p->p_proto, p->p_aliases[0] != NULL);
    p = getprotobynumber(6);
    printf("getprotobynumber: %s\n", p->p_name);
    setprotoent(1);
    count = 0;
    while ((p = getprotoent()) && count < 1000) ++count;
    endprotoent();
    printf("getprotoent: %d\n", count > 10);
    struct netent *n = getnetbyname("loopback");
    printf("getnetbyname: %d net %u type %d\n", n != NULL, n ? n->n_net : 0, n ? n->n_addrtype : 0);
    n = getnetbyaddr(127, AF_INET);
    printf("getnetbyaddr: %s\n", n ? n->n_name : "-");
    setnetent(1);
    n = getnetent();
    printf("getnetent: %d\n", n != NULL);
    endnetent();
    struct rpcent *rpc = getrpcbyname("nfs");
    printf("getrpcbyname: %d %d\n", rpc != NULL, rpc ? rpc->r_number : 0);
    rpc = getrpcbynumber(100003);
    printf("getrpcbynumber: %s\n", rpc ? rpc->r_name : "-");
    setrpcent(1);
    printf("getrpcent: %d\n", getrpcent() != NULL);
    endrpcent();
    herror("herror");

    char routing[256];
    socklen_t space = inet6_rth_space(IPV6_RTHDR_TYPE_0, 2);
    void *rth = inet6_rth_init(routing, space, IPV6_RTHDR_TYPE_0, 2);
    struct in6_addr a1, a2;
    inet_pton(AF_INET6, "fe80::1", &a1);
    inet_pton(AF_INET6, "fe80::2", &a2);
    printf("inet6_rth_init: %d add %d %d segments %d\n", rth == routing, inet6_rth_add(rth, &a1), inet6_rth_add(rth, &a2),
           inet6_rth_segments(rth));
    struct in6_addr *back = inet6_rth_getaddr(rth, 1);
    inet_ntop(AF_INET6, back, text, sizeof(text));
    printf("inet6_rth_getaddr: %s inside %d\n", text, (char *)back > routing && (char *)back < routing + space);

    char options[64];
    int offset = inet6_opt_init(options, sizeof(options));
    void *data = NULL;
    offset = inet6_opt_append(options, sizeof(options), offset, 0xc2, 4, 4, &data);
    printf("inet6_opt_append: %d data inside %d\n", offset, (char *)data > options && (char *)data < options + 64);
    unsigned int value = 0x11223344;
    inet6_opt_set_val(data, 0, &value, sizeof(value));
    offset = inet6_opt_finish(options, sizeof(options), offset);
    u_int8_t type = 0;
    socklen_t length = 0;
    void *found = NULL;
    int next = inet6_opt_next(options, offset, 0, &type, &length, &found);
    printf("inet6_opt_next: %d type %x len %u same %d\n", next > 0, type, length, found == data);
    next = inet6_opt_find(options, offset, 0, 0xc2, &length, &found);
    unsigned int got = 0;
    inet6_opt_get_val(found, 0, &got, sizeof(got));
    printf("inet6_opt_find: %d value %x\n", next > 0, got);

    char cmsg_space[256];
    memset(cmsg_space, 0, sizeof(cmsg_space));
    struct cmsghdr *cmsg = NULL;
    printf("inet6_option_init: %d same %d\n", inet6_option_init(cmsg_space, &cmsg, HOPOPTS_RFC_3542),
           (char *)cmsg == cmsg_space);
    u_int8_t *alloc = inet6_option_alloc(cmsg, 4, 4, 2);
    printf("inet6_option_alloc: %d\n", alloc != NULL && (char *)alloc > cmsg_space && (char *)alloc < cmsg_space + 256);
    if (alloc) alloc[0] = 0xc2;
    u_int8_t *walk = NULL;
    printf("inet6_option_next: %d same %d\n", inet6_option_next(cmsg, &walk), walk == alloc);
    walk = NULL;
    printf("inet6_option_find: %d\n", inet6_option_find(cmsg, &walk, 0xc2));
    struct cmsghdr *rthdr = inet6_rthdr_init(cmsg_space, IPV6_RTHDR_TYPE_0);
    printf("inet6_rthdr_init: %d add %d\n", rthdr == (struct cmsghdr *)cmsg_space, inet6_rthdr_add(rthdr, &a1, IPV6_RTHDR_LOOSE));
    back = inet6_rthdr_getaddr(rthdr, 1);
    inet_ntop(AF_INET6, back, text, sizeof(text));
    printf("inet6_rthdr_getaddr: %s\n", back ? text : "-");

    int pair[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, pair);
    int fds[2];
    pipe(fds);
    char part1[] = "hello ", part2[] = "world";
    struct iovec iov[2] = {{part1, 6}, {part2, 5}};
    union {
        struct cmsghdr header;
        char space[CMSG_SPACE(sizeof(int))];
    } control;
    struct msghdr message;
    memset(&message, 0, sizeof(message));
    message.msg_iov = iov;
    message.msg_iovlen = 2;
    message.msg_control = control.space;
    message.msg_controllen = sizeof(control.space);
    struct cmsghdr *header = CMSG_FIRSTHDR(&message);
    header->cmsg_level = SOL_SOCKET;
    header->cmsg_type = SCM_RIGHTS;
    header->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(header), &fds[1], sizeof(int));
    printf("sendmsg: %d\n", (int)sendmsg(pair[0], &message, 0));
    char received[32] = {0};
    struct iovec into = {received, sizeof(received) - 1};
    union {
        struct cmsghdr header;
        char space[CMSG_SPACE(sizeof(int))];
    } incoming;
    memset(&message, 0, sizeof(message));
    message.msg_iov = &into;
    message.msg_iovlen = 1;
    message.msg_control = incoming.space;
    message.msg_controllen = sizeof(incoming.space);
    r = (int)recvmsg(pair[1], &message, 0);
    header = CMSG_FIRSTHDR(&message);
    int passed = -1;
    if (header && header->cmsg_type == SCM_RIGHTS) memcpy(&passed, CMSG_DATA(header), sizeof(int));
    printf("recvmsg: %d %s control %d rights %d\n", r, received, message.msg_controllen > 0, passed >= 0);
    if (passed >= 0) {
        write(passed, "x", 1);
        char x = 0;
        read(fds[0], &x, 1);
        printf("passed descriptor works: %d\n", x == 'x');
    }

    int udp = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in reserved = loop;
    reserved.sin_port = 0;
    r = bindresvport_sa(udp, (struct sockaddr *)&reserved);
    printf("bindresvport_sa: %d\n", r == 0 || errno == EACCES || errno == EPERM);
    close(udp);
    return 0;
}
