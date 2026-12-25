import subprocess, sys, re
from decimal import Decimal, localcontext

exe=sys.argv[1]
def run(dim,bits,commands):
    proc=subprocess.run([exe],input=f"{dim}\n{bits}\n"+commands+"\nexit\n",text=True,capture_output=True,check=True)
    return proc.stdout

def values(text):
    return [Decimal(x) for x in re.findall(r"Result: \(real=([^,)]+)",text)]

for dim in (2,4,8):
    for bits in (32,64,128,256,512):
        commands=":full\nz=2+i\nz*z\nz==z\narray[2]\narray[-1]\narray[99]\nz=1/0\nre(z)\npi\n:scientific\n1/3"
        out=run(dim,bits,commands)
        v=values(out)
        assert v[:7]==[2,3,1,3,2,0,2],(dim,bits,out)
        assert len(v)==9 and abs(v[7]-Decimal("3.14159265358979323846"))<Decimal("2e-7")
        assert abs(v[8]-Decimal(1)/Decimal(3))<Decimal("1e-7")
        assert "Error:" in out and "Exact decimal" in out
        if dim>=4:assert values(run(dim,bits,"re(j*j)"))==[-1]
        if dim==8:assert values(run(dim,bits,"re(o*o)"))==[-1]
for bits in (128,256,512):
    with localcontext() as ctx:
        ctx.prec=600
        eps=Decimal(2)**(-bits)
        out=run(2,bits,":full\nz=0.5\n"+"z=z*z\n"*(bits.bit_length()-1))
        assert values(out)[-1]==eps
for bad in ("foo\n","3\n","2\n0\n","2\n64x\n"):
    assert subprocess.run([exe],input=bad,text=True,capture_output=True).returncode!=0
print("PASS calculator: 15 sessions, exact fixed digits, arrays, assignments, comparisons and error rollback")

from fractions import Fraction
out=run(2,128,":full\n(0.5+1.5i)/3")
point=re.search(r"Result: \(real=([^,]+), i=([^,)]+)",out)
assert Fraction(point[1])*2**128==(2**128)//6
assert Fraction(point[2])==Fraction(1,2)
print("PASS exact fixed128 truncation of (0.5+1.5i)/3")
plain=subprocess.run([exe,"--plain"],input="2\n64\n2+3\nexit\n",text=True,capture_output=True,check=True)
assert values(plain.stdout)==[5] and "\x1b" not in plain.stdout


if sys.platform != "win32":
    import os,pty,select,termios,time,fcntl,struct
    master,slave=pty.openpty()
    fcntl.ioctl(slave,termios.TIOCSWINSZ,struct.pack("HHHH",24,40,0,0))
    original=termios.tcgetattr(slave)
    proc=subprocess.Popen([exe],stdin=slave,stdout=slave,stderr=slave,env=dict(os.environ,TERM="xterm"),close_fds=True)
    pending=b""
    def expect(marker):
        global pending
        deadline=time.monotonic()+8
        while marker not in pending:
            if time.monotonic()>deadline:raise AssertionError((marker,pending))
            ready,_,_=select.select([master],[],[],.2)
            if ready:
                chunk=os.read(master,4096)
                if not chunk:raise AssertionError((marker,pending))
                pending+=chunk
        pending=pending.split(marker,1)[1]
    def send(data):os.write(master,data)
    try:
        expect(b"Dimension");send(b"2\n")
        expect(b"Precision");send(b"64\n")
        expect(b"> ");send(b"1+2\n");expect(b"Result: (real=3.")
        expect(b"> ");send(b"\x1b[A\x1b[D\x1b[3~4\n");expect(b"Result: (real=5.")
        expect(b"> ");send(b"9\x1b[A\x1b[A\x1b[B\x1b[B\n");expect(b"Result: (real=9.")
        expect(b"> ");send(b"7+8\x1b[H\x1b[3~6\x1b[F\x7f4\n");expect(b"Result: (real=1.0000000000000000e+01")
        expect(b"> ");send(b"123\x03");expect(b"^C")
        expect(b"> ");send(b"2"+"+0".encode()*70+b"\x1b[H\x1b[3~3\n");expect(b"Result: (real=3.")
        expect(b"> ");send(b"\x04")
        assert proc.wait(timeout=8)==0
        assert termios.tcgetattr(slave)==original
    finally:
        if proc.poll() is None:proc.kill();proc.wait()
        os.close(master);os.close(slave)
    print("PASS interactive terminal: history, draft restoration, cursor editing, horizontal scroll, Ctrl+C/D and terminal mode restoration")
