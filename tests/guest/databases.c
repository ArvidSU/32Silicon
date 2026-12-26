// sdk: 10.6
#include <db.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <ndbm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int compared, hashed, prefixed;

static int backwards(const DBT *a, const DBT *b)
{
    ++compared;
    size_t n = a->size < b->size ? a->size : b->size;
    int r = memcmp(b->data, a->data, n);
    return r ? r : (int)b->size - (int)a->size;
}

static size_t shared(const DBT *a, const DBT *b)
{
    ++prefixed;
    size_t n = a->size < b->size ? a->size : b->size;
    for (size_t k = 0; k < n; ++k)
        if (((char *)a->data)[k] != ((char *)b->data)[k]) return k + 1;
    return a->size < b->size ? a->size + 1 : a->size;
}

static u_int32_t sum(const void *p, size_t n)
{
    ++hashed;
    u_int32_t h = 5;
    for (size_t k = 0; k < n; ++k) h = h * 31 + ((const unsigned char *)p)[k];
    return h;
}

static DBT text(const char *s)
{
    DBT d = {(void *)s, strlen(s) + 1};
    return d;
}

static const char *names[] = {"pear", "apple", "fig", "cherry", "banana", "date", "elder"};

static void walk(DB *db, unsigned first, unsigned next)
{
    DBT key, data;
    int r = db->seq(db, &key, &data, first);
    for (int k = 0; !r && k < 20; ++k) {
        printf(" %s=%s", (char *)key.data, (char *)data.data);
        r = db->seq(db, &key, &data, next);
    }
    printf(" end %d\n", r);
}

static void use(DB *db, const char *what)
{
    printf("%s type %d\n", what, (int)db->type);
    for (int k = 0; k < 7; ++k) {
        char value[16];
        snprintf(value, sizeof(value), "%d", k * 11);
        DBT key = text(names[k]), data = text(value);
        if (db->put(db, &key, &data, 0)) printf("put failed\n");
    }
    DBT key = text("fig"), data = text("other");
    int r = db->put(db, &key, &data, R_NOOVERWRITE);
    printf("no overwrite %d", r);
    r = db->get(db, &key, &data, 0);
    printf(" get %d %s %d", r, (char *)data.data, (int)data.size);
    data = text("a longer value for this");
    r = db->put(db, &key, &data, 0);
    printf(" replace %d", r);
    r = db->get(db, &key, &data, 0);
    printf(" get %d %s", r, (char *)data.data);
    key = text("missing");
    r = db->get(db, &key, &data, 0);
    printf(" missing %d", r);
    r = db->del(db, &key, 0);
    printf(" %d", r);
    key = text("date");
    r = db->del(db, &key, 0);
    printf(" delete %d", r);
    r = db->get(db, &key, &data, 0);
    printf(" gone %d", r);
    r = db->sync(db, 0);
    printf(" sync %d", r);
    int fd = db->fd(db);
    printf(" fd %d\n", fd > 2);
}

int main(void)
{
    char folder[1024];
    snprintf(folder, sizeof(folder), "%s/s32-db-XXXXXX", getenv("TMPDIR"));
    if (!mkdtemp(folder) || chdir(folder)) return 1;

    DB *db = dbopen("tree", O_CREAT | O_RDWR, 0644, DB_BTREE, 0);
    use(db, "tree");
    printf("forward");
    walk(db, R_FIRST, R_NEXT);
    printf("backward");
    walk(db, R_LAST, R_PREV);
    DBT key = text("c"), data;
    int r = db->seq(db, &key, &data, R_CURSOR);
    printf("cursor %d %s %s\n", r, (char *)key.data, (char *)data.data);
    r = db->close(db);
    printf("close %d\n", r);
    db = dbopen("tree", O_RDONLY, 0, DB_BTREE, 0);
    printf("again");
    walk(db, R_FIRST, R_NEXT);
    key = text("new"), data = text("no");
    errno = 0;
    r = db->put(db, &key, &data, 0);
    printf("read only %d %d\n", r, errno);
    db->close(db);

    BTREEINFO tree;
    memset(&tree, 0, sizeof(tree));
    tree.flags = R_DUP;
    tree.psize = 4096;
    tree.compare = backwards;
    tree.prefix = shared;
    tree.cachesize = 65536;
    tree.lorder = 4321;
    db = dbopen("turned", O_CREAT | O_RDWR | O_TRUNC, 0644, DB_BTREE, &tree);
    for (int k = 0; k < 7; ++k) {
        key = text(names[k]), data = text(names[6 - k]);
        db->put(db, &key, &data, 0);
    }
    key = text("fig"), data = text("twice");
    r = db->put(db, &key, &data, 0);
    printf("second %d compared %d\nbackwards", r, compared > 0);
    walk(db, R_FIRST, R_NEXT);
    for (int k = 0; k < 2000; ++k) {
        char name[32], value[32];
        snprintf(name, sizeof(name), "key-%05d", k * 7 % 2000);
        snprintf(value, sizeof(value), "value-%d", k);
        key = text(name), data = text(value);
        if (db->put(db, &key, &data, 0)) printf("put failed\n");
    }
    key = text("key-01234");
    r = db->get(db, &key, &data, 0);
    printf("many %d %s prefix %d\n", r, (char *)data.data, prefixed > 0);
    db->close(db);
    struct stat st;
    stat("turned", &st);
    printf("file %d pages of 4096\n", (int)(st.st_size / 4096) > 5);

    db = dbopen("hash", O_CREAT | O_RDWR, 0644, DB_HASH, 0);
    use(db, "hash");
    db->close(db);
    HASHINFO hash;
    memset(&hash, 0, sizeof(hash));
    hash.bsize = 512, hash.ffactor = 4, hash.nelem = 100, hash.hash = sum;
    db = dbopen("own", O_CREAT | O_RDWR, 0644, DB_HASH, &hash);
    use(db, "own hash");
    printf("hashed %d\n", hashed > 0);
    db->close(db);
    errno = 0;
    db = dbopen("own", O_RDWR, 0644, DB_HASH, 0);
    printf("without its hash %d %d\n", db != 0, errno);
    if (db) db->close(db);

    db = dbopen(0, O_RDWR, 0, DB_HASH, 0);
    key = text("in"), data = text("memory");
    db->put(db, &key, &data, 0);
    r = db->get(db, &key, &data, 0);
    printf("memory %d %s", r, (char *)data.data);
    errno = 0;
    r = db->fd(db);
    printf(" fd %d %d\n", r, errno);
    db->close(db);

    int fd = open("lines", O_CREAT | O_RDWR, 0644);
    write(fd, "first line\nsecond\n\nfourth line\n", 31);
    close(fd);
    db = dbopen("lines", O_RDWR, 0644, DB_RECNO, 0);
    recno_t number;
    printf("records type %d\n", (int)db->type);
    for (r = db->seq(db, &key, &data, R_FIRST); !r; r = db->seq(db, &key, &data, R_NEXT)) {
        memcpy(&number, key.data, sizeof(number));
        printf("  %d [%.*s] %d\n", (int)number, (int)data.size, (char *)data.data, (int)key.size);
    }
    number = 2, key.data = &number, key.size = sizeof(number);
    data.data = "between", data.size = 7;
    r = db->put(db, &key, &data, R_IAFTER);
    memcpy(&number, key.data, sizeof(number));
    printf("after %d at %d", r, (int)number);
    key.data = &number, key.size = sizeof(number);
    number = 1;
    r = db->del(db, &key, 0);
    number = 9;
    int miss = db->get(db, &key, &data, 0);
    printf(" delete %d beyond %d\n", r, miss);
    db->close(db);
    char back[128] = "";
    fd = open("lines", O_RDONLY);
    int n = (int)read(fd, back, sizeof(back) - 1);
    close(fd);
    printf("%d bytes\n%s", n, back);
    RECNOINFO fixed;
    memset(&fixed, 0, sizeof(fixed));
    fixed.flags = R_FIXEDLEN, fixed.reclen = 6, fixed.bval = '.';
    db = dbopen("fixed", O_CREAT | O_RDWR, 0644, DB_RECNO, &fixed);
    number = 1, key.data = &number, key.size = sizeof(number);
    data.data = "abc", data.size = 3;
    r = db->put(db, &key, &data, 0);
    r = db->get(db, &key, &data, 0);
    printf("fixed %d %.*s\n", r, (int)data.size, (char *)data.data);
    data.data = "far too long", data.size = 12;
    errno = 0;
    r = db->put(db, &key, &data, 0);
    printf("too long %d %d\n", r, errno);
    db->close(db);

    errno = 0;
    db = dbopen("missing", O_RDWR, 0644, DB_BTREE, 0);
    printf("no file %d %d", db != 0, errno);
    errno = 0;
    db = dbopen("lines", O_RDWR, 0644, DB_BTREE, 0);
    printf(" not a database %d %d", db != 0, errno);
    errno = 0;
    db = dbopen("lines", O_RDWR, 0644, (DBTYPE)9, 0);
    printf(" no such type %d %d\n", db != 0, errno);

    DBM *dbm = dbm_open("small", O_CREAT | O_RDWR, 0644);
    printf("dbm %d file %d\n", dbm != 0, stat("small.db", &st));
    for (int k = 0; k < 7; ++k) {
        datum d = {(void *)names[k], strlen(names[k])}, v = {(void *)names[6 - k], strlen(names[6 - k]) + 1};
        if (dbm_store(dbm, d, v, DBM_INSERT)) printf("store failed\n");
    }
    datum d = {(void *)"fig", 3}, v = {(void *)"changed", 8};
    r = dbm_store(dbm, d, v, DBM_INSERT);
    printf("insert twice %d", r);
    datum got = dbm_fetch(dbm, d);
    printf(" %s", (char *)got.dptr);
    r = dbm_store(dbm, d, v, DBM_REPLACE);
    got = dbm_fetch(dbm, d);
    printf(" replace %d %s %d", r, (char *)got.dptr, (int)got.dsize);
    d.dptr = (void *)"no", d.dsize = 2;
    got = dbm_fetch(dbm, d);
    printf(" none %d %d", got.dptr != 0, (int)got.dsize);
    r = dbm_delete(dbm, d);
    printf(" delete none %d", r);
    d.dptr = (void *)"date", d.dsize = 4;
    r = dbm_delete(dbm, d);
    printf(" delete %d\n", r);
    int count = 0, letters = 0;
    for (d = dbm_firstkey(dbm); d.dptr; d = dbm_nextkey(dbm)) ++count, letters += (int)d.dsize;
    printf("keys %d letters %d error %d", count, letters, dbm_error(dbm));
    printf(" clear %d fd %d\n", dbm_clearerr(dbm), dbm_dirfno(dbm) > 2);
    dbm_close(dbm);
    errno = 0;
    dbm = dbm_open("nothing/here", O_RDWR, 0644);
    printf("dbm missing %d %d\n", dbm != 0, errno);
    return 0;
}
