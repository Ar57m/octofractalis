import subprocess,sys,mpmath as mp
from fractions import Fraction
mp.mp.dps=250
count=0
for f in (4,8,16):
    scale=1<<(f*32)
    cases=[]
    for op in ('gamma','zeta','airy'):
        for x,y in [('0.5','0'),('-0.5','0'),('2','0'),('3.2','0.7'),('-1.5','0.3'),('0.7','-0.2'),('4','0'),
                    ('0.0001','0'),('1.00001','0'),('-2.0001','0'),('12','0'),('20','0'),('0.5','8'),('8','-4'),('-3.25','4'),('-10.25','0')]:
            cases.append((op,x,y))
    output=subprocess.run([sys.argv[1],str(f)],input='\n'.join(f'{o} {x} {y} 0 0' for o,x,y in cases)+'\n',text=True,capture_output=True,check=True).stdout.splitlines()
    assert len(output)==len(cases)
    worst=mp.mpf(0)
    for (o,x,y),line in zip(cases,output):
        assert line!='ERR',(f,o,x,y)
        # Evaluate the exact quantized inputs, not a second independently rounded input.
        z=mp.mpc(mp.mpf(int(Fraction(x)*scale))/scale,mp.mpf(int(Fraction(y)*scale))/scale)
        ref=(mp.airyai if o=='airy' else getattr(mp,o))(z)
        got=mp.mpc(*map(mp.mpf,line.split()))
        err=abs(got-ref)*scale/max(1,abs(ref));worst=max(worst,err)
        assert err<4,(f,o,x,y,mp.nstr(err))
    count+=len(cases)
    print(f'{f*32} bits: {len(cases)} special-function cases, max normalized error {mp.nstr(worst,5)} ulp')
print(f'PASS {count} fixed special-function cases')
