/* Experimental, included only by the isolated executor. Ordinary tuples:
 * branch {size, bitmap, child...}, leaf {key, value}. Index with the low
 * nibble first. After eight levels exact collisions use AVL forks.
 * No managed address survives a request to collect. */
enum {
    Hdepth = 8,
};

typedef struct Hpath Hpath;
struct Hpath {
    NvTerm *p;
    uint bit;
    int index, n;
};

#define Hsmall(x) (((NvTerm)(x)<<2)|NvTagint)
#define Hpair(x) (NvBoxed(x) && NvBoxptr(x)[0] == NvHdr(Btuple,2))

static uint
hword(uvlong v)
{
    uint x;

    x = (uint)v ^ ((uint)(v>>32)*0x9e3779b9U);
    return (x ^ (x>>16))*0x9e3779b1U;
}

/* Hash all bytes, including embedded zeroes. Fold 8 bytes per visit in
 * a fixed byte order. The final mixing spreads suffix differences into
 * the low bits used by the first level. */
static uint
hfinish(uint h)
{
    h = (h ^ (h>>16))*0x85ebca6bU;
    h = (h ^ (h>>13))*0xc2b2ae35U;
    return h ^ (h>>16);
}

static uint
hbytes(uchar *s, uvlong n, uint h)
{
    uint a, b;

    h ^= hword(n);
    while(n>=8){
        a = s[0] | (uint)s[1]<<8 | (uint)s[2]<<16 | (uint)s[3]<<24;
        b = s[4] | (uint)s[5]<<8 | (uint)s[6]<<16 | (uint)s[7]<<24;
        h = (h ^ a)*0x9e3779b1U;
        h = ((h<<13 | h>>19) ^ b)*0x85ebca77U;
        s += 8;
        n -= 8;
    }
    while(n-- != 0)
        h = (h ^ *s++)*16777619U;
    return hfinish(h);
}

/* A list tail costs a visit but no stack frame or depth. The budget
 * belongs to the operation, so retries start from the same roots.
 * Bound expansion of recursively shared terms without rejecting the
 * key. The residual equivalence class uses exact ordered comparison. */
enum { Hstructure = 65536 };

static int
hhash(NvTerm t, NvWork *w, int depth, int *left, uint *result)
{
    NvTerm *p;
    uchar *s;
    int i, n, kind;
    uint h, part;
    uvlong len;

    if(depth>NvMaxtermdepth) return -1;
    if(*left==0){
        *result = 0;
        return 0;
    }
    --*left;
    w->count++;
    if(w->max && w->count>w->max) return -1;
    if((t&NvTagmask) == NvTagint){
        *result = hword((vlong)t>>2);
        return 0;
    }
    kind = nvtermkind(t);
    h = 0x811c9dc5U ^ (uint)kind;
    switch(kind){
    case Vint:
        h = hword(nvtermint(t));
        break;
    case Vfloat:
        h ^= hword(nvtermfloat(t)==0 ? 0 : NvBoxptr(t)[1]);
        break;
    case Vref:
        h ^= hword(NvBoxptr(t)[1])*33U ^ hword(NvBoxptr(t)[2]);
        break;
    case Vpid:
        h ^= hword(t);
        break;
    case Vatom:
        s = (uchar*)nvtermatom(t);
        for(len=0; s[len]!=0; len++)
            h = (h ^ s[len])*16777619U;
        w->count += (len+7)/8;
        if(w->max && w->count>w->max) return -1;
        break;
    case Vbin:
        s = nvbinbytes(t);
        len = nvbinlen(t);
        w->count += (len+7)/8;
        if(w->max && w->count>w->max) return -1;
        h = hbytes(s, len, h);
        break;
    case Vlist:
        while(NvBoxptr(t)[0]==NvHdr(Blist,2) && *left){
            p = NvBoxptr(t);
            if(hhash(p[1], w, depth+1, left, &part)<0) return -1;
            h = (h ^ part)*16777619U;
            t = p[2];
            if(!*left) break;
            --*left;
            w->count++;
            if(w->max && w->count>w->max) return -1;
        }
        h = hfinish(h);
        break;
    case Vtuple: case Vfun:
        p = NvBoxptr(t);
        n = NvHdrlen(*p);
        h ^= hword(n);
        for(i=1; i<=n && *left; i++){
            if(hhash(p[i], w, depth+1, left, &part)<0) return -1;
            h = (h ^ part)*16777619U;
        }
        break;
    default:
        return -1;
    }
    *result = h;
    return 0;
}

static int
hkey(NvTerm t, NvWork *w, uint *result)
{
    int left;

    if((t&NvTagmask)==NvTagint){
        w->count++;
        *result = hword((vlong)t>>2);
        return 0;
    }
    left = Hstructure;
    return hhash(t, w, 1, &left, result);
}

static int
hpop(uint x)
{
    x -= (x>>1)&0x5555U;
    x = (x&0x3333U) + ((x>>2)&0x3333U);
    x = (x+(x>>4))&0x0f0fU;
    return (x+(x>>8))&31;
}

static int
herror(char *err, int nerr, char *s)
{
    snprint(err,nerr,"%s",s);
    return -1;
}

/* Exact reservation for the planned update. Nothing in the plan is
 * reachable from the actor until this succeeds. */
static int
hreserve(NvExec *e, int retry, uvlong words, NvTerm **dst, char *err, int nerr)
{
    NvHeap *heap;
    uvlong limit;

    heap = &e->heap;
    limit = heap->maxwords ? heap->maxwords : ~0ULL;
    if((e->gcstress && !retry) || e->nstack>limit ||
       heap->words>limit-e->nstack || words>limit-e->nstack-heap->words ||
       heap->cur==nil || words>heap->cur->cap-heap->cur->top ||
       heap->words>heap->cur->cap || words>heap->cur->cap-heap->words){
        if(retry) return herror(err,nerr,"system_limit");
        e->gcneed = words;
        e->gcpending = 1;
        return PrepCollect;
    }
    *dst = nvheapalloc(heap,words);
    if(*dst==nil)
        return herror(err,nerr,nvheapexhausted(heap) ? "system_limit" : "out_of_memory");
    return 0;
}

/* Full-hash collisions use a leaf-oriented AVL tree. The two child
 * slots are in exactly the same positions as in a sparse branch, so
 * folding needs no collision path. A fork stores {height, max, l, r}.
 * The separator is max(l). No deleted key survives as a separator.
 *
 * The minimum leaf count at height h is F(h+2). Even a map filling
 * the 61-bit size field cannot reach height 96. Each level contributes
 * at most three planned forks (a double rotation). Only collision
 * operations need this stack frame. New edges are integer word offsets
 * while planning, old edges are immutable boxed tuples. */
enum { Hlevels = 96 };
typedef struct Hplan Hplan;
struct Hplan {
    int used;
    NvTerm buf[3+5*(1+3*Hlevels)];
};

static NvTerm *
hview(Hplan *s, NvTerm t)
{
    if(NvBoxed(t)) return NvBoxptr(t);
    if((t&NvTagmask)==NvTagint && (t>>2)<s->used)
        return s->buf+(t>>2);
    return nil;
}

/* Only children read from our own plan may be offsets. Validate
 * children of heap objects as boxed terms before following them. */
static int
hheight(Hplan *s, NvTerm t)
{
    NvTerm *p;
    uvlong h;

    p = hview(s,t);
    if(p==nil) return -1;
    if(p[0]==NvHdr(Btuple,2)) return 0;
    if(p[0]!=NvHdr(Btuple,4) || (p[1]&NvTagmask)!=NvTagint ||
       (NvBoxed(t) && (!NvBoxed(p[3]) || !NvBoxed(p[4])))) return -1;
    h = p[1]>>2;
    return h>0 && h<Hlevels ? (int)h : -1;
}

static NvTerm
hmaxkey(Hplan *s, NvTerm t)
{
    NvTerm *p;

    p = hview(s,t);
    return p[0]==NvHdr(Btuple,2) ? p[1] : p[2];
}

static NvTerm
hjoin(Hplan *s, NvTerm l, NvTerm r)
{
    int a, b;
    NvTerm *p;

    a = hheight(s,l);
    b = hheight(s,r);
    if(a<0 || b<0 || a-b>1 || b-a>1 || s->used+5>nelem(s->buf))
        return NvNil;
    p = s->buf+s->used;
    s->used += 5;
    p[0] = NvHdr(Btuple,4);
    p[1] = Hsmall(1+(a>b ? a : b));
    p[2] = hmaxkey(s,r);
    p[3] = l;
    p[4] = r;
    return Hsmall(s->used-5);
}

static NvTerm
hbalance(Hplan *s, NvTerm l, NvTerm r)
{
    int a, b;
    NvTerm *p, *m, x, y;

    a = hheight(s,l);
    b = hheight(s,r);
    if(a<0 || b<0 || a-b>2 || b-a>2) return NvNil;
    if(a==b+2){
        p = hview(s,l);
        if(hheight(s,p[3])>=hheight(s,p[4]))
            return hjoin(s,p[3],hjoin(s,p[4],r));
        if(hheight(s,p[4])<=0) return NvNil;
        m = hview(s,p[4]);
        x = hjoin(s,p[3],m[3]);
        y = hjoin(s,m[4],r);
        return hjoin(s,x,y);
    }
    if(b==a+2){
        p = hview(s,r);
        if(hheight(s,p[4])>=hheight(s,p[3]))
            return hjoin(s,hjoin(s,l,p[3]),p[4]);
        if(hheight(s,p[3])<=0) return NvNil;
        m = hview(s,p[3]);
        x = hjoin(s,l,m[3]);
        y = hjoin(s,m[4],p[4]);
        return hjoin(s,x,y);
    }
    return hjoin(s,l,r);
}

static NvTerm
hlink(NvTerm *base, NvTerm t)
{
    return NvBoxed(t) ? t : (NvTerm)(uintptr)(base+(t>>2));
}

/* The outer path points to a terminal fork, or a single leaf that
 * just collided. On deletion the last remaining pair becomes an
 * ordinary leaf again. The next delete uses normal HAMT pruning. */
static int
hcollision(NvExec *e, NvInsn *in, int retry, vlong *out, char *err, int nerr,
    Hpath *path, int d, uint hash, uvlong words, NvWork *work)
{
    Hplan s;
    NvTerm sibling[Hlevels], *args, *p, *dst, t, leaf, result, key;
    int right[Hlevels], depth, i, j, a, b, h, cmp, delta, rc;

    args = curregs(e)+in->b;
    key = args[1];
    t = path[d].p[3+path[d].index];
    s.used = 0;
    depth = 0;
    while(!Hpair(t)){
        h = hheight(&s,t);
        if(h<=0 || depth==Hlevels) goto bad;
        p = NvBoxptr(t);
        a = hheight(&s,p[3]);
        b = hheight(&s,p[4]);
        if(a<0 || b<0 || a-b>1 || b-a>1 || h!=1+(a>b?a:b)) goto bad;
        cmp = nvtermcomparew(key,hmaxkey(&s,p[3]),work);
        if(cmp==NvTermlimit || (work->max && work->count>work->max)) goto exceeded;
        right[depth] = cmp>0;
        sibling[depth] = p[4-right[depth]];
        t = p[3+right[depth]];
        depth++;
    }
    cmp = nvtermcomparew(key,NvBoxptr(t)[1],work);
    if(cmp==NvTermlimit || (work->max && work->count>work->max)) goto exceeded;
    if(in->op==Ohget || (in->op==Ohremove && cmp)){
        *out = in->op==Ohremove ? args[0] : (cmp ? cachedfalse : t);
        e->work.count += work->count;
        return 0;
    }
    if(in->op==Ohremove){
        if(depth==0) goto bad;
        result = sibling[--depth];
        delta = -1;
    }else{
        delta = cmp!=0;
        s.buf[0] = NvHdr(Btuple,2);
        s.buf[1] = cmp ? key : NvBoxptr(t)[1];
        s.buf[2] = args[2];
        s.used = 3;
        leaf = Hsmall(0);
        if(cmp<0) result = hjoin(&s,leaf,t);
        else if(cmp>0) result = hjoin(&s,t,leaf);
        else result = leaf;
    }
    while(depth>0){
        i = --depth;
        if(right[i]) result = hbalance(&s,sibling[i],result);
        else result = hbalance(&s,result,sibling[i]);
        if(result==NvNil) goto bad;
    }
    if(result==NvNil) goto bad;
    for(i=0; i<=d; i++){
        if(delta>0 && (path[i].p[1]>>2)==NvMaxsmall) goto exceeded;
        if(delta<0 && (path[i].p[1]>>2)<2) goto bad;
    }

    /* Copy the plan and resolve only its edge fields. A small integer
     * key or value is always data and must never be relocated. */
    words += s.used+4*(Hdepth-1-d);
    rc = hreserve(e,retry,words,&dst,err,nerr);
    if(rc) return rc;
    if(s.used) memmove(dst,s.buf,s.used*sizeof *dst);
    for(i=in->op==Ohput ? 3 : 0; i<s.used; i+=5)
        for(j=i+3; j<=i+4; j++)
            dst[j] = hlink(dst,dst[j]);
    result = hlink(dst,result);
    dst += s.used;
    for(i=Hdepth-1; i>d; i--){
        dst[0] = NvHdr(Btuple,3);
        dst[1] = Hsmall(2);
        dst[2] = Hsmall(1U<<((hash>>(i*4))&15));
        dst[3] = result;
        result = (NvTerm)(uintptr)dst;
        dst += 4;
    }
    for(i=d; i>=0; i--){
        memmove(dst,path[i].p,(path[i].n+3)*sizeof *dst);
        dst[1] += 4*delta;
        dst[3+path[i].index] = result;
        result = (NvTerm)(uintptr)dst;
        dst += path[i].n+3;
    }
    e->work.count += work->count+words;
    *out = result;
    return 0;
bad:
    return herror(err,nerr,"bad_hamt");
exceeded:
    return herror(err,nerr,"system_limit");
}

/* Start from the root on every retry. Record just the spine, including
 * the insertion position in a sparse node. Validate lengths before using
 * a bitmap or an index, even for user-constructed terms. */
static int
hamtop(NvExec *e, NvInsn *in, int retry, vlong *out, char *err, int nerr)
{
    Hpath path[Hdepth], *q;
    NvTerm *args, *p, *dst, tree, key, child, leaf, result, size;
    NvWork work;
    uvlong words;
    uint hash, other, bits, bit, a, b;
    int op, i, n, d, split, cmp, delta, shift, rc, change, prune;

    args = curregs(e)+in->b;
    tree = args[0];
    key = args[1];
    op = in->op;
    if(op == Ohslot){
        if(!NvBoxed(tree) || NvHdrkind(NvBoxptr(tree)[0]) != Btuple ||
           (key&NvTagmask) != NvTagint)
            goto bad;
        p = NvBoxptr(tree);
        *out = (key>>2) < NvHdrlen(*p) ? p[1+(key>>2)] : cachedfalse;
        return 0;
    }
    work.max = e->work.max;
    work.count = 0;
    if(hkey(key,&work,&hash)<0) goto exceeded;
    child = tree;
    leaf = NvNil;
    words = 0;
    other = 0;
    split = -1;
    for(d=0; ; d++){
        if(!NvBoxed(child)) goto bad;
        p = NvBoxptr(child);
        if(NvHdrkind(*p) != Btuple || NvHdrlen(*p)<2 ||
           NvHdrlen(*p)>2+16) goto bad;
        n = NvHdrlen(*p)-2;
        if((p[1]&NvTagmask)!=NvTagint || (p[1]>>2)>NvMaxsmall ||
           (p[2]&NvTagmask)!=NvTagint || (p[2]>>2)>65535) goto bad;
        bits = p[2]>>2;
        if((p[1]>>2)<n || (n==0 && (d || p[1]!=Hsmall(0)))) goto bad;
        q = path+d;
        q->p = p;
        q->n = n;
        words += n+3;
        work.count++;
        i = (hash>>(4*d))&15;
        bit = 1U<<i;
        q->bit = bit;
        if(bits==65535){
            if(n!=16) goto bad;
        }else{
            if(hpop(bits)!=n) goto bad;
            i = hpop(bits&(bit-1));
        }
        q->index = i;
        if(!(bits&bit)) break;
        child = p[3+i];
        if(!Hpair(child)){
            if(d==Hdepth-1)
                return hcollision(e,in,retry,out,err,nerr,path,d,hash,words,&work);
            continue;
        }
        cmp = nvtermequalw(key,NvBoxptr(child)[1],&work);
        if(cmp < 0) goto exceeded;
        if(cmp)
            leaf = child;
        else if(op==Ohput){
            if(hkey(NvBoxptr(child)[1],&work,&other)<0) goto exceeded;
            if(other==hash)
                return hcollision(e,in,retry,out,err,nerr,path,d,hash,words,&work);
            if(((hash^other)&((1ULL<<(4*(d+1)))-1))!=0) goto bad;
            split = d+1;
            while(split < Hdepth && (((hash^other)>>(4*split))&15)==0)
                split++;
            words += 5+4*(split-d-1);
        }
        break;
    }

    if(op==Ohget || (op==Ohremove && leaf==NvNil)){
        result = op==Ohremove ? tree : (leaf==NvNil ? cachedfalse : leaf);
        goto complete;
    }
    /* delta changes every size. change affects the number of slots in
     * the deepest copied node only. Empty branches disappear on delete. */
    delta = op==Ohremove ? -1 : leaf==NvNil;
    if(op==Ohremove){
        while(d>0 && path[d].n==1){
            words -= 4;
            d--;
        }
        words--;
        change = -1;
    }else{
        change = delta && split<0;
        words += change+3;
    }
    for(i=0; i<=d; i++){
        size = path[i].p[1]>>2;
        if(delta>0 && size==NvMaxsmall) goto exceeded;
        if(delta<0 && (size<1 || (size==1 && i<d))) goto bad;
    }
    if(work.max && work.count>work.max) goto exceeded;
    rc = hreserve(e,retry,words,&dst,err,nerr);
    if(rc) return rc;
    work.count += words;
    result = NvNil;
    if(op==Ohput){
        dst[0] = NvHdr(Btuple,2);
        dst[1] = leaf==NvNil ? key : NvBoxptr(leaf)[1];
        dst[2] = args[2];
        result = (NvTerm)(uintptr)dst;
        dst += 3;
        if(split>=0){
            a = 1U<<((hash>>(split*4))&15);
            b = 1U<<((other>>(split*4))&15);
            dst[0] = NvHdr(Btuple,4);
            dst[1] = Hsmall(2);
            dst[2] = Hsmall(a|b);
            dst[3] = a<b ? result : child;
            dst[4] = a<b ? child : result;
            result = (NvTerm)(uintptr)dst;
            dst += 5;
            for(i=split-1; i>d; i--){
                dst[0] = NvHdr(Btuple,3);
                dst[1] = Hsmall(2);
                dst[2] = Hsmall(1U<<((hash>>(i*4))&15));
                dst[3] = result;
                result = (NvTerm)(uintptr)dst;
                dst += 4;
            }
        }
    }
    for(; d>=0; d--){
        q = path+d;
        p = q->p;
        n = q->n;
        i = q->index;
        if(change==0){
            memmove(dst,p,(n+3)*sizeof *p);
            dst[3+i] = result;
        }else{
            dst[0] = NvHdr(Btuple,n+2+change);
            dst[2] = p[2] ^ ((NvTerm)q->bit<<2);
            if(i) memmove(dst+3,p+3,i*sizeof *p);
            prune = change<0;
            if(!prune) dst[3+i] = result;
            shift = n-i-prune;
            if(shift) memmove(dst+3+i+1-prune,p+3+i+prune,shift*sizeof *p);
        }
        dst[1] = p[1]+4*delta;
        result = (NvTerm)(uintptr)dst;
        dst += n+3+change;
        change = 0;
    }
complete:
    if((op==Ohget || (op==Ohremove && leaf==NvNil)) &&
       work.max && work.count>work.max) goto exceeded;
    e->work.count += work.count;
    *out = result;
    return 0;
bad:
    return herror(err,nerr,"bad_hamt");
exceeded:
    return herror(err,nerr,"system_limit");
}
