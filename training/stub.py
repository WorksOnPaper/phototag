import sys,types,torch,numpy as np
T=[l.split(': ')[0] for l in open('tags.txt')]
P=torch.stack([torch.from_numpy(np.random.default_rng(k).integers(0,255,(4,4,3)).astype(np.float32)/127.5-1).permute(2,0,1).flatten() for k in range(len(T))])
class Out: pass
class M(torch.nn.Module):
    def __init__(s): super().__init__(); s.w=torch.nn.Parameter(torch.zeros(1)); s.config=types.SimpleNamespace(vision_config=types.SimpleNamespace(image_size=256)); s.n=0
    def get_text_features(s,input_ids=None,attention_mask=None): o=Out(); o.pooler_output=P[s.n].repeat(3,1)+.01; s.n+=1; return o
    def get_image_features(s,pixel_values): o=Out(); o.pooler_output=torch.nn.functional.adaptive_avg_pool2d(pixel_values,4).flatten(1); return o
class B(dict):
    def to(s,d): return s
class Pr:
    def __call__(s,**k): assert k['max_length']==64; return B(input_ids=torch.zeros(3,64),attention_mask=torch.ones(3,64))
import transformers
m=types.ModuleType('transformers'); m.AutoModel=types.SimpleNamespace(from_pretrained=lambda *a,**k:M()); m.AutoProcessor=types.SimpleNamespace(from_pretrained=lambda *a:Pr()); sys.modules['transformers']=m
