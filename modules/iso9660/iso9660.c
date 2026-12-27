#include "iso9660.h"

#define VD_FIRST 16u
#define NO_SPECIAL 2u

static unsigned le16(const uint8_t *p) {
    return p[0] | ((unsigned)p[1] << 8);
}
static unsigned be16(const uint8_t *p) {
    return ((unsigned)p[0] << 8) | p[1];
}
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16);
}
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)be16(p) << 16) | (uint32_t)be16(p + 2);
}
static int dual16(const uint8_t *p) { return le16(p) == be16(p + 2); }
static int dual32(const uint8_t *p) { return le32(p) == be32(p + 4); }
static int all_zero(const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) if (p[i]) return 0;
    return 1;
}
static uint32_t nblocks(uint32_t size) {
    return size / ISO_BLOCK + (size % ISO_BLOCK != 0u);
}
static int fits(uint32_t ceiling, uint32_t sector, uint32_t bytes) {
    return sector <= ceiling && nblocks(bytes) <= ceiling - sector;
}
static int same_extent(iso_node a, iso_node b) {
    return a.lba == b.lba && a.size == b.size && a.directory == b.directory;
}
static int overlap(iso_node a, iso_node b) {
    uint64_t ae = (uint64_t)a.lba + nblocks(a.size);
    uint64_t be = (uint64_t)b.lba + nblocks(b.size);
    return a.size && b.size && a.lba < be && b.lba < ae;
}

/* Case-fold only an input key; on-disc names must already be D-characters.
   An absent file version is treated as 1 on media, or as "latest" on lookup.
   FILE.;1 and FILE;1 map to FILE. No Unicode, short-name generation or '..'. */
typedef struct { char text[ISO_NAME_MAX + 1]; uint16_t version; } key;
static iso_status name_key(const uint8_t *s, size_t len, int media, int dir, key *k) {
    size_t i = 0, n = 0, before_dot = 0;
    unsigned dots = 0, version = 0;
    if (!len || len > ISO_NAME_MAX + 6u || (media && len > ISO_NAME_MAX))
        return media ? ISO_UNSUPPORTED : ISO_ARGUMENT;
    while (i < len && s[i] != ';') {
        unsigned c = s[i++];
        if (!media && c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c == '.') {
            if (++dots > 1 || n == 0) return ISO_FORMAT;
            before_dot = n;
        } else if (!(c == '_' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return ISO_FORMAT;
        if (n >= ISO_NAME_MAX) return media ? ISO_UNSUPPORTED : ISO_ARGUMENT;
        k->text[n++] = (char)c;
    }
    if (!n) return ISO_FORMAT;
    if (dots && n == before_dot + 1) --n;
    k->text[n] = '\0';
    if (i < len) {
        size_t digits = len - ++i;
        if (dir || !digits || digits > 5) return ISO_FORMAT;
        for (; i < len; ++i) {
            if (s[i] < '0' || s[i] > '9') return ISO_FORMAT;
            version = version * 10u + (unsigned)(s[i] - '0');
        }
        if (!version || version > 32767) return ISO_FORMAT;
    } else if (media && !dir) version = 1;
    k->version = (uint16_t)version;
    return ISO_OK;
}
static int eq(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
typedef struct { iso_node node; key name; unsigned special; } record;
/* Small SUSP/Rock Ridge interoperability profile. Only metadata of regular
   files/directories may be ignored; never follow links, relocations or alternate
   names. CE is a bounded metadata continuation, never an application extent. */
static unsigned tag(const uint8_t *p) { return (unsigned)p[0]*256u + p[1]; }
#define TAG(a,b) ((unsigned)(a)*256u+(unsigned)(b))
typedef struct { uint32_t lba,off,len; } continuation;
static iso_status system_use(iso_fs *v, const uint8_t *buf, size_t size, int dir) {
    continuation seen[2]; unsigned followed=0;
    for (;;) {
        continuation next={0,0,0};
        size_t pos=0;
        while (pos<size) {
            const uint8_t *q=buf+pos;
            size_t left=size-pos;
            if (q[0]==0 && all_zero(q,left)) break;
            if (left<4 || q[2]<4 || q[2]>left || q[3]!=1) return ISO_FORMAT;
            unsigned n=q[2], t=tag(q); pos+=n;
            switch (t) {
            case TAG('S','P'):
                if (n!=7 || q[4]!=0xbe || q[5]!=0xef) return ISO_FORMAT;
                if(q[6]) return ISO_UNSUPPORTED;
                break;
            case TAG('S','T'):
                if (n!=4 || !all_zero(buf+pos,size-pos)) return ISO_FORMAT;
                pos=size; break;
            case TAG('P','D'): break; /* Duly delimited padding. */
            case TAG('P','X'):
                if (n!=36 && n!=44) return ISO_FORMAT;
                for (unsigned j=4;j<n;j+=8) if (!dual32(q+j)) return ISO_FORMAT;
                if ((le32(q+4)&0170000u)!=(dir?0040000u:0100000u)) return ISO_UNSUPPORTED;
                break;
            case TAG('T','F'): {
                if (n<5) return ISO_FORMAT;
                unsigned fields=0, flags=q[4]&127u;
                for (;flags;flags>>=1) fields+=flags&1u;
                if (n!=5u+fields*((q[4]&128u)?17u:7u)) return ISO_FORMAT;
                break;
            }
            case TAG('N','M'):
                if (n<5 || (q[4]&~7u)) return ISO_UNSUPPORTED;
                break; /* Never use the RR name for lookup or traversal. */
            case TAG('R','R'):
                if (n!=5) return ISO_FORMAT;
                if (q[4]&~0x89u) return ISO_UNSUPPORTED; /* only PX/NM/TF */
                break;
            case TAG('E','R'): {
                static const uint8_t rr[]="RRIP_1991A";
                if (n<8 || n!=8u+q[4]+q[5]+q[6]) return ISO_FORMAT;
                if (q[4]!=sizeof rr-1u || q[7]!=1) return ISO_UNSUPPORTED;
                for (unsigned j=0;j<sizeof rr-1u;++j) if(q[8+j]!=rr[j]) return ISO_UNSUPPORTED;
                break;
            }
            case TAG('C','E'):
                if (n!=28 || next.len || !dual32(q+4) || !dual32(q+12) || !dual32(q+20))
                    return ISO_FORMAT;
                next.lba=le32(q+4); next.off=le32(q+12); next.len=le32(q+20);
                if (next.lba<v->first_data_lba || next.lba>=v->blocks || next.off>=ISO_BLOCK ||
                    !next.len || next.len>ISO_BLOCK-next.off) return ISO_RANGE;
                break;
            default: return ISO_UNSUPPORTED; /* SL, PN, CL, PL, RE, etc. */
            }
        }
        if (!next.len) return ISO_OK;
        for (unsigned i=0;i<followed;++i)
            if(next.lba==seen[i].lba && next.off==seen[i].off && next.len==seen[i].len) return ISO_FORMAT;
        if (followed>=sizeof seen/sizeof seen[0]) return ISO_LIMIT;
        seen[followed++]=next;
        if (v->reader(v->ctx,next.lba,v->continuation)) return ISO_IO;
        buf=v->continuation+next.off; size=next.len;
    }
}
static iso_status decode(iso_fs *v, const uint8_t *p, size_t room, record *r) {
    if (room < 34 || p[0] < 34 || p[0] > room || (p[0] & 1u)) return ISO_FORMAT;
    size_t id = p[32], base = 33u + id + (id % 2 == 0);
    if (!id || base > p[0] || (id % 2 == 0 && p[33 + id] != 0)) return ISO_FORMAT;
    if (p[1] || p[26] || p[27] || (p[25] & ~3u))
        return ISO_UNSUPPORTED;
    if (!dual32(p + 2) || !dual32(p + 10) || !dual16(p + 28)) return ISO_FORMAT;
    if (le16(p + 28) != 1) return ISO_UNSUPPORTED;
    r->node.lba = le32(p + 2); r->node.size = le32(p + 10);
    r->node.directory = (uint8_t)((p[25] >> 1) & 1u); r->node.hidden = p[25] & 1u;
    if (!fits(v->blocks, r->node.lba, r->node.size) ||
        (r->node.size && r->node.lba < v->first_data_lba)) return ISO_RANGE;
    if (r->node.directory) {
        if (!r->node.size || r->node.size % ISO_BLOCK) return ISO_FORMAT;
        if (r->node.size / ISO_BLOCK > ISO_DIR_BLOCK_MAX) return ISO_LIMIT;
    }
    iso_status su = system_use(v, p+base, p[0]-base, r->node.directory);
    if (su != ISO_OK) return su;
    r->special = NO_SPECIAL;
    if (id == 1 && p[33] < 2) {
        if (!r->node.directory) return ISO_FORMAT;
        r->special = p[33]; r->name.text[0] = 0; r->name.version = 0;
        return ISO_OK;
    }
    return name_key(p + 33, id, 1, r->node.directory, &r->name);
}
typedef struct {
    const key *key;
    iso_node answer;
    uint16_t version;
    unsigned have, duplicate, dir_file_conflict;
} search;
static void select_entry(search *s, const record *r) {
    if (!s || !eq(s->key->text, r->name.text) ||
        (s->key->version && s->key->version != r->name.version)) return;
    if (s->have && s->answer.directory != r->node.directory) s->dir_file_conflict = 1;
    if (!s->have || s->version < r->name.version) {
        s->answer = r->node; s->version = r->name.version; s->have = 1; s->duplicate = 0;
    } else if (s->version == r->name.version) s->duplicate = 1;
}
/* ancestors[0] is root and [level] is the directory to scan. */
static iso_status scan(iso_fs *v, const iso_node *ancestors, unsigned level,
                       search *match, iso_visitor visit, void *ctx) {
    iso_node dir = ancestors[level];
    unsigned ordinal = 0;
    for (uint32_t i = 0; i < dir.size / ISO_BLOCK; ++i) {
        if (v->reader(v->ctx, dir.lba + i, v->block)) return ISO_IO;
        size_t o = 0;
        while (o < ISO_BLOCK) {
            uint8_t n = v->block[o];
            if (!n) {
                if (!all_zero(v->block + o, ISO_BLOCK - o)) return ISO_FORMAT;
                break;
            }
            record r;
            iso_status st = decode(v, v->block + o, ISO_BLOCK - o, &r);
            if (st != ISO_OK) return st;
            if (ordinal < 2) {
                if (r.special != ordinal || i != 0) return ISO_FORMAT;
                iso_node expected = ancestors[ordinal && level ? level - 1u : level];
                if (!same_extent(expected, r.node)) return ISO_FORMAT;
            } else {
                if (r.special != NO_SPECIAL) return ISO_FORMAT;
                /* No ordinary entry may alias or cover an ancestor directory. */
                for (unsigned j = 0; j <= level; ++j)
                    if (overlap(r.node, ancestors[j])) return ISO_FORMAT;
                select_entry(match, &r);
                if (visit) {
                    iso_entry e; e.node = r.node; e.version = r.name.version;
                    size_t j = 0; do { e.name[j] = r.name.text[j]; } while (r.name.text[j++] != 0);
                    if (visit(ctx, &e)) return ISO_STOP;
                }
            }
            ++ordinal; o += n;
        }
    }
    return ordinal >= 2 ? ISO_OK : ISO_FORMAT;
}
iso_status iso_mount(iso_fs *v, iso_sector_reader reader, void *ctx, uint32_t blocks) {
    if (!v) return ISO_ARGUMENT;
    v->live = 0; v->reader = reader; v->ctx = ctx; v->blocks = blocks;
    v->first_data_lba = VD_FIRST + 1u;
    if (!reader) return ISO_ARGUMENT;
    if (blocks < VD_FIRST + 2u) return ISO_RANGE;
    unsigned primary = 0, terminated = 0;
    uint32_t tables[4] = {0,0,0,0}, table_bytes = 0;
    for (unsigned i = 0; i < ISO_DESCRIPTOR_MAX; ++i) {
        uint32_t lba = VD_FIRST + i;
        if (lba >= v->blocks) return ISO_RANGE;
        if (reader(ctx, lba, v->block)) return ISO_IO;
        const uint8_t *p = v->block;
        if (p[1]!='C' || p[2]!='D' || p[3]!='0' || p[4]!='0' || p[5]!='1' || p[6]!=1)
            return ISO_FORMAT;
        if (p[0] == 255) {
            if (!primary) return ISO_FORMAT;
            v->first_data_lba = lba + 1u; terminated = 1; break;
        }
        if (p[0] == 0 || p[0] == 2) continue; /* boot/supplementary namespace not mounted */
        if (p[0] != 1) return ISO_UNSUPPORTED;
        if (++primary != 1 || p[7] != 0 || p[881] != 1) return ISO_FORMAT;
        if (!dual32(p + 80) || !dual16(p + 120) || !dual16(p + 124) ||
            !dual16(p + 128) || !dual32(p + 132)) return ISO_FORMAT;
        if (le16(p+120)!=1 || le16(p+124)!=1 || le16(p+128)!=ISO_BLOCK) return ISO_UNSUPPORTED;
        uint32_t count = le32(p + 80);
        if (count > blocks || count <= lba + 1u) return ISO_RANGE;
        v->blocks = count;
        table_bytes = le32(p+132);
        tables[0] = le32(p+140); tables[1] = le32(p+144);
        tables[2] = be32(p+148); tables[3] = be32(p+152);
        if (table_bytes < 10 || !tables[0] || !tables[2]) return ISO_FORMAT;
        record root;
        if (p[156] != 34) return ISO_FORMAT;
        iso_status st = decode(v, p + 156, 34, &root);
        if (st != ISO_OK) return st;
        if (root.special != 0) return ISO_FORMAT;
        v->root = root.node;
    }
    if (!terminated) return ISO_LIMIT;
    if (v->root.lba < v->first_data_lba) return ISO_RANGE;
    for (unsigned i = 0; i < 4; ++i) if (tables[i] &&
        (tables[i] < v->first_data_lba || !fits(v->blocks, tables[i], table_bytes))) return ISO_RANGE;
    iso_status st = scan(v, &v->root, 0, NULL, NULL, NULL);
    if (st == ISO_OK) v->live = 1;
    return st;
}
static int sep(unsigned c) { return c == '/' || c == '\\'; }
static iso_status resolve(iso_fs *v, const char *path, iso_node *anc, unsigned *depth) {
    if (!v || !v->live || !path) return ISO_ARGUMENT;
    size_t n = 0; while (n <= ISO_PATH_MAX && path[n]) ++n;
    if (!n) return ISO_ARGUMENT;
    if (n > ISO_PATH_MAX) return ISO_LIMIT;
    size_t i = 0; unsigned level = 0, components = 0; anc[0] = v->root;
    while (i < n) {
        while (i < n && sep((unsigned char)path[i])) {
            if (!anc[level].directory) return ISO_NOT_DIRECTORY;
            ++i;
        }
        if (i == n) break;
        if (!anc[level].directory) return ISO_NOT_DIRECTORY;
        size_t start = i; while (i < n && !sep((unsigned char)path[i])) ++i;
        if (++components > ISO_DEPTH_MAX) return ISO_LIMIT;
        key k;
        iso_status st = name_key((const uint8_t*)path + start, i - start, 0, 0, &k);
        if (st != ISO_OK) return ISO_ARGUMENT;
        search s; s.key = &k; s.have = 0; s.duplicate = 0; s.dir_file_conflict = 0; s.version = 0;
        st = scan(v, anc, level, &s, NULL, NULL);
        if (st != ISO_OK) return st;
        if (!s.have) return ISO_NOT_FOUND;
        if (s.duplicate || s.dir_file_conflict) return ISO_AMBIGUOUS;
        anc[++level] = s.answer;
    }
    *depth = level;
    return ISO_OK;
}
iso_status iso_lookup(iso_fs *v, const char *path, iso_node *out) {
    if (!out) return ISO_ARGUMENT;
    iso_node anc[ISO_DEPTH_MAX+1]; unsigned d;
    iso_status st = resolve(v, path, anc, &d);
    if (st == ISO_OK && anc[d].directory) st = scan(v,anc,d,NULL,NULL,NULL);
    if (st == ISO_OK) *out = anc[d];
    return st;
}
iso_status iso_list(iso_fs *v, const char *path, iso_visitor visit, void *ctx) {
    if (!visit) return ISO_ARGUMENT;
    iso_node anc[ISO_DEPTH_MAX+1]; unsigned d;
    iso_status st = resolve(v, path, anc, &d);
    if (st != ISO_OK) return st;
    if (!anc[d].directory) return ISO_NOT_DIRECTORY;
    /* Validate first so a malformed late record cannot yield partial results. */
    st = scan(v, anc, d, NULL, NULL, NULL);
    return st == ISO_OK ? scan(v, anc, d, NULL, visit, ctx) : st;
}
iso_status iso_read(iso_fs *v, const iso_node *f, uint32_t off, void *dst,
                    size_t cap, size_t *actual) {
    if (!actual) return ISO_ARGUMENT;
    *actual = 0;
    if (!v || !v->live || !f || (cap && !dst)) return ISO_ARGUMENT;
    if (f->directory) return ISO_IS_DIRECTORY;
    if (!fits(v->blocks,f->lba,f->size) || (f->size && f->lba < v->first_data_lba) ||
        off > f->size) return ISO_RANGE;
    size_t want = f->size - off;
    if (want > cap) want = cap;
    while (*actual < want) {
        uint32_t pos = off + (uint32_t)*actual;
        size_t in = pos % ISO_BLOCK, count = ISO_BLOCK - in;
        if (count > want - *actual) count = want - *actual;
        if (v->reader(v->ctx, f->lba + pos / ISO_BLOCK, v->block)) return ISO_IO;
        for (size_t i = 0; i < count; ++i) ((uint8_t*)dst)[*actual + i] = v->block[in + i];
        *actual += count;
    }
    return ISO_OK;
}
const char *iso_status_name(iso_status s) {
    switch (s) {
    case ISO_OK: return "ok"; case ISO_ARGUMENT: return "invalid argument/path";
    case ISO_IO: return "block I/O"; case ISO_FORMAT: return "malformed medium";
    case ISO_UNSUPPORTED: return "unsupported primary-tree feature"; case ISO_RANGE: return "outside extent/volume";
    case ISO_NOT_FOUND: return "not found"; case ISO_NOT_DIRECTORY: return "not a directory";
    case ISO_IS_DIRECTORY: return "is a directory"; case ISO_AMBIGUOUS: return "ambiguous name/version";
    case ISO_LIMIT: return "profile limit"; case ISO_STOP: return "visitor stopped";
    default: return "unknown";
    }
}
