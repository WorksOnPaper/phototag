import os,csv,numpy as np
from PIL import Image
T=[l.rstrip().split(': ',1) for l in open('tags.txt')]; T=[(t,r.split(' | ')[0].split(',')) for t,r in T]
r=np.random.default_rng(0); names=sorted({n for _,v in T for n in v}); mid={n:f'/m/{i:04d}' for i,n in enumerate(names)}
os.makedirs('srv',exist_ok=True); w=csv.writer(open('srv/oidv7-class-descriptions.csv','w')); w.writerow(['LabelName','DisplayName']); [w.writerow([mid[n],n]) for n in names if n!='Rowboat']
box=[]
for sp,folder,n in (('train','train',3000),('val','validation',1900),('test','test',1900)):
    os.makedirs('srv/'+folder,exist_ok=True); w=csv.writer(open(f'srv/oidv7-{sp}-annotations-human-imagelabels.csv','w')); w.writerow(['ImageID','Source','LabelName','Confidence'])
    for i in range(n):
        k=i%len(T); id=f'{r.integers(1<<60):016x}'
        if i%5 or sp!='train':
            box.append(id)
            if i%97:
                c=np.random.default_rng(k).integers(0,255,(4,4,3)).astype(np.uint8)
                if T[k][0]=='black and white': c=c.mean(2,keepdims=True).repeat(3,2).astype(np.uint8)
                Image.fromarray(c).resize((320,213),0).save(f'srv/{folder}/{id}.jpg',quality=95)
        w.writerow([id,'verification',mid[T[k][1][0]],1]); w.writerow([id,'verification',mid[T[(k+5)%len(T)][1][0]],0])
w=csv.writer(open('srv/box.csv','w')); w.writerow(['ImageID','Subset']); [w.writerow([b,'train']) for b in box]
os.makedirs('ct/my_photos_2',exist_ok=True)
for i in range(6): Image.fromarray(np.random.default_rng(i*7).integers(0,255,(4,4,3)).astype(np.uint8)).resize((640,426),0).save(f'ct/my_photos_2/p{i}.jpg')
