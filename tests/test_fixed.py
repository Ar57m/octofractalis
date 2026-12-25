#!/usr/bin/env python3
"""Independent exact Python integer/Fraction oracle; no runtime dependency."""
import random, subprocess, sys
from fractions import Fraction
from decimal import Decimal, localcontext
from math import isqrt
probe=sys.argv[1]
rng=random.Random(12345)
total=0
def dec(a,scale):
    with localcontext() as ctx:
        ctx.prec=1500
        return str(Decimal(a)/Decimal(scale))
for f,ints in [(4,1),(4,2),(8,2),(16,2)]:
    bits=f*32; scale=1<<bits; n=(f+ints)*32; limit=1<<(n-1); mask=(1<<n)-1
    cases=[]
    def add(op,a,b=None):
        x=int(Fraction(a)*scale)
        y=int(Fraction(b)*scale) if b is not None else None
        result=None
        if -limit<=x<limit and (y is None or -limit<=y<limit):
            if op=="parse":result=x
            elif op=="add":result=x+y
            elif op=="sub":result=x-y
            elif op=="mul":result=int(Fraction(x*y,scale))
            elif op=="div" and y:result=int(Fraction(x*scale,y))
            elif op=="mod" and y:result=x%y
            elif op=="round":result=(1 if x>=0 else -1)*((abs(x)+scale//2)//scale)*scale
            elif op=="sqrt" and x>=0:result=isqrt(x*scale)
        if result is not None and not -limit<=result<limit:result=None
        cases.append((f"{op} {a}"+(f" {b}" if b is not None else ""),result))
    for x in ["0","-0.1","1e-30","-2.123456789012345678901234567890123456789","1e9","-2147483648","1e100","-.00000000000000001","9.99999999999999999999","1.2345e-20"]:
        add("parse",x)
    for a,b in [(limit-1,1),(-limit,-1),(limit-1,scale),(scale,0),(scale,1),(scale,scale),(-limit,scale),(-limit,-scale),(scale,2*scale)]:
        for op in ["add","sub","mul","div","mod"]:add(op,dec(a,scale),dec(b,scale))
    for i in range(350):
        a=rng.randrange(-limit,limit) if i%3==0 else rng.randrange(-5*scale,5*scale)
        b=rng.randrange(-limit,limit) if i%4==0 else rng.randrange(-5*scale,5*scale)
        if i%7==0:b=rng.randrange(1,1000)
        for op in ["add","sub","mul","div","mod"]:add(op,dec(a,scale),dec(b,scale))
        add("sqrt",dec(abs(a)%limit,scale));add("round",dec(a,scale))
    for i in range(250):
        # Exercise quotient estimation, normalization, sparse limbs and near-power-of-two denominators.
        shift=rng.randrange(n-1)
        b=(1<<shift)+rng.randrange(-min(1<<shift,257),257)
        if i%3==0:b=(rng.randrange(1,1<<32)<<(32*rng.randrange(f+ints-1)))
        b=max(1,min(limit-1,b))
        a=rng.randrange(-limit,limit)
        if i%2:b=-b
        if i%5==0:a=rng.randrange(-1024,1024)
        for op in ("mul","div","mod"):add(op,dec(a,scale),dec(b,scale))
    # Convert binary floating-point exactly, including subnormals and signed boundaries.
    doubles=[0.,-0.,1.,-1.,0.1,-0.1,2.**(ints*32-1),-2.**(ints*32-1),float.fromhex('0x0.0000000000001p-1022')]
    doubles += [(-1 if i%2 else 1)*rng.random()*2.**rng.randrange(-1074,1000) for i in range(300)]
    for x in doubles:
        raw=int(Fraction(x)*scale)
        cases.append(("double "+x.hex(),raw if -limit<=raw<limit else None))
    cases += [("double inf",None),("double nan",None)]
    result=subprocess.run([probe,str(f),str(ints)],input="\n".join(c[0] for c in cases)+"\n",text=True,capture_output=True,check=True).stdout.splitlines()
    assert len(result)==len(cases),(len(result),len(cases))
    for (line,expected),actual in zip(cases,result):
        if expected is None:assert actual=="ERR",(f,ints,line,actual,expected)
        else:
            raw,printed=actual.split()
            assert int(raw,16)==expected&mask,(f,ints,line,actual,expected)
            assert Fraction(printed)*scale==expected,(f,ints,line,printed,expected)
    total+=len(cases)
print(f"PASS {total} exact arithmetic/decimal cases")
