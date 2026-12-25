#!/usr/bin/env python3
import subprocess,sys,mpmath as mp,struct
mp.mp.dps=100
cases=[(o,x,y) for o in ('gamma','zeta','airy') for x,y in [
    ('0.5','0'),('-0.5','0'),('2','0'),('3.2','0.7'),('-1.5','0.3'),('0.7','-0.2'),('4','0'),
    ('0.0001','0'),('1.00001','0'),('-2.0001','0'),('12','0'),('20','0'),('0.5','8'),('8','-4'),('-3.25','4'),('-10.25','0')]]
cases += [('airy',x,y) for x,y in [('8','0'),('-8','0'),('50','0'),('-50','0'),('20','5'),('-20','5'),('-20','-5'),('-10','10'),('10','10'),('0','20'),('-1','20'),('-30','3'),('6','5'),('-5','-6'),('6','0')]]
for bits in (64,32):
    data=subprocess.run([sys.argv[1]]+(['float'] if bits==32 else []),input='\n'.join(' '.join(c) for c in cases)+'\n',capture_output=True,text=True,check=True).stdout.splitlines()
    assert len(data)==len(cases)
    def value(x):return struct.unpack('f',struct.pack('f',float(x)))[0] if bits==32 else float(x)
    worst={}
    for (o,x,y),line in zip(cases,data):
        z=mp.mpc(value(x),value(y));ref=(mp.airyai if o=='airy' else getattr(mp,o))(z)
        got=mp.mpc(*map(mp.mpf,line.split()));err=abs(got-ref)/max(1,abs(ref))
        assert err<mp.mpf('1e-7'),(bits,o,x,y,mp.nstr(err))
        worst[o]=max(worst.get(o,0),err)
    print(f'FP{bits}: {len(cases)} special-function cases, max normalized errors {", ".join(o+"="+mp.nstr(v,5) for o,v in worst.items())}')
print(f'PASS {2*len(cases)} native special-function cases')
