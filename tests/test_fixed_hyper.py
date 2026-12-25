#!/usr/bin/env python3
import random,subprocess,sys
from fractions import Fraction
from decimal import Decimal,getcontext
import mpmath as mp
mp.mp.dps=240
getcontext().prec=1000
rng=random.Random(219)
count=0
for f in (4,8,16):
    scale=1<<(32*f)
    least=str(Decimal(1)/Decimal(scale))
    cases=[]
    for op in ("mul","div","norm","exp","log","sqrt","sin","cos","tan","sinh","cosh","tanh"):
        for x,y in [("0.7","-0.3"),("-2","0"),("0",least),(least,least),("-1",least),("0.0000000001","-0.0000000001")]+[(str(rng.uniform(-3,3)),str(rng.uniform(-3,3))) for _ in range(8)]:
            u,v=(least,least) if op=="div" and x==least else ("1.732","-0.333")
            cases.append((op,x,y,u,v))
    lines=subprocess.run([sys.argv[1],str(f)],input="\n".join(" ".join(c) for c in cases)+"\n",text=True,capture_output=True,check=True).stdout.splitlines()
    assert len(lines)==len(cases)
    def value(x):return mp.mpf(int(Fraction(x)*scale))/scale
    worst=0
    for (op,x,y,u,v),line in zip(cases,lines):
        assert line!="ERR",(f,op,x,y)
        a=mp.mpc(value(x),value(y));b=mp.mpc(value(u),value(v))
        if op=="div":ref=a/b
        elif op=="mul":ref=a*b
        elif op=="norm":ref=mp.mpc(abs(a),0)
        else:ref=getattr(mp,op)(a)
        got=tuple(map(mp.mpf,line.split()))
        for actual,expected in zip(got,(ref.real,ref.imag)):
            err=abs(actual-expected)*scale/max(1,abs(expected))
            worst=max(worst,err)
            assert err<4,(f,op,x,y,mp.nstr(err))
    count+=len(cases)
    print(f"{32*f} bits: {len(cases)} high-precision complex cases, max component normalized error {float(worst):.2f} ulp")
print(f"PASS {count} fixed complex cases")
