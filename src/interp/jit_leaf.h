/* Small libc functions as code at the call site. The arguments are read from the guest stack, whose host address is in
   x17, and the result goes to eax once nothing can fault any more. A condition the code does not handle branches to
   the call of the leaf bridge, and so does a fault (jit_inline_fault): the bridge decides what happens then. A null
   pointer goes there too, since the bridges take it for the host's. */

struct jlabel {
    uint32_t *at[12];
    unsigned n;
};

static void j_to(struct jctx *j, struct jlabel *l, uint32_t branch)
{
    if (l->n == sizeof(l->at) / sizeof(l->at[0])) {
        j->fail = 1;
        return;
    }
    l->at[l->n++] = j->p;
    jw(j, branch);
}

static void j_here(struct jctx *j, struct jlabel *l)
{
    for (unsigned k = 0; k < l->n && !j->fail; ++k) {
        uint32_t w = *l->at[k], d = (uint32_t)(j->p - l->at[k]);
        if ((w & 0x7C000000u) == 0x14000000u) w |= d & 0x3ffffffu;
        else if ((w & 0x7E000000u) == 0x36000000u) w |= (d & 0x3fffu) << 5;
        else w |= (d & 0x7ffffu) << 5;
        *l->at[k] = w;
    }
    l->n = 0;
}

#define A_CMEQ0_16B(d, n) (0x4E209800u | (n) << 5 | (d))
#define A_CMEQ_16B(d, n, m) (0x6E208C00u | (m) << 16 | (n) << 5 | (d))
#define A_DUP_16B(d, n) (0x4E010C00u | (n) << 5 | (d))
#define A_SHRN4_8B(d, n) (0x0F0C8400u | (n) << 5 | (d))
#define A_LDRQ(t, n) (0x3DC00000u | (n) << 5 | (t))
#define A_LDRQ_PRE16(t, n) (0x3CC10C00u | (n) << 5 | (t))
#define A_LDURQ(t, n, off) (0x3CC00000u | ((uint32_t)(off) & 0x1ffu) << 12 | (n) << 5 | (t))
#define A_STRQ(t, n) (0x3D800000u | (n) << 5 | (t))
#define A_STURQ(t, n, off) (0x3C800000u | ((uint32_t)(off) & 0x1ffu) << 12 | (n) << 5 | (t))
#define A_LDPQ(t, u, n, off) (0xAD400000u | ((uint32_t)((off) / 16) & 0x7fu) << 15 | (u) << 10 | (n) << 5 | (t))
#define A_STPQ(t, u, n, off) (0xAD000000u | ((uint32_t)((off) / 16) & 0x7fu) << 15 | (u) << 10 | (n) << 5 | (t))
#define A_RBIT_X(d, n) (0xDAC00000u | (n) << 5 | (d))
#define A_CLZ_X(d, n) (0xDAC01000u | (n) << 5 | (d))
#define A_LSRV_X(d, n, m) (0x9AC02400u | (m) << 16 | (n) << 5 | (d))
#define A_LSL_W(d, n, k) a_bfm(0, BF_UBFM, d, n, 32 - (k), 31 - (k))
#define A_LSR_W(d, n, k) a_bfm(0, BF_UBFM, d, n, k, 31)
#define A_BHI a_bcond(0, CHI)
#define A_CBZ(r) a_cbz(0, 0, r)
#define A_CBNZ(r) a_cbz(1, 0, r)
#define A_CMPI(n, k) a_addi(0, AS_SUBS, JZR, n, k, 0)
#define A_BIC_W(d, n, m) (0x0A200000u | (m) << 16 | (n) << 5 | (d))

static void ji_case(struct jctx *j, struct jlabel *slow, int upper)
{
    j_ldlit(j, 3, (uint64_t)(uintptr_t)&bridge_ascii_case);
    jw(j, a_ldst(2, 1, 0, 17, 4));
    jw(j, a_ldst(2, 1, 3, 3, 0));
    jw(j, a_addi(0, AS_SUB, 1, 0, upper ? 'a' : 'A', 0));
    jw(j, a_addi(0, upper ? AS_SUB : AS_ADD, 2, 0, 32, 0));
    jw(j, A_CMPI(0, 127));
    j_to(j, slow, A_BHI);
    j_to(j, slow, A_CBZ(3));
    jw(j, A_CMPI(1, 26));
    jw(j, a_csel(0, 0, JG(R_EAX), 2, 0, CLO));
}

/* aligned pieces, so nothing is read in a page the string does not reach */
static void ji_strlen(struct jctx *j, struct jlabel *slow)
{
    uint32_t enc = 0;
    struct jlabel first = {{0}, 0}, found = {{0}, 0}, done = {{0}, 0};
    jw(j, a_ldst(2, 1, 2, 17, 4));
    j_to(j, slow, A_CBZ(2));
    jw(j, a_add_uxtw(2, JMB, 2));
    bitmask_enc(~UINT64_C(15), 1, &enc);
    jw(j, a_logi(1, LG_AND, 3, 2, enc));
    jw(j, A_LDRQ(0, 3));
    jw(j, A_CMEQ0_16B(0, 0));
    jw(j, A_SHRN4_8B(0, 0));
    jw(j, a_fmov_xd(4, 0));
    jw(j, A_LSL_W(5, 2, 2));
    jw(j, A_LSRV_X(4, 4, 5));
    j_to(j, &first, a_cbz(1, 0, 4) | 0x80000000u);
    uint32_t *loop = j->p;
    for (int k = 0; k < 2; ++k) {
        jw(j, A_LDRQ_PRE16(0, 3));
        jw(j, A_CMEQ0_16B(0, 0));
        jw(j, A_SHRN4_8B(0, 0));
        jw(j, a_fmov_xd(4, 0));
        if (!k) j_to(j, &found, a_cbz(1, 0, 4) | 0x80000000u);
    }
    jw(j, a_cbz(0, jdist(j->p, loop), 4) | 0x80000000u);
    j_here(j, &found);
    jw(j, A_RBIT_X(4, 4));
    jw(j, a_addr(0, AS_SUB, 3, 3, 2, 0, 0));
    jw(j, A_CLZ_X(4, 4));
    jw(j, a_addr(0, AS_ADD, JG(R_EAX), 3, 4, SH_LSR, 2));
    j_to(j, &done, a_b(0));
    j_here(j, &first);
    jw(j, A_RBIT_X(4, 4));
    jw(j, A_CLZ_X(4, 4));
    jw(j, A_LSR_W(JG(R_EAX), 4, 2));
    j_here(j, &done);
}

/* w2, w3 = the two pointers, w4 = the length, x5 and x6 = where they point */
static void ji_two_pointers(struct jctx *j, struct jlabel *slow, unsigned most)
{
    jw(j, a_ldst(2, 1, 4, 17, 12));
    jw(j, a_ldp(0, 1, 2, 3, 17, 4));
    jw(j, A_CMPI(4, most));
    j_to(j, slow, A_BHI);
    j_to(j, slow, A_CBZ(2));
    j_to(j, slow, A_CBZ(3));
    jw(j, a_add_uxtw(5, JMB, 2));
    jw(j, a_add_uxtw(6, JMB, 3));
}

#define A_SDFP 0x04000000u /* a load or store of a b, h, s or d register instead of an x or w one */

/* One piece of 1 << size bytes at each end, which are the same piece when the length is that. */
static void ji_ends(struct jctx *j, struct jlabel *done, unsigned size, int copy)
{
    unsigned bytes = 1u << size, second = copy ? 1 : 0, fp = copy ? 0 : A_SDFP;
    if (size == 4) {
        if (copy) {
            jw(j, A_LDRQ(0, 6));
            jw(j, A_LDURQ(1, 1, -16));
        }
        jw(j, A_STRQ(0, 5));
        jw(j, a_addi(0, AS_SUB, 0, 4, bytes, 0));
        j_to(j, done, A_CBZ(0));
        jw(j, A_STURQ(second, 7, -16));
        return;
    }
    if (copy) {
        jw(j, a_ldst(size, 1, 3, 6, 0));
        jw(j, a_ldur(size, 1, 1, 1, -(int)bytes));
    }
    jw(j, a_ldst(size, 0, copy ? 3 : 0, 5, 0) | fp);
    jw(j, a_addi(0, AS_SUB, 0, 4, bytes, 0));
    j_to(j, done, A_CBZ(0));
    jw(j, a_ldur(size, 0, second, 7, -(int)bytes) | fp);
}

/* w4 bytes, 128 at most, to x5 from x6 (memcpy), or of the byte v0 is filled with (memset). All loads come before the
   stores, so the ranges may overlap, and 1, 2, 4, 8, 16 and 32 bytes are stored once. */
static void ji_store(struct jctx *j, int copy)
{
    struct jlabel large = {{0}, 0}, larger = {{0}, 0}, largest = {{0}, 0}, eight = {{0}, 0}, four = {{0}, 0}, two = {{0}, 0}, done = {{0}, 0};
    unsigned fp = copy ? 0 : A_SDFP, value = copy ? 3 : 0;
    jw(j, A_CMPI(4, 16));
    j_to(j, &large, a_bcond(0, CHS));
    j_to(j, &eight, a_tbz(1, 3, 0, 4));
    j_to(j, &four, a_tbz(1, 2, 0, 4));
    j_to(j, &two, a_tbz(1, 1, 0, 4));
    j_to(j, &done, A_CBZ(4));
    if (copy) jw(j, a_ldst(0, 1, 3, 6, 0));
    jw(j, a_ldst(0, 0, value, 5, 0) | fp);
    j_to(j, &done, a_b(0));
    j_here(j, &two);
    if (copy) {
        jw(j, a_ldst(1, 1, 3, 6, 0));
        jw(j, a_ldur(0, 1, 1, 1, -1));
    }
    jw(j, a_ldst(1, 0, value, 5, 0) | fp);
    jw(j, a_addi(0, AS_SUB, 0, 4, 2, 0));
    j_to(j, &done, A_CBZ(0));
    jw(j, a_ldur(0, 0, copy ? 1 : 0, 7, -1) | fp);
    j_to(j, &done, a_b(0));
    j_here(j, &four);
    ji_ends(j, &done, 2, copy);
    j_to(j, &done, a_b(0));
    j_here(j, &eight);
    ji_ends(j, &done, 3, copy);
    j_to(j, &done, a_b(0));
    j_here(j, &large);
    jw(j, A_CMPI(4, 32));
    j_to(j, &larger, A_BHI);
    ji_ends(j, &done, 4, copy);
    j_to(j, &done, a_b(0));
    j_here(j, &larger);
    jw(j, A_CMPI(4, 64));
    j_to(j, &largest, A_BHI);
    if (copy) {
        jw(j, A_LDPQ(0, 1, 6, 0));
        jw(j, A_LDPQ(2, 3, 1, -32));
    }
    jw(j, A_STPQ(0, copy ? 1 : 0, 5, 0));
    jw(j, A_STPQ(copy ? 2 : 0, copy ? 3 : 0, 7, -32));
    j_to(j, &done, a_b(0));
    j_here(j, &largest);
    static const int8_t from[4] = {0, 32, -64, -32};
    for (unsigned k = 0; copy && k < 4; ++k) jw(j, A_LDPQ(2 * k, 2 * k + 1, k < 2 ? 6 : 1, from[k]));
    for (unsigned k = 0; k < 4; ++k) jw(j, A_STPQ(copy ? 2 * k : 0, copy ? 2 * k + 1 : 0, k < 2 ? 5 : 7, from[k]));
    j_here(j, &done);
    jw(j, a_mov(0, JG(R_EAX), 2));
}

/* The bridge starts over after a fault, and by then nothing may have been stored over the source: the destination must
   lie in one page. */
static void ji_memcpy(struct jctx *j, struct jlabel *slow)
{
    ji_two_pointers(j, slow, 128);
    jw(j, a_addr(1, AS_ADD, 7, 5, 4, 0, 0));
    jw(j, a_addr(1, AS_ADD, 1, 6, 4, 0, 0));
    jw(j, a_logr(0, LG_EOR, 0, 0, 5, 7, 0, 0));
    jw(j, A_LSR_W(0, 0, 12));
    j_to(j, slow, A_CBNZ(0));
    ji_store(j, 1);
}

static void ji_memset(struct jctx *j, struct jlabel *slow)
{
    jw(j, a_ldst(2, 1, 4, 17, 12));
    jw(j, a_ldp(0, 1, 2, 3, 17, 4));
    jw(j, A_CMPI(4, 128));
    j_to(j, slow, A_BHI);
    j_to(j, slow, A_CBZ(2));
    jw(j, a_add_uxtw(5, JMB, 2));
    jw(j, A_DUP_16B(0, 3));
    jw(j, a_addr(1, AS_ADD, 7, 5, 4, 0, 0));
    ji_store(j, 0);
}

/* 4 to 16 bytes as two loads from each side that may overlap, fewer byte by byte: the result is the difference of the
   first bytes that differ. The host's memcmp may find it without the second load, so near the end of a page, where that
   load alone could fault, the bridge is called. */
static void ji_memcmp(struct jctx *j, struct jlabel *slow)
{
    struct jlabel four = {{0}, 0}, few = {{0}, 0}, loaded = {{0}, 0}, done = {{0}, 0};
    uint32_t enc = 0;
    ji_two_pointers(j, slow, 16);
    jw(j, a_movw(0, A_MOVZ, 0, 15 << 4, 1));
    for (unsigned r = 2; r < 4; ++r) {
        jw(j, a_addr(0, AS_ADDS, JZR, 0, r, SH_LSL, 20));
        j_to(j, slow, a_bcond(0, CHS));
    }
    for (unsigned size = 3; size > 1; --size) {
        jw(j, a_addi(0, AS_SUBS, 7, 4, 1u << size, 0));
        j_to(j, size == 3 ? &four : &few, a_bcond(0, CLO));
        jw(j, a_ldst(size, 1, 0, 5, 0));
        jw(j, a_ldst(size, 1, 1, 6, 0));
        jw(j, a_ldstr(size, 1, 2, 5, 7));
        jw(j, a_ldstr(size, 1, 3, 6, 7));
        if (size == 2) break;
        j_to(j, &loaded, a_b(0));
        j_here(j, &four);
    }
    j_here(j, &loaded);
    jw(j, a_addr(1, AS_SUBS, JZR, 0, 1, 0, 0));
    jw(j, a_csel(1, 0, 0, 0, 2, CNE));
    jw(j, a_csel(1, 0, 1, 1, 3, CNE));
    jw(j, a_logr(1, LG_EOR, 0, 2, 0, 1, 0, 0));
    jw(j, A_RBIT_X(2, 2));
    jw(j, A_CLZ_X(2, 2));
    bitmask_enc(0x38, 0, &enc);
    jw(j, a_logi(0, LG_AND, 2, 2, enc));
    jw(j, A_LSRV_X(0, 0, 2));
    jw(j, A_LSRV_X(1, 1, 2));
    jw(j, a_bfm(0, BF_UBFM, 0, 0, 0, 7));
    jw(j, a_bfm(0, BF_UBFM, 1, 1, 0, 7));
    jw(j, a_addr(0, AS_SUB, JG(R_EAX), 0, 1, 0, 0));
    j_to(j, &done, a_b(0));
    j_here(j, &few);
    struct jlabel out = {{0}, 0};
    jw(j, a_mov(0, 0, 4));
    j_to(j, &out, A_CBZ(4));
    jw(j, a_movw(0, A_MOVZ, 7, 0, 0));
    uint32_t *loop = j->p;
    jw(j, a_ldstr(0, 1, 0, 5, 7));
    jw(j, a_ldstr(0, 1, 1, 6, 7));
    jw(j, a_addr(0, AS_SUBS, 0, 0, 1, 0, 0));
    j_to(j, &out, a_bcond(0, CNE));
    jw(j, a_addi(0, AS_ADD, 7, 7, 1, 0));
    jw(j, a_addr(0, AS_SUBS, JZR, 7, 4, 0, 0));
    jw(j, a_bcond(jdist(j->p, loop), CNE));
    j_here(j, &out);
    jw(j, a_mov(0, JG(R_EAX), 0));
    j_here(j, &done);
}

/* up to the end of the page either string leaves first; the bridge goes on from there, x1 bytes into both */
static void ji_strcmp(struct jctx *j, struct jlabel *slow)
{
    struct jlabel end = {{0}, 0};
    jw(j, a_ldp(0, 1, 2, 3, 17, 4));
    jw(j, a_movw(0, A_MOVZ, 1, 0, 0));
    j_to(j, slow, A_CBZ(2));
    j_to(j, slow, A_CBZ(3));
    jw(j, a_movw(0, A_MOVZ, 4, 0xfe0, 0));
    jw(j, A_BIC_W(0, 4, 2));
    jw(j, A_BIC_W(4, 4, 3));
    jw(j, a_addr(0, AS_SUBS, JZR, 0, 4, 0, 0));
    jw(j, a_csel(0, 0, 0, 0, 4, CLO));
    j_to(j, slow, A_CBZ(0));
    jw(j, a_add_uxtw(5, JMB, 2));
    jw(j, a_add_uxtw(6, JMB, 3));
    uint32_t *loop = j->p;
    for (int k = 0; k < 2; ++k) {
        jw(j, a_vldstr(4, 1, 0, 5, 1));
        jw(j, a_vldstr(4, 1, 1, 6, 1));
        jw(j, A_CMEQ_16B(1, 0, 1));
        jw(j, a_vlogic(0, 0, 0, 1));
        jw(j, A_CMEQ0_16B(0, 0));
        jw(j, A_SHRN4_8B(0, 0));
        jw(j, a_fmov_xd(4, 0));
        j_to(j, &end, a_cbz(1, 0, 4) | 0x80000000u);
        jw(j, a_addi(0, AS_ADD, 1, 1, 16, 0));
    }
    jw(j, a_addr(0, AS_SUBS, JZR, 1, 0, 0, 0));
    jw(j, a_bcond(jdist(j->p, loop), CNE));
    j_to(j, slow, a_b(0));
    j_here(j, &end);
    jw(j, A_RBIT_X(4, 4));
    jw(j, A_CLZ_X(4, 4));
    jw(j, a_addr(0, AS_ADD, 1, 1, 4, SH_LSR, 2));
    jw(j, a_ldstr(0, 1, 0, 5, 1));
    jw(j, a_ldstr(0, 1, 4, 6, 1));
    jw(j, a_addr(0, AS_SUB, JG(R_EAX), 0, 4, 0, 0));
}

/* The results of memcmp and strcmp are only defined by their signs. The code above gives the difference of the bytes,
   as macOS does; should it ever do otherwise, the bridges are called. */
static int ji_compare_known(void)
{
    static int known;
    if (known) return known > 0;
    static const uint8_t pairs[6][2] = {{1, 2}, {2, 1}, {0, 255}, {255, 0}, {0x7f, 0x80}, {0x90, 0x10}};
    int (*volatile bytes)(const void *, const void *, size_t) = memcmp;
    int (*volatile strings)(const char *, const char *) = strcmp;
    int same = 1;
    for (unsigned n = 4; n <= 16; ++n)
        for (unsigned at = 0; at < n; ++at)
            for (unsigned k = 0; k < 6; ++k) {
                uint8_t a[24], b[24];
                memset(a, 'x', sizeof(a));
                memset(b, 'x', sizeof(b));
                a[n] = b[n] = 0;
                a[at] = b[at + 1] = pairs[k][0];
                b[at] = a[at + 1] = pairs[k][1];
                int want = pairs[k][0] - pairs[k][1];
                if (bytes(a, b, n) != want || strings((const char *)a, (const char *)b) != want) same = 0;
            }
    known = same ? 1 : -1;
    return same;
}

/* The function as code, or 0; leaf: what slow calls. */
static int j_leaf_inline(struct jctx *j, enum bridge_code code, struct jlabel *slow, uint64_t *leaf)
{
    switch (code) {
    case BC_TOLOWER: ji_case(j, slow, 0); break;
    case BC_TOUPPER: ji_case(j, slow, 1); break;
    case BC_STRLEN: ji_strlen(j, slow); break;
    case BC_MEMCPY: ji_memcpy(j, slow); break;
    case BC_MEMSET: ji_memset(j, slow); break;
    case BC_MEMCMP:
    case BC_STRCMP:
        if (!ji_compare_known()) return 0;
        if (code == BC_MEMCMP) {
            ji_memcmp(j, slow);
        } else {
            ji_strcmp(j, slow);
            *leaf = (uint64_t)(uintptr_t)&bridge_strcmp_from;
        }
        break;
    default: return 0;
    }
    jw(j, a_mov(0, JG(R_EDX), JZR));
    return 1;
}
