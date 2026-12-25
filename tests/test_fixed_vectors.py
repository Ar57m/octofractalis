#!/usr/bin/env python3
"""Independent exact Cayley-Dickson product and right quotient."""
from fractions import Fraction as Q
from decimal import Decimal, localcontext
import subprocess,sys,random

def conj(a):return a[:1]+[-x for x in a[1:]]
def cd(a,b):
    if len(a)==1:return [a[0]*b[0]]
    n=len(a)//2
    A,B,C,D=a[:n],a[n:],b[:n],b[n:]
    return [x-y for x,y in zip(cd(A,C),cd(conj(D),B))]+[x+y for x,y in zip(cd(D,A),cd(B,conj(C)))]
def dec(x,scale):
    with localcontext() as ctx:
        ctx.prec=1500
        return str(Decimal(x)/Decimal(scale))

rng=random.Random(12024)
count=0
for d in [4,8]:
    for f in [4,8,16]:
        scale=1<<(f*32)
        cases=[]
        for i in range(70):
            # Dense fractional limbs, sparse near-zero values, and signed components.
            size=scale*3 if i<50 else 1<<rng.randrange(1,f*32)
            a=[rng.randrange(-size,size+1) for _ in range(d)]
            b=[rng.randrange(-size,size+1) for _ in range(d)]
            if not any(b):b[0]=1
            for op in ["mul","div"]:
                aa,bb=[Q(x,scale) for x in a],[Q(x,scale) for x in b]
                if op=="mul":expected=cd(aa,bb)
                else:expected=[x/sum(t*t for t in bb) for x in cd(aa,conj(bb))]
                cases.append((op+" "+" ".join(dec(x,scale) for x in a+b),expected,op))
        lines=subprocess.run([sys.argv[1],str(d),str(f)],input="\n".join(case[0] for case in cases)+"\n",text=True,capture_output=True,check=True).stdout.splitlines()
        assert len(lines)==len(cases)
        worst_mul=Q(0);worst_div=Q(0)
        for line,(source,expected,op) in zip(lines,cases):
            assert line!="ERR",(d,f,source)
            vals=list(map(Q,line.split()));assert len(vals)==d
            for actual,ref in zip(vals,expected):
                err=abs(actual-ref)*scale/max(1,abs(ref))
                if op=="mul":worst_mul=max(worst_mul,err);assert err<=d,(d,f,source,float(err))
                else:worst_div=max(worst_div,err);assert err<=4,(d,f,source,float(err))
        count+=len(cases)
        print(f"{d}D {f*32} bits: {len(cases)} exact product/quotient references; max normalized errors {float(worst_mul):.2f}/{float(worst_div):.2f} ulp")
print(f"PASS {count} high-dimensional fixed product/quotient cases")
