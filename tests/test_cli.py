#!/usr/bin/env python3
import json
import os
import pathlib
import struct
import shutil
import subprocess
import sys
import tempfile
import zlib

def read_png(path):
    data=path.read_bytes()
    assert data[:8]==b'\x89PNG\r\n\x1a\n'
    width,height=struct.unpack(">II",data[16:24])
    p=8;state=None
    while p<len(data):
        n=struct.unpack(">I",data[p:p+4])[0];kind=data[p+4:p+8];chunk=data[p+8:p+8+n]
        assert zlib.crc32(kind+chunk)==struct.unpack(">I",data[p+8+n:p+12+n])[0]
        if kind in (b"tEXt",b"zTXt"):
            name,value=chunk.split(b"\0",1)
            if name==b"Parameters":
                if kind==b"zTXt":value=zlib.decompress(value[1:])
                state=json.loads(value)
        p+=n+12
    assert state is not None
    return width,height,state

exe=str(pathlib.Path(sys.argv[1]).resolve())
env=dict(os.environ,OMP_NUM_THREADS="1")
with tempfile.TemporaryDirectory() as folder:
    root=pathlib.Path(folder)
    base={"mode":2,"renderWidth":32,"renderHeight":24,"iterations":8,"orbitSamples":1,"orbitBurnIn":0,
          "expressions":["z*z+c","","",""],"aspectWidth":3,"aspectHeight":2,"orbitViewportSample":True}
    for algorithm in (0,1,2,3):
        base["renderType"]=algorithm
        base["ifsChains"]=1024
        config=root/"input.json";config.write_text(json.dumps(base))
        for bits in ((32,64) if algorithm==3 else (32,64,128,256,512)):
            before=set((root/"images").glob("*.png"))
            result=subprocess.run([exe,"--with",str(config),"--precision",str(bits)],cwd=root,capture_output=True,text=True,env=env)
            assert result.returncode==0,result.stderr
            after=set((root/"images").glob("*.png"))-before
            assert len(after)==1,(algorithm,bits)
            w,h,state=read_png(after.pop())
            assert (w,h)==(32,24)
            assert state["renderType"]==algorithm
            assert state["fractionBits"]==(bits if bits>64 else 0)
            assert state["nativeBits"]==(32 if bits==32 else 64)
            assert state["aspectWidth"]==3 and state["aspectHeight"]==2
    presets=pathlib.Path(__file__).resolve().parents[1]/"presets"
    shutil.copytree(presets,root/"presets")
    for preset in sorted(presets.glob("*.json")):
        original=json.loads(preset.read_text())
        before=set((root/"images").glob("*.png"))
        result=subprocess.run([exe,"--preset",preset.stem,"--width","32","--height","24","--iterations","12","--threads","1",*(["--chains","1024"] if original["renderType"]==3 else ["--samples","1"])],cwd=root,capture_output=True,text=True,env=env)
        assert result.returncode==0,(preset.name,result.stderr,result.stdout)
        after=set((root/"images").glob("*.png"))-before
        assert len(after)==1,preset
        image=after.pop()
        w,h,state=read_png(image)
        assert (w,h)==(32,24) and state["renderType"]==original["renderType"]
        for key in ("ifsFlameDynamics","ifsSampling","ifsWeights","ifsColors","ifsFinal","lightWorldSample","adaptiveBuddha","orbitViewportSample","fractionBits"):
            if key in original:assert state[key]==original[key],(preset,key)
        if preset.stem in ("ifs","ifs-flame-dynamics"):
            assert state["ifsFlameDynamics"]==(preset.stem=="ifs-flame-dynamics")
            assert state["ifsColor"]==(1 if preset.stem=="ifs-flame-dynamics" else 0)
            before=set((root/"images").glob("*.png"))
            result=subprocess.run([exe,"--with",str(image),"--flame-dynamics","--chains","512"],cwd=root,capture_output=True,text=True,env=env)
            assert result.returncode==0,result.stderr
            _,_,reloaded=read_png((set((root/"images").glob("*.png"))-before).pop())
            assert reloaded["ifsFlameDynamics"] and "ifsFixedC" not in reloaded and reloaded["ifsChains"]==512
            assert "ifsFlame" not in reloaded
            before=set((root/"images").glob("*.png"))
            result=subprocess.run([exe,"--with",str(image),"--no-flame-dynamics","--chains","512"],cwd=root,capture_output=True,text=True,env=env)
            assert result.returncode==0,result.stderr
            _,_,plain=read_png((set((root/"images").glob("*.png"))-before).pop())
            assert not plain["ifsFlameDynamics"]
    # Packaged executables find their own resources even with an unrelated working directory.
    bundle=root/"bundle";bundle.mkdir()
    bundled_exe=bundle/pathlib.Path(exe).name
    shutil.copy2(exe,bundled_exe)
    shutil.copytree(presets,bundle/"presets")
    elsewhere=root/"elsewhere";elsewhere.mkdir()
    result=subprocess.run([str(bundled_exe),"--preset","ifs-flame-dynamics","--width","32","--height","24","--iterations","12","--chains","512"],cwd=elsewhere,capture_output=True,text=True,env=env)
    assert result.returncode==0,(result.stderr,result.stdout)
    _,_,bundled_state=read_png(next((elsewhere/"images").glob("*.png")))
    assert bundled_state["ifsFlameDynamics"] and bundled_state["ifsColor"]==1
    assert subprocess.run([str(bundled_exe),"--preset","../mandelbrot"],cwd=elsewhere,capture_output=True,env=env).returncode!=0
    for args in (["--precision","garbage"],["--unknown"],["--threads","-1"],["--chains","-1"],["--width","0"]):
        assert subprocess.run([exe,*args],cwd=root,capture_output=True,env=env).returncode!=0
print("PASS CLI precision matrix, every release preset, PNG/JSON reload, CRCs and invalid arguments")
