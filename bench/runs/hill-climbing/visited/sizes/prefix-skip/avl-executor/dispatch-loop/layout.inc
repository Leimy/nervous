/* Benchmark-only transform, after branch following and register allocation. */
static int remap(int r)
{
    /* Cycle the three call-clobbered GPRs so the hot dispatch's e and insn
     * use their original R18 and R19 assignments. R0 and linker R17 are fixed. */
    if(r==19) return 18;
    if(r==20) return 19;
    if(r==18) return 20;
    return r;
}

static void renaddr(Adr *a)
{
    switch(a->type){
    case D_REG: case D_OREG: case D_XPRE: case D_XPOST: case D_CONST: case D_DCONST:
        a->reg=remap(a->reg);
        break;
    case D_PAIR: case D_SHIFT: case D_EXTREG: case D_ROFF:
        sysfatal("unexpected embedded register operand in selected C function");
    }
}

static void gap(Prog *p, int bytes)
{
    Prog *q;
    for(; bytes>0; bytes-=4){
        q=prg();
        q->as=AWORD;
        q->to.type=D_CONST;
        q->to.offset=0xd503201f; /* ARM64 NOP, unreachable */
        q->link=p->link;
        p->link=q;
        p=q;
    }
}

/* Three hot loads of the executor pointer follow leaf calls. Verify the
 * cached register survives each callee, then keep that value in a GPR. */
static void resident(Prog *first, Prog *end)
{
    static char *leaves[]={"curfunc","curregs","curpc"};
    Prog *p,*q,*previous,*load;
    int i,r;
    r=-1;
    i=0;
    previous=P;
    for(p=first;p!=end && i<3;previous=p,p=p->link){
        if(p->as!=ABL) continue;
        if(!p->to.sym || strcmp(p->to.sym->name,leaves[i]))
            sysfatal("unexpected dispatch call %P",p);
        if(i==0){
            if(previous->as!=AMOV || previous->from.type!=D_REG ||
               previous->to.name!=D_PARAM || strcmp(previous->to.sym->name,"e"))
                sysfatal("missing cached pointer store %P",previous);
            r=previous->from.reg;
        }else if(previous->as!=AMOV || previous->from.type!=D_REG ||
                 previous->from.reg!=r || previous->to.type!=D_REG || previous->to.reg!=0)
            sysfatal("unexpected pointer argument %P",previous);
        load=p->link;
        if(load->as!=AMOV || load->from.name!=D_PARAM || !load->from.sym ||
           strcmp(load->from.sym->name,"e") || load->to.type!=D_REG ||
           (i<2 && load->to.reg!=r))
            sysfatal("unexpected post-call load %P",load);
        for(q=firstp;q!=P;q=q->link)
            if(q->as==ATEXT && q->from.sym==p->to.sym)break;
        if(q==P) sysfatal("leaf missing");
        for(q=q->link;q!=P && q->as!=ATEXT;q=q->link){
            if(q->as==ABL || q->to.reg==r || q->from.reg==r || q->from3.reg==r || q->reg==r)
                sysfatal("leaf uses cached register: %P",q);
        }
        load->from.type=D_REG;
        load->from.name=D_NONE;
        load->from.sym=S;
        load->from.offset=0;
        load->from.reg=r;
        load->from.class=0;
        load->optab=0;
        i++;
    }
    if(i!=3) sysfatal("only %d post-call reloads",i);
}

static void dispatchstudy(void)
{
    Prog *p,*prev,*first,*last,*table,*target,*barrier;
    char *s;
    int n,rename,inside,g,slot,pad,spill;
    s=getenv("dispatchgap");
    pad=s!=nil && *s!=0;
    g=pad ? atoi(s) : 0;
    s=getenv("dispatchspill");
    spill=s!=nil && atoi(s)!=0;
    if(!pad && !spill) return;
    s=getenv("dispatchreg");
    rename=s!=nil && atoi(s)!=0;
    s=getenv("dispatchinside");
    inside=s!=nil && atoi(s)!=0;
    if(g<0 || g>128 || g%4) sysfatal("invalid gap size");
    first=last=table=prev=P;
    for(p=firstp;p!=P;p=p->link){
        if(p->as==ATEXT && p->from.sym && strcmp(p->from.sym->name,"run")==0){
            if(first!=P) sysfatal("ambiguous run");
            first=p;
            last=prev;
        }else if(first!=P && p->as==ATEXT) break;
        if(first!=P && p->as==ACASE) table=p;
        prev=p;
    }
    if(first==P || last==P || p==P || table==P) sysfatal("missing dispatch boundaries");
    /* last is the predecessor of run, prev its last instruction. */
    if(spill) resident(first,prev->link);
    if(rename){
        for(p=first->link;p!=prev->link;p=p->link){
            renaddr(&p->from); renaddr(&p->from3); renaddr(&p->to);
            /* Only F0 and F1 occur in this function. */
            if((p->from.type==D_FREG || p->to.type==D_FREG) && remap(p->reg)!=p->reg)
                sysfatal("unexpected floating register");
            p->reg=remap(p->reg);
        }
    }
    if(inside){
        /* Opcode 2 is tuple. Put the gap after the nearest preceding
         * unconditional transfer, so no execution path acquires NOPs. */
        p=table->link;
        for(slot=0;slot<2;slot++) p=p->link;
        if(p->as!=ABCASE || p->cond==P) sysfatal("missing tuple branch");
        target=p->cond;
        barrier=P;
        for(p=first->link;p!=target && p!=prev->link;p=p->link)
            if(p->as==AB || p->as==ARET) barrier=p;
        if(p!=target || barrier==P) sysfatal("no safe interior gap");
        last=barrier;
    }
    s=getenv("dispatchbudget");
    n=pad ? (s!=nil && *s ? atoi(s) : 128)-g : 0;
    if(n<0 || n%4 || n>512) sysfatal("invalid trailing gap");
    gap(prev,n);
    gap(last,g);
}
