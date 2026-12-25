#!/usr/bin/env python3
"""Optional independent mpmath oracle for elementary scalar functions."""
import subprocess,sys,random
import mpmath as mp
from decimal import Decimal,getcontext
getcontext().prec=1000
mp.mp.dps=240
rng=random.Random(72)
total=0
for f in (4,8,16):
    scale=mp.mpf(2)**(32*f)
    cases=[]
    for op in ("sin","cos","atan","exp","log"):
        for v in ["0.01","0.5","1","2","3.1415926535897932384626433832795","8","20"]+[str(rng.uniform(.01,8)) for _ in range(8)]:
            cases.append((op,v))
            if op!="log":cases.append((op,"-"+v))
    for op,values in {
        "sin":["1e-30","-1e-30","1000000000000000000.123","-9223372036854775807"],
        "cos":["1e-30","1000000000000000000.123","9223372036854775807"],
        "log":[str(Decimal(1)/Decimal(2)**(32*f)),str(Decimal(2)/Decimal(2)**(32*f)),"9223372036854775807"],
        "exp":["-100","-200","42","-0.0000000000000000001"],
        "atan":["1e-30","9223372036854775807","-9223372036854775807"]
    }.items():cases.extend((op,v) for v in values)
    result=subprocess.run([sys.argv[1],str(f),"2"],input="\n".join(" ".join(c) for c in cases)+"\n",text=True,capture_output=True,check=True).stdout.splitlines()
    assert len(result)==len(cases)
    worst=mp.mpf(0)
    for (op,v),line in zip(cases,result):
        assert line!="ERR",(f,op,v)
        x=mp.mpf(int(mp.mpf(v)*scale))/scale
        ref=getattr(mp,op)(x)
        got=mp.mpf(line.split()[1])
        err=abs(got-ref)*scale/max(mp.mpf(1),abs(ref))
        worst=max(worst,err)
        assert err<2,(f,op,v,mp.nstr(err))
    print(f"{f*32} bits: {len(cases)} scalar elementary tests; max relative-or-absolute error {float(worst):.2f} ulp")
    total+=len(cases)
print(f"PASS {total} transcendental cases")
