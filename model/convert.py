"""model.json + model-int8.npz in a folder -> TAGMODEL.BIN: whole numbers only, so the camera needs no floating point"""
import json,sys,struct,numpy as np
d=sys.argv[1]; j=json.load(open(d+'/model.json')); z=np.load(d+'/model-int8.npz'); thr=z['thr']
def fx(r):                      # r = m / 2^sh, m 31 bits
    m,e=np.frexp(np.asarray(r,float)); m=np.round(m*2**31).astype(np.int64); m,e=np.where(m==2**31,2**30,m),np.where(m==2**31,e+1,e); sh=31-e
    assert (sh>=24).all() and (sh<=62).all(),(sh.min(),sh.max()); return m.astype(np.int32),sh.astype(np.int32)
ops=[]; blob=b''
def add(b):
    global blob; blob+=b'\0'*(-len(blob)%4); o=len(blob); blob+=b; return o
s=1/255; side=j['size']; ch=3; sv=[]; macs=0
for o in j['topology']:
    k=o['op']
    if k in('conv','fc'):
        i=o['i']; w,sw,b=z[f'w{i}'],z[f's{i}'].astype(float),z[f'b{i}'].astype(float); bq=np.clip(np.round(b/(s*sw)),-2**31+1,2**31-1).astype(np.int32); no=w.shape[0]
    if k=='conv':
        ks=w.shape[2]; g=o['groups']; kind=1 if ks==1 else 2 if g>1 else 0; st=o['stride']
        if kind==2: ww=w[:,0].transpose(1,2,0)          # 3,3,c
        elif kind==0: ww=w.transpose(0,2,3,1)            # o,3,3,i
        else: ww=w[:,:,0,0]
        m,sh=fx(s*sw/o['out_scale']); ns=side//st if st>1 else side
        macs+=ns*ns*no*(9 if kind==2 else 27 if kind==0 else ch)
        ops.append((kind,ch,no,side,ns,st,int(o['relu6']),add(ww.astype(np.int8).tobytes()),add(bq.tobytes()),add(m.tobytes()),add(sh.tobytes()),0)); s=o['out_scale']; side=ns; ch=no
    elif k=='save': sv.append(s); ops.append((3,ch,ch,side,side,0,0,0,0,0,0,0))
    elif k=='add':
        a=sv.pop(); q=np.round(np.array([s,a])/o['out_scale']*65536).astype(np.int32); ops.append((4,ch,ch,side,side,0,0,int(q[0]),int(q[1]),0,0,0)); s=o['out_scale']
    elif k=='pool': m,sh=fx([s/o['out_scale']/side**2]); ops.append((5,ch,ch,side,1,0,0,int(m[0]),int(sh[0]),0,0,0)); s=o['out_scale']
    else:
        lim=np.where(thr<1,np.log(np.minimum(thr,.999)/(1-np.minimum(thr,.999))),1e9); t=np.where(thr<1,np.round(lim/(s*sw)),2**31-1).clip(-2**31+1,2**31-1).astype(np.int32)
        m,sh=fx(s*sw*4096); macs+=ch*no; ops.append((6,ch,no,1,1,0,0,add(w.astype(np.int8).tobytes()),add(bq.tobytes()),add(m.tobytes()),add(sh.tobytes()),add(t.tobytes())))
def checksum(b):                # of the file with zeros in the place of the checksum; tagnet_intact() in the module does the same
    c=0x811C9DC5
    for (w,) in struct.iter_unpack('<I',b+b'\0'*(-len(b)%4)): c=((c^w)*16777619)&0xFFFFFFFF
    return c
names='\n'.join(j['tags']).encode()+b'\0'; nm=add(names)
h=struct.pack('<4s7i',b'MTG1',j['size'],len(ops),len(j['tags']),nm,0,len(blob),macs)
f=h+b''.join(struct.pack('<12i',*o) for o in ops)+blob
open(sys.argv[2],'wb').write(f[:20]+struct.pack('<I',checksum(f))+f[24:]+b'\0'*(-len(blob)%4)); print('MACs %.1fM, file %.2f MB, ops %d'%(macs/1e6,(len(blob)+len(h))/1e6,len(ops)))
