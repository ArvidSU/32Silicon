#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <rpc/rpc.h>
#include <rpcsvc/yp.h>
#include <rpcsvc/yppasswd.h>
#include <rpcsvc/ypclnt.h>

enum { MOST_NAME = 64, MOST_DATA = 1024 };

bool_t xdr_ypstat(XDR *x, ypstat *v) { return xdr_enum(x, (enum_t *)v); }
bool_t xdr_ypbind_resptype(XDR *x, ypbind_resptype *v) { return xdr_enum(x, (enum_t *)v); }
bool_t xdr_domainname(XDR *x, domainname *v) { return xdr_string(x, v, MOST_NAME); }
bool_t xdr_mapname(XDR *x, mapname *v) { return xdr_string(x, v, MOST_NAME); }
bool_t xdr_peername(XDR *x, peername *v) { return xdr_string(x, v, MOST_NAME); }
bool_t xdr_keydat(XDR *x, keydat *v) { return xdr_bytes(x, &v->keydat_val, &v->keydat_len, MOST_DATA); }
bool_t xdr_valdat(XDR *x, valdat *v) { return xdr_bytes(x, &v->valdat_val, &v->valdat_len, MOST_DATA); }
bool_t xdr_ypreq_key(XDR *x, ypreq_key *v) { return xdr_domainname(x, &v->domain) && xdr_mapname(x, &v->map) && xdr_keydat(x, &v->key); }
bool_t xdr_ypreq_nokey(XDR *x, ypreq_nokey *v) { return xdr_domainname(x, &v->domain) && xdr_mapname(x, &v->map); }
bool_t xdr_ypresp_val(XDR *x, ypresp_val *v) { return xdr_ypstat(x, &v->stat) && xdr_valdat(x, &v->val); }
bool_t xdr_ypresp_key_val(XDR *x, ypresp_key_val *v) { return xdr_ypstat(x, &v->stat) && xdr_valdat(x, &v->val) && xdr_keydat(x, &v->key); }
bool_t xdr_ypresp_master(XDR *x, ypresp_master *v) { return xdr_ypstat(x, &v->stat) && xdr_peername(x, &v->peer); }
bool_t xdr_ypresp_order(XDR *x, ypresp_order *v) { return xdr_ypstat(x, &v->stat) && xdr_u_int(x, &v->ordernum); }
bool_t xdr_ypresp_all(XDR *x, ypresp_all *v) { return xdr_bool(x, &v->more) && (!v->more || xdr_ypresp_key_val(x, &v->ypresp_all_u.val)); }
bool_t xdr_ypmaplist(XDR *x, ypmaplist *v)
{
    return xdr_mapname(x, &v->map) && xdr_pointer(x, (char **)&v->next, sizeof(ypmaplist), (xdrproc_t)xdr_ypmaplist);
}
bool_t xdr_ypresp_maplist(XDR *x, ypresp_maplist *v)
{
    return xdr_ypstat(x, &v->stat) && xdr_pointer(x, (char **)&v->maps, sizeof(ypmaplist), (xdrproc_t)xdr_ypmaplist);
}
bool_t xdr_ypbind_binding(XDR *x, ypbind_binding *v) { return xdr_opaque(x, v->ypbind_binding_addr, 4) && xdr_opaque(x, v->ypbind_binding_port, 2); }
bool_t xdr_ypbind_resp(XDR *x, ypbind_resp *v)
{
    if (!xdr_ypbind_resptype(x, &v->ypbind_status)) return FALSE;
    if (v->ypbind_status == YPBIND_SUCC_VAL) return xdr_ypbind_binding(x, &v->ypbind_resp_u.ypbind_bindinfo);
    return v->ypbind_status == YPBIND_FAIL_VAL && xdr_u_int(x, &v->ypbind_resp_u.ypbind_error);
}
bool_t xdr_ypbind_setdom(XDR *x, ypbind_setdom *v)
{
    return xdr_domainname(x, &v->ypsetdom_domain) && xdr_ypbind_binding(x, &v->ypsetdom_binding) && xdr_u_int(x, &v->ypsetdom_vers);
}
bool_t xdr_x_passwd(XDR *x, x_passwd *v)
{
    return xdr_wrapstring(x, &v->pw_name) && xdr_wrapstring(x, &v->pw_passwd) && xdr_int(x, &v->pw_uid) && xdr_int(x, &v->pw_gid) &&
           xdr_wrapstring(x, &v->pw_gecos) && xdr_wrapstring(x, &v->pw_dir) && xdr_wrapstring(x, &v->pw_shell);
}
#undef yppasswd
bool_t xdr_yppasswd(XDR *x, struct yppasswd *v) { return xdr_wrapstring(x, &v->oldpass) && xdr_x_passwd(x, &v->newpw); }

int ypprot_err(unsigned status)
{
    switch ((int)status) {
    case YP_TRUE: return 0;
    case YP_FALSE: return YPERR_YPBIND;
    case YP_NOMORE: return YPERR_NOMORE;
    case YP_NOMAP: return YPERR_MAP;
    case YP_NODOM: return YPERR_NODOM;
    case YP_NOKEY: return YPERR_KEY;
    case YP_BADDB: return YPERR_BADDB;
    case YP_BADARGS: return YPERR_BADARGS;
    case YP_VERS: return YPERR_VERS;
    default: return YPERR_YPERR;
    }
}

char *yperr_string(int error)
{
    static const char *const words[] = {
        "Success", "Request arguments bad", "RPC failure", "Can't bind to server which serves this domain", "No such map in server's domain", "No such key in map",
        "YP server error", "Local resource allocation failure", "No more records in map database", "Can't communicate with portmapper",
        "Can't communicate with ypbind", "Can't communicate with ypserv", "Local domain name not set", "Server data base is bad",
        "YP server version mismatch - server can't supply service.", "Access violation", "Database is busy",
    };
    static char unknown[80];
    if (error >= 0 && error < (int)(sizeof(words) / sizeof(words[0]))) return (char *)words[error];
    snprintf(unknown, sizeof(unknown), "YP unknown error %d\n", error);
    return unknown;
}

bool_t xdr_ypresp_all_seq(XDR *x, unsigned long *status)
{
    for (;;) {
        ypresp_all entry;
        memset(&entry, 0, sizeof(entry));
        if (!xdr_ypresp_all(x, &entry)) {
            *status = (unsigned long)YP_YPERR;
            return FALSE;
        }
        if (!entry.more) return TRUE;
        *status = (unsigned long)entry.ypresp_all_u.val.stat;
        free(entry.ypresp_all_u.val.key.keydat_val);
        free(entry.ypresp_all_u.val.val.valdat_val);
        if (*status != YP_TRUE) return TRUE;
    }
}

/* no Mac runs ypbind any more, so no domain has a server */

static int named(const char *name) { return name && *name; }

int yp_get_default_domain(char **domain)
{
    static char own[MOST_NAME + 1];
    if (!own[0] && getdomainname(own, MOST_NAME)) return YPERR_NODOM;
    *domain = own;
    return 0;
}
int yp_bind(const char *domain) { return YPERR_YPBIND; }
void yp_unbind(const char *domain) {}
int yp_match(const char *domain, const char *map, const char *key, int size, char **value, int *length)
{
    *value = 0;
    *length = 0;
    return !named(domain) || !named(map) || !key || size <= 0 ? YPERR_BADARGS : YPERR_DOMAIN;
}
int yp_first(const char *domain, const char *map, char **key, int *size, char **value, int *length)
{
    *key = *value = 0;
    *size = *length = 0;
    return !named(domain) || !named(map) ? YPERR_BADARGS : YPERR_DOMAIN;
}
int yp_next(const char *domain, const char *map, const char *before, int before_size, char **key, int *size, char **value, int *length)
{
    return yp_first(domain, map, key, size, value, length);
}
int yp_master(const char *domain, const char *map, char **server) { return !named(domain) || !named(map) ? YPERR_BADARGS : YPERR_DOMAIN; }
int yp_order(const char *domain, const char *map, int *order) { return !named(domain) || !named(map) ? YPERR_BADARGS : YPERR_DOMAIN; }
int yp_all(const char *domain, const char *map, struct ypall_callback *each) { return !named(domain) || !named(map) ? YPERR_BADARGS : YPERR_DOMAIN; }
int yp_maplist(const char *domain, struct ypmaplist **list) { return YPERR_DOMAIN; }
