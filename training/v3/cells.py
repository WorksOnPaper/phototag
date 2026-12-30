#%% md
# Photo tags, model 3: what model 2 knows, and one's own photos

Goes on from `MyDrive/camera-tags/v2` (photos, labels, the teacher's answers, the trained model); the results go to `camera-tags/v3`. The archives from `tools/photo-pick` are wanted in `camera-tags/my_photos_2`, here photos of one cat, and beside them `labels.txt`, which says what is on them. If the session breaks off, run all again: the steps that are done are skipped.
#%%
#@title 1. Settings
import os, sys, io, re, json, time, glob, math, zipfile, base64, shutil, urllib.request, urllib.error, importlib.util
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import numpy as np, pandas as pd, torch, torch.nn as nn, torch.nn.functional as F
from PIL import Image, ImageOps
E=os.environ.get
if importlib.util.find_spec('google.colab'):
    from google.colab import drive; drive.mount('/content/drive'); BASE='/content/drive/MyDrive/camera-tags'
else: BASE=E('TAGS_ROOT','./camera-tags')
ROOT=BASE+'/v2'; NEW=BASE+'/v3'; os.makedirs(ROOT,exist_ok=True); os.makedirs(NEW,exist_ok=True)
CSV=E('TAGS_CSV','https://storage.googleapis.com/openimages/v7/'); IMG=E('TAGS_IMG','https://open-images-dataset.s3.amazonaws.com/')
BOX=E('TAGS_BOX','https://storage.googleapis.com/openimages/2018_04/train/train-images-boxable-with-rotation.csv')
N_POS=int(E('N_POS',1500)); N_NEG=int(E('N_NEG',150)); V_POS=int(E('V_POS',80)); V_NEG=int(E('V_NEG',40)); N_MAX=int(E('N_MAX',150000))
EPOCHS=int(E('EPOCHS',8)); QAT_EPOCHS=int(E('QAT_EPOCHS',3)); BATCH=int(E('BATCH',256)); PRETRAINED=E('PRETRAINED','1')=='1'
SIZES=[int(x) for x in E('SIZES','160').split(',')]; STORE=256
TEACHER=E('TEACHER','google/siglip2-large-patch16-256')
dev='cuda' if torch.cuda.is_available() else 'cpu'; torch.manual_seed(1); rng=np.random.default_rng(1)
print('cores',os.cpu_count(),'| device',torch.cuda.get_device_name(0) if dev=='cuda' else 'CPU','| memory %.0f GB'%(os.sysconf('SC_PAGE_SIZE')*os.sysconf('SC_PHYS_PAGES')/2**30),'| free on Drive %.1f GB'%(shutil.disk_usage(BASE).free/2**30))
# tag: Open Images classes, the main one first | how the teacher is asked
LIST="""
person: Person,Man,Woman,People | a person
portrait: Portrait,Portrait photography | a portrait of a person's face
selfie: Selfie | a selfie
group: Social group,Team | a group of people posing together
crowd: Crowd | a large crowd of people
child: Child,Toddler,Boy,Girl | a child
baby: Baby | a baby
hands: Hand,Finger | a close view of a person's hands
wedding: Wedding,Bride,Wedding dress | a wedding
sport: Sports,Player,Ball game,Team sport | people doing sport
dance: Dance,Dancer | people dancing
concert: Concert,Performance,Rock concert | a concert on a stage
animal: Animal,Mammal,Wildlife | an animal
cat: Cat,Kitten | a cat
dog: Dog,Puppy | a dog
bird: Bird | a bird
pigeon: Pigeons and doves | a pigeon
chicken: Chicken,Rooster | a chicken
duck: Duck,Mallard | a duck
swan: Swan,Tundra swan | a swan
horse: Horse | a horse
cow: Cattle,Dairy cow | a cow
sheep: Sheep | a sheep
goat: Goat,Goats | a goat
deer: Deer | a deer
squirrel: Squirrel | a squirrel
fish: Fish | a fish
insect: Insect | an insect
bee: Bee,Honeybee,Bumblebee,Western honey bee | a bee
butterfly: Butterfly,Moths and butterflies | a butterfly
spider: Spider | a spider
snail: Snail | a snail
forest: Forest,Woodland,Jungle | a forest
tree: Tree | a tree
leaf: Leaf | a close view of leaves
grass: Grass | grass
moss: Moss | moss
field: Field,Meadow,Grassland,Pasture,Crop (Plant) | a field in the countryside
garden: Garden,Botanical garden | a garden
park: Park | a city park with paths
vineyard: Vineyard | a vineyard
flowers: Flower,Flowering plant,Bouquet | flowers
rose: Rose | a rose
tulip: Tulip | tulips
sunflower: Sunflower | a sunflower
mushroom: Mushroom,Fungus | a mushroom
houseplant: Houseplant,Flowerpot | a houseplant in a pot
mountains: Mountain,Mountain range | mountains
hill: Hill | hills
cliff: Cliff | a cliff
rock: Rock,Boulder | rocks and stones
water: Water,Body of water | water
river: River,Stream | a river
lake: Lake | a lake
pond: Pond | a pond
sea: Sea,Ocean | the sea
beach: Beach,Shore,Coast | a beach
waterfall: Waterfall | a waterfall
sky: Sky | the sky
clouds: Cloud,Cumulus | clouds in the sky
moon: Moon,Full moon | the moon in the sky
stars: Star,Milky way,Astronomical object | a starry night sky
rainbow: Rainbow | a rainbow
night: Night,Midnight | a photo taken outdoors at night
sunset: Sunset,Sunrise,Dusk,Afterglow,Dawn | a sunset or a sunrise
snow: Snow,Winter | snow
ice: Ice,Icicle | ice
frost: Frost | frost on plants
fog: Fog,Mist,Haze | fog
rain: Rain,Drizzle | rain
autumn: Autumn,Deciduous | autumn trees with yellow and red leaves
storm: Storm,Thunderstorm | dark storm clouds
lightning: Lightning | lightning
reflection: Reflection | a reflection in water or glass
silhouette: Silhouette,Backlighting | a silhouette against the light
shadow: Shadow | strong shadows on the ground or a wall
fireworks: Fireworks | fireworks
christmas lights: Christmas lights | christmas lights
candle: Candle | a burning candle
fire: Fire,Flame,Bonfire | a fire with flames
street: Street,Alley | a city street
city: City,Cityscape,Downtown,Metropolis | a city
skyline: Skyline | a city skyline
village: Village,Rural area,Farm,Hut | a village
square: Town square,Plaza | a town square
building: Building | a building
house: House,Cottage | a house
skyscraper: Skyscraper,Tower block | a skyscraper
tower: Tower,Clock tower,Steeple | a tower
bridge: Bridge (structure),Arch bridge,Suspension bridge,Cable-stayed bridge,Truss bridge,Girder bridge | a bridge
castle: Castle,Fortification | a castle
ruins: Ruins | ancient ruins
church: Church,Cathedral,Place of worship,Chapel | a church
monastery: Monastery | a monastery
monument: Monument,Memorial | a monument
statue: Statue,Sculpture | a statue
fountain: Fountain | a fountain
stairs: Stairs | stairs
door: Door | a door
window: Window | a window
balcony: Balcony | a balcony
roof: Roof | the roofs of houses
wall: Wall,Brick,Brickwork | a wall
fence: Fence | a fence
graffiti: Graffiti | graffiti
mural: Mural | a mural painted on a wall
market: Marketplace,Market,Bazaar | a market with stalls
shop: Grocery store,Retail,Convenience store,Supermarket | the inside or the window of a shop
cafe: Coffeehouse,Restaurant | a cafe or a restaurant
playground: Playground | a children's playground
cemetery: Cemetery,Grave,Headstone | a cemetery
sign: Signage,Sign,Street sign,Traffic sign | a sign with writing
street light: Street light | a street light
vehicle: Vehicle,Land vehicle,Motor vehicle | a vehicle
car: Car,Family car,City car,Sports car,Sedan | a car
vintage car: Antique car,Vintage car,Classic car | a vintage car
truck: Truck,Pickup truck | a truck
bus: Bus,Double-decker bus | a bus
tram: Tram | a tram
train: Train,Locomotive | a train
railway: Track,Railway | railway tracks
train station: Train station,Metro station | a railway station
road: Road,Highway,Asphalt | a road
tunnel: Tunnel | a tunnel
parking: Parking,Parking lot | a parking lot full of cars
motorcycle: Motorcycle,Scooter | a motorcycle
bicycle: Bicycle | a bicycle
tractor: Tractor | a tractor
boat: Boat,Sailboat | a boat
ship: Ship,Cruise ship | a ship
harbor: Harbor,Marina,Port | a harbor
airplane: Airplane,Aircraft,Airliner | an airplane
helicopter: Helicopter | a helicopter
indoors: Room,Interior design | the inside of a room
kitchen: Kitchen | a kitchen
bedroom: Bedroom | a bedroom
living room: Living room | a living room
office: Office | an office
museum: Museum,Art gallery,Exhibition | the inside of a museum
furniture: Furniture | furniture
chair: Chair | a chair
table: Table,Coffee table,Desk | a table
bed: Bed | a bed
sofa: Couch,Studio couch,Sofa bed | a sofa
books: Book,Bookcase,Library | books
lamp: Lamp,Light fixture | a lamp
clock: Clock,Wall clock | a clock
mirror: Mirror | a mirror
vase: Vase | a vase
toy: Toy,Doll,Teddy bear | a toy
christmas tree: Christmas tree | a decorated christmas tree
computer: Computer,Laptop,Personal computer,Desktop computer | a computer
keyboard: Computer keyboard | a computer keyboard
phone: Mobile phone,Telephone | a phone
television: Television,Television set | a television set
camera: Camera,Digital camera | a camera
electronics: Electronic device,Electronics,Technology | electronic circuits and devices
tool: Tool | hand tools
guitar: Guitar,Electric guitar,Acoustic guitar | a guitar
piano: Piano,Musical keyboard | a piano
vinyl: Vinyl record,Record player | a vinyl record on a turntable
painting: Painting | a painting
text: Text,Font | a page full of printed text
document: Document,Paper | a paper document
flag: Flag | a flag
balloon: Balloon | balloons
jewelry: Jewellery,Necklace,Ring | jewelry
watch: Watch | a wristwatch
umbrella: Umbrella | an umbrella
chess: Chess,Chessboard | chess pieces
food: Food,Dish,Meal,Cuisine | food
bread: Bread,Baked goods | bread
cake: Cake,Dessert | a cake
fruit: Fruit | fruit
vegetable: Vegetable | vegetables
pizza: Pizza | a pizza
coffee: Coffee (drink),Coffee cup,Espresso,Cappuccino,Latte | a cup of coffee
tea: Tea | a cup of tea
wine: Wine,Wine glass | a glass of wine
landscape: Landscape,Natural landscape | a wide landscape
architecture: Architecture,Facade | the architecture of a building
macro: Macro photography,Close-up | a macro photo of something tiny
still life: Still life,Still life photography | a still life
black and white: Black-and-white,Monochrome photography,Monochrome | a black and white photo
"""
TAGS={}; ASK={}
for l in LIST.strip().split('\n'):
    t,r=l.split(': ',1); c,p=r.split(' | '); TAGS[t]=c.split(','); ASK[t]=p
NAMES=list(TAGS); T={n:i for i,n in enumerate(NAMES)}; K=len(NAMES)
# what one tag says about another
UP={'animal':'cat dog bird pigeon chicken duck swan horse cow sheep goat deer squirrel fish insect bee butterfly spider snail',
'bird':'pigeon chicken duck swan','insect':'bee butterfly','person':'portrait selfie group crowd child baby hands','child':'baby','portrait':'selfie',
'tree':'forest','flowers':'rose tulip sunflower','water':'river,lake,pond,sea,beach,waterfall','sky':'clouds,rainbow',
'vehicle':'car,vintage car,truck,bus,tram,train,motorcycle,bicycle,tractor,boat,ship,airplane,helicopter','car':'vintage car,',
'building':'house,skyscraper,tower,castle,church,monastery','city':'skyline','fire':'candle',
'furniture':'chair,table,bed,sofa','indoors':'kitchen,bedroom,living room,office','electronics':'computer,keyboard,phone,television',
'food':'bread,cake,fruit,vegetable,pizza'}
UP={a:[x for x in (b.split(',') if ',' in b else b.split()) if x] for a,b in UP.items()}
for a,b in UP.items():
    for x in b: assert x in T,(a,x)
PAIRS=[(T[a],T[x]) for a,b in UP.items() for x in b]; BW=T['black and white']
assert importlib.util.find_spec('google.colab') is None or os.path.exists(ROOT+'/float160.pt'),'model 2 is not there'
print(K,'tags')
#%%
#@title 2. Labels: which photos to take
def get(url,tries=5):
    for i in range(tries):
        try:
            with urllib.request.urlopen(url,timeout=60) as r: return r.read()
        except Exception:
            if i==tries-1: raise
            time.sleep(1+2*i)
LAB=f'{ROOT}/labels.npz'
if not os.path.exists(LAB):
    d=pd.read_csv(io.BytesIO(get(CSV+'oidv7-class-descriptions.csv')),header=0,names=['mid','name'],dtype=str); mid={}
    for m,n in zip(d.mid,d.name.fillna('')): mid.setdefault(n.lower(),m)
    miss=[f'{t}/{n}' for t,v in TAGS.items() for n in v if n.lower() not in mid]; print('classes that are not there:',miss)
    want={mid[n.lower()] for v in TAGS.values() for n in v if n.lower() in mid}
    have=set()
    try:
        for ch in pd.read_csv(BOX,usecols=['ImageID'],dtype=str,chunksize=500_000): have.update(ch.ImageID)
    except Exception as e: print('no list of the photos that can be had:',type(e).__name__,e)
    print('photos that can be had:',len(have))
    def labels(split):
        o=[]
        for ch in pd.read_csv(f'{CSV}oidv7-{split}-annotations-human-imagelabels.csv',usecols=['ImageID','LabelName','Confidence'],dtype={'ImageID':str,'LabelName':str,'Confidence':'float32'},chunksize=2_000_000):
            ch=ch[ch.LabelName.isin(want)]
            if split=='train' and have: ch=ch[ch.ImageID.isin(have)]
            o.append(ch); print('.',end='',flush=True)
        return pd.concat(o)
    def pick(df,folder,npos,nneg,most):
        """a row is a photo, a column a tag: 1 there, 0 verified as not there, -1 not known"""
        ids,ix=np.unique(df.ImageID.values.astype(str),return_inverse=True); Y=np.full((len(ids),K),-1,np.int8); conf=df.Confidence.values; lab=df.LabelName.values
        for t,v in TAGS.items():
            m=[mid[n.lower()] for n in v if n.lower() in mid]
            if m: Y[ix[(lab==m[0])&(conf==0)],T[t]]=0
        for t,v in TAGS.items(): Y[ix[np.isin(lab,[mid[n.lower()] for n in v if n.lower() in mid])&(conf==1)],T[t]]=1
        for _ in range(3):
            for a,b in PAIRS: Y[Y[:,b]==1,a]=1
        take=np.zeros(len(ids),bool)                            # the rarest tags first; what they bring counts for the others
        for part in (.15,.3,.45,.6,.8,1.):                      # a little for each in turn, should the room run out
            for k in np.argsort((Y==1).sum(0)):
                for v,n in ((1,npos),(0,nneg)):
                    need=math.ceil(n*part)-int((take&(Y[:,k]==v)).sum()); c=np.flatnonzero((Y[:,k]==v)&~take)
                    if need>0 and len(c) and take.sum()<most: take[rng.choice(c,min(need,len(c)),replace=False)]=True
        rest=np.flatnonzero(~take); n=min(len(rest),int(take.sum()*.05)); take[rng.choice(rest,n,replace=False)]=True      # and some of anything
        u=rng.permutation(np.flatnonzero(take)); return np.array([f'{folder}/{i}' for i in ids[u]]),Y[u]
    a=pick(labels('val'),'validation',V_POS,V_NEG,10**9); b=pick(labels('test'),'test',V_POS*2,V_NEG,10**9); tr=pick(labels('train'),'train',N_POS,N_NEG,N_MAX)
    np.savez(LAB+'.tmp.npz',tr_id=tr[0],tr_y=tr[1],a_id=a[0],a_y=a[1],b_id=b[0],b_y=b[1],names=np.array(NAMES)); os.replace(LAB+'.tmp.npz',LAB)
L=np.load(LAB); assert list(L['names'])==NAMES,'the list of tags has changed: delete v2/labels.npz'
print('\ntraining',len(L['tr_id']),'| thresholds',len(L['a_id']),'| test',len(L['b_id'])); c=(L['tr_y']==1).sum(0)
print('fewest human examples:',', '.join(f'{NAMES[k]} {c[k]}' for k in np.argsort(c)[:40]))
#%%
#@title 3. Download the photos
WHY=Counter()
def shrink(i):
    why=''
    for k in range(3):
        try:
            with urllib.request.urlopen(f'{IMG}{i}.jpg',timeout=60) as r: b=r.read()
            im=Image.open(io.BytesIO(b)); im.draft('RGB',(STORE*2,STORE*2)); im=im.convert('RGB').resize((STORE,STORE),Image.BILINEAR)
            o=io.BytesIO(); im.save(o,'JPEG',quality=88); return o.getvalue()
        except urllib.error.HTTPError as e:
            if e.code in (403,404): WHY['gone']+=1; return b''
            why=f'HTTP {e.code}'
        except Exception as e: why=type(e).__name__
        time.sleep(1+2*k)
    WHY[why]+=1; return b''
def fetch(key,ids,y,part=4000):
    d=ROOT+'/img'; os.makedirs(d,exist_ok=True); blobs=[]; t0=time.time(); WHY.clear()
    for p in range(0,len(ids),part):
        f=f'{d}/{key}_{p:06d}.npz'; n=len(ids[p:p+part])
        if not os.path.exists(f):
            bad=sum(WHY.values())-WHY['gone']
            with ThreadPoolExecutor(64) as ex: r=list(ex.map(shrink,ids[p:p+part]))
            if sum(WHY.values())-WHY['gone']-bad>.1*n: raise SystemExit(f'Network trouble: {dict(WHY)}. Run this step again, what was downloaded is kept.')
            np.savez(f+'.tmp.npz',blob=np.frombuffer(b''.join(r),np.uint8),n=np.array([len(x) for x in r])); os.replace(f+'.tmp.npz',f)
            print(f'{key}: {p+n}/{len(ids)}, {time.time()-t0:.0f} s',flush=True)
        z=np.load(f); b=z['blob']; o=np.r_[0,np.cumsum(z['n'])]; blobs+=[b[o[i]:o[i+1]] for i in range(len(o)-1)]
    ok=np.array([len(b)>0 for b in blobs],bool); print(f'{key}: {int(ok.sum())} of {len(ok)}',dict(WHY),'%.1f GB'%(sum(len(b) for b in blobs)/2**30),flush=True)
    return [b for b in blobs if len(b)],y[ok]
VA=fetch('a',L['a_id'],L['a_y']); VB=fetch('b',L['b_id'],L['b_y']); TR=fetch('tr',L['tr_id'],L['tr_y'])
from torchvision.io import decode_jpeg, ImageReadMode
def pixels(blobs):
    """uint8 photos, STORE x STORE, on the device. Decoded by the processor: torchvision's decoder on the GPU spoiled the memory of the net (T4, December 2026)"""
    with ThreadPoolExecutor(4) as ex: r=list(ex.map(lambda b:decode_jpeg(torch.from_numpy(np.array(b)),mode=ImageReadMode.RGB),blobs))
    return torch.stack(r).to(dev)
def norm(x): return (x.float()-127.5)/127.5                     # on the camera: byte - 128
def gray(x):                                                    # photos that have no colour as they are
    x=x.float(); return ((x.amax(1)-x.amin(1)).mean((1,2))<4).float()
#%%
#@title 4. The teacher fills in what people haven't marked
MINE=[(os.path.basename(f),lambda f=f:open(f,'rb').read()) for f in sorted(glob.glob(BASE+'/my?photos*/*')) if f.lower().endswith(('.jpg','.jpeg','.png','.cr2'))]
for q in sorted(glob.glob(BASE+'/my?photos*/*.zip')): MINE+=[(os.path.basename(n),lambda q=q,n=n:zipfile.ZipFile(q).read(n)) for n in sorted(zipfile.ZipFile(q).namelist()) if n.lower().endswith('.jpg')]
MINE=list({n:(n,g) for n,g in MINE}.values())
def embedded(b):                                                # the largest JPEG inside a CR2
    best=None
    for m in re.finditer(b'\xff\xd8\xff',b):
        try:
            im=Image.open(io.BytesIO(b[m.start():]))
            if im.mode=='RGB' and (best is None or im.width>best.width): im.draft('RGB',(720,720)); im.load(); best=im
        except Exception: pass
    return best
def own():
    n=[];x=[];th=[]
    for f,g in MINE:
        try: b=g(); im=ImageOps.exif_transpose(embedded(b) if f.lower().endswith('.cr2') else Image.open(io.BytesIO(b))).convert('RGB')
        except Exception as e: print(f,'could not be read:',e); continue
        o=io.BytesIO(); im.resize((STORE,STORE),Image.LANCZOS).save(o,'JPEG',quality=92); n.append(f); x.append(np.frombuffer(o.getvalue(),np.uint8))
        im.thumbnail((420,420)); o=io.BytesIO(); im.save(o,'JPEG',quality=75); th.append(o.getvalue())
    return n,x,th
MY,MX,MTH=own(); print('your photos:',len(MY))
def tensor(o): return o if torch.is_tensor(o) else o.pooler_output
def teacher():
    from transformers import AutoModel, AutoProcessor
    m=AutoModel.from_pretrained(TEACHER,torch_dtype=torch.float16 if dev=='cuda' else torch.float32).to(dev).eval(); p=AutoProcessor.from_pretrained(TEACHER)
    q=[]
    with torch.no_grad():
        for t in NAMES:
            i=p(text=[f'This is a photo of {ASK[t]}.',f'{ASK[t]}',f'{t}'],padding='max_length',max_length=64,truncation=True,return_tensors='pt').to(dev)
            q.append(F.normalize(F.normalize(tensor(m.get_text_features(**{k:v for k,v in i.items() if k in ('input_ids','attention_mask')})).float(),dim=-1).mean(0),dim=0))
    side=getattr(m.config.vision_config,'image_size',256); return m,torch.stack(q),side
def ask(key,blobs,model=[]):
    f=f'{ROOT}/teacher-{key}.npz'
    if os.path.exists(f):
        z=np.load(f)
        if len(z['e'])==len(blobs): return z['e'],z['s']
    if not model: model.append(teacher())
    m,q,side=model[0]; e=[]; t0=time.time()
    with torch.no_grad():
        for p in range(0,len(blobs),64):
            x=norm(pixels(blobs[p:p+64])); x=x if side==STORE else F.interpolate(x,(side,side),mode='bilinear',antialias=True)
            e.append(F.normalize(tensor(m.get_image_features(pixel_values=x.to(next(m.parameters()).dtype))).float(),dim=-1).half().cpu())
            if p//64%200==0: print(f'teacher, {key}: {p}/{len(blobs)}, {time.time()-t0:.0f} s',flush=True)
    e=torch.cat(e); s=(e.float()@q.cpu().T).numpy(); np.savez(f+'.tmp.npz',e=e.numpy(),s=s); os.replace(f+'.tmp.npz',f); return e.numpy(),s
EA,SA=ask('a',VA[0]); EB,SB=ask('b',VB[0]); ET,ST=ask('tr',TR[0])
if MY: EM,SM=ask('mine%d'%len(MY),MX)
# how sure a likeness is, tag by tag, from what people did mark: s -> 1 / (1 + exp(-(a s + b)))
def fit(s,y):
    known=y>=0; pos=y==1
    if pos.sum()<8: return None
    other=rng.choice(np.flatnonzero(~pos&~known),min(4000,int((~pos&~known).sum())),replace=False); i=np.r_[np.flatnonzero(pos),np.flatnonzero(y==0),other]
    # not marked mostly means not there; the most alike of them may only have been missed, and are left out
    if len(other): cut=np.quantile(s[other],.97); i=i[(y[i]>=0)|(s[i]<=cut)]
    m,d=s[i].mean(),s[i].std()+1e-6; x=torch.tensor((s[i]-m)/d,dtype=torch.float64); t=torch.tensor((y[i]==1).astype(float)); w=torch.where(t==1,.5/t.mean().clamp(1e-3),.5/(1-t.mean()).clamp(1e-3))
    v=torch.zeros(2,dtype=torch.float64,requires_grad=True); o=torch.optim.LBFGS([v],max_iter=60)
    def f(): o.zero_grad(); l=(F.binary_cross_entropy_with_logits(v[0]*x+v[1],t,reduction='none')*w).mean()+1e-3*v[0]**2; l.backward(); return l
    o.step(f); a,b=v.detach().numpy(); return max(a,0)/d,b-max(a,0)*m/d
AB=[]
for k in range(K):
    r=fit(ST[:,k],TR[1][:,k])
    if r is None: c=np.quantile(ST[:,k],.995); r=(200.,-200.*c)         # hardly any human examples: the half per cent most alike
    AB.append(r)
AB=np.array(AB)
def sure(S): return 1/(1+np.exp(-np.clip(S*AB[:,0]+AB[:,1],-30,30)))
def fill(S,Y,soft=True):
    """the target: what people said, and the teacher where they said nothing; balanced odds are far too generous there"""
    P=sure(S); PR=np.clip(P**3/(P**3+(1-P)*1.),0,1)
    for a,b in PAIRS: PR[:,a]=np.maximum(PR[:,a],PR[:,b])
    return np.where(Y>=0,Y,PR).astype(np.float32)
def ap1(p,y): o=y[np.argsort(-p)]; return float((np.cumsum(o)/np.arange(1,len(o)+1))[o==1].mean()) if o.sum() else np.nan
ta=np.array([ap1(SB[VB[1][:,k]>=0,k],VB[1][VB[1][:,k]>=0,k]) for k in range(K)])
print('the teacher on what people marked, mAP %.3f. Worst:'%np.nanmean(ta),', '.join(f'{NAMES[k]} {ta[k]:.2f}' for k in np.argsort(np.nan_to_num(ta,nan=2))[:25]))
GT=fill(ST,TR[1]); print('examples a tag, people / with the teacher:',', '.join(f'{NAMES[k]} {(TR[1][:,k]==1).sum()}/{(GT[:,k]>.5).sum()}' for k in np.argsort((GT>.5).sum(0))[:40]))
def page(name,rows,title):
    h=[f'<meta charset=utf-8><title>{title}</title><style>body{{font:16px sans-serif;margin:16px}}div{{display:inline-block;width:320px;margin:8px;vertical-align:top}}img{{width:100%}}small{{color:#666}}</style><h2>{title}</h2>']
    for n,t,a,b in rows: h.append(f"<div><img src='data:image/jpeg;base64,{base64.b64encode(t).decode()}'><b>{a}</b><br><small>{n} | {b}</small></div>")
    open(f'{NEW}/{name}.html','w',encoding='utf-8').write(''.join(h))
if MY:
    PM=fill(SM,np.full(SM.shape,-1)); page('teacher-mine',[(n,MTH[i],', '.join(NAMES[k] for k in np.argsort(-PM[i]) if PM[i,k]>.5) or '-','') for i,n in enumerate(MY)],'The teacher on your photos')
    c=(PM>.5).sum(0); print('on your photos the teacher sees:',', '.join(f'{NAMES[k]} {c[k]}' for k in np.argsort(-c) if c[k])); print('never:',', '.join(NAMES[k] for k in range(K) if not c[k]))
if dev=='cuda': ask.__defaults__[0].clear(); torch.cuda.empty_cache()
#%%
#@title 4b. One's own photos: what is on them, and which of them the model never gets to see
# labels.txt has a line for each tag, with the numbers of the photos (their names begin with them):
#     cat: all
#     indoors: all-27 31
#     books: 17 45 54
f=f'{BASE}/my_photos_2/labels.txt'; LABELS=open(f).read() if os.path.exists(f) else 'cat: all'
NUM=np.array([int(n[:3]) if re.match(r'\d{3}-s\d+-',n) else 0 for n in MY]); print('own photos:',int((NUM>0).sum())); assert (NUM>0).sum()>=100 or not importlib.util.find_spec('google.colab'),'put the archives with the photos into camera-tags/my_photos_2'
ALL=set(NUM[NUM>0].tolist()); HOME={}
for l in LABELS.strip().split('\n'): t,v=l.split(': '); assert t in T,t; HOME[t]=ALL if v=='all' else ALL-{int(x) for x in v[4:].split()} if v.startswith('all-') else {int(x) for x in v.split()}
YM=np.full((len(MY),K),-1,np.int8)
for t,v in HOME.items(): YM[np.isin(NUM,list(v)),T[t]]=1
for t in 'dog bird pigeon chicken duck swan horse cow sheep goat deer squirrel fish insect bee butterfly spider snail'.split(): YM[NUM>0,T[t]]=0     # the cat is the only animal on these photos
for t in ('forest mountains sea lake river beach market shop museum cafe train bus tram').split(): YM[NUM>0,T[t]]=0
for _ in range(3):
    for a,b in PAIRS: YM[YM[:,b]==1,a]=1
HELD=(NUM>0)&((NUM-1)//6%3==2); LEARN=(NUM>0)&~HELD; print('to learn from',int(LEARN.sum()),'| kept for the test',int(HELD.sum()))
# waters are one or the other: where people named one, the teacher doesn't add its cousins
for g in (['lake','river','sea','pond'],['bus','tram','truck'],['shop','market','museum']):
    k=[T[t] for t in g]
    for Y,Q in ((TR[1],GT),):
        one=(Y[:,k]==1).any(1)
        for q in k: m=one&(Y[:,q]<0); Q[m,q]=np.minimum(Q[m,q],.1)
MINE_X=float(E('MINE_X',12)); GM=fill(SM,YM) if MY else None; OWN=np.flatnonzero(LEARN)
if len(OWN):
    n0=len(TR[0]); TR=(TR[0]+[MX[i] for i in OWN],np.concatenate([TR[1],YM[OWN]])); GT=np.concatenate([GT,GM[OWN]]); ET=np.concatenate([ET,EM[OWN]])
    ORDER=np.concatenate([np.arange(n0),np.repeat(np.arange(n0,n0+len(OWN)),int(MINE_X))])
else: ORDER=np.arange(len(TR[0]))
print('photos an epoch:',len(ORDER))
#%%
#@title 5. The model and its training
CFG=[(1,8,1,1),(6,16,2,2),(6,16,3,2),(6,32,4,2),(6,48,3,1),(6,80,3,2),(6,160,1,1)]; STEM=16; HEAD=1280      # MobileNetV2 0.5 written out: the camera's code follows it
class CB(nn.Module):
    def __init__(s,i,o,k,st=1,g=1,act=True): super().__init__(); s.c=nn.Conv2d(i,o,k,st,k//2,groups=g,bias=False); s.b=nn.BatchNorm2d(o); s.act=act
    def forward(s,x): x=s.b(s.c(x)); return F.relu6(x) if s.act else x
class IR(nn.Module):
    def __init__(s,i,o,st,e): super().__init__(); h=i*e; s.m=nn.Sequential(*([CB(i,h,1)] if e>1 else []),CB(h,h,3,st,h),CB(h,o,1,act=False)); s.res=st==1 and i==o
    def forward(s,x): y=s.m(x); return x+y if s.res else y
class Net(nn.Module):
    def __init__(s,k,emb=0):
        super().__init__(); l=[CB(3,STEM,3,2)]; c=STEM
        for e,o,n,st in CFG:
            for j in range(n): l.append(IR(c,o,st if j==0 else 1,e)); c=o
        l.append(CB(c,HEAD,1)); s.f=nn.Sequential(*l); s.fc=nn.Linear(HEAD,k); s.drop=nn.Dropout(.15); s.like=nn.Linear(HEAD,emb) if emb else None
    def feat(s,x): return s.f(x).mean((2,3))
    def forward(s,x): return s.fc(s.drop(s.feat(x)))
def from_timm(net,pre):
    if importlib.util.find_spec('timm') is None: os.system(f'{sys.executable} -m pip install -q timm')
    import timm; src=timm.create_model('mobilenetv2_050',pretrained=pre); q=lambda m:[x for x in m.modules() if isinstance(x,(nn.Conv2d,nn.BatchNorm2d))]; a,b=q(src),q(net); assert len(a)==len(b)
    for x,y in zip(a,b):
        if isinstance(x,nn.Conv2d): assert (x.stride,x.padding,x.groups)==(y.stride,y.padding,y.groups),(x,y)
        with torch.no_grad():
            z={**dict(x.named_parameters()),**dict(x.named_buffers())}
            for n,p in list(y.named_parameters())+list(y.named_buffers()): p.copy_(z[n])
def aug(x,size):
    """cut, flip, light, colour, film grain: a batch at a time on the device. The second result: which ones were made black and white"""
    n=len(x); u=lambda a,b,*s: torch.empty((n,*(s or (1,1,1))),device=x.device).uniform_(a,b); hit=lambda p: (torch.rand(n,1,1,1,device=x.device)<p).float()
    s=u(.6,1.,1); w=(s*u(.9,1.1,1)).clamp(max=1); h=(s*u(.9,1.1,1)).clamp(max=1); fl=torch.where(torch.rand(n,1,device=x.device)<.5,-1.,1.); o=torch.zeros_like(w)
    A=torch.stack([torch.cat([w*fl,o,u(-1,1,1)*(1-w)],1),torch.cat([o,h,u(-1,1,1)*(1-h)],1)],1)
    x=x.float()/255; y=F.grid_sample(x,F.affine_grid(A,(n,3,size,size),align_corners=False),mode='bilinear',padding_mode='reflection',align_corners=False)
    m=hit(.2); r=int(torch.randint(1,3,(1,))); y=m*F.avg_pool2d(F.pad(y,(r,)*4,mode='reflect'),2*r+1,1)+(1-m)*y
    m=hit(.5); y=y*(m*2**u(-2.2,.7)+1-m)
    m=hit(.4); g=torch.cat([u(.85,1.25),torch.ones(n,1,1,1,device=x.device),u(.6,1.2)],1); y=y*(m*g+1-m)
    m=hit(.4); y=m*((y-.5)*u(.7,1.5)+.5)+(1-m)*y
    b=hit(.12); y=b*(y*torch.tensor([.3,.59,.11],device=x.device).view(1,3,1,1)).sum(1,keepdim=True)+(1-b)*y
    m=hit(.3); y=y+m*torch.randn_like(y)*u(.01,.07)
    return (y.clamp(0,1)*255).round(),b.view(-1)
def small(x,size): return F.interpolate(x.float(),(size,size),mode='bilinear',antialias=True).round().clamp(0,255)
def predict(m,blobs,size):
    m.eval(); P=[]
    with torch.no_grad():
        for p in range(0,len(blobs),256): P.append(torch.sigmoid(m(norm(small(pixels(blobs[p:p+256]),size))).float()).cpu().numpy())
    return np.concatenate(P)
YA,YB=[np.where(Y>=0,Y,np.where(P>.6,1,np.where(P<.15,0,-1))) for Y,P in ((VA[1],fill(SA,VA[1])),(VB[1],fill(SB,VB[1])))]
for d,Y in ((VA,YA),(VB,YB)): Y[:,BW]=np.concatenate([gray(pixels(d[0][p:p+256])).cpu().numpy() for p in range(0,len(d[0]),256)])
def score(p,Y): r=np.array([ap1(p[Y[:,k]>=0,k],Y[Y[:,k]>=0,k]) for k in range(K)]); return r
def train(m,size,epochs,lr,ck,amp=True):
    f=f'{NEW}/{ck}.pt'; e0=0; o=torch.optim.AdamW(m.parameters(),lr,weight_decay=.02); steps=len(ORDER)//BATCH; ema={k:v.detach().clone() for k,v in m.state_dict().items()}
    sch=torch.optim.lr_scheduler.LambdaLR(o,lambda i:min(1,(i+1)/max(1,steps))*(.5+.5*math.cos(math.pi*min(1,i/max(1,epochs*steps))))+1e-3)
    if os.path.exists(f): z=torch.load(f,map_location=dev); m.load_state_dict(z['m']); o.load_state_dict(z['o']); sch.load_state_dict(z['s']); e0=z['e']; ema=z['ema']
    amp=amp and dev=='cuda'; sc=torch.amp.GradScaler('cuda',enabled=amp); G=torch.from_numpy(GT); W=torch.from_numpy(np.where(TR[1]>=0,1.,.5).astype(np.float32)); EE=torch.from_numpy(ET); it=e0*steps
    for e in range(e0,epochs):
        m.train(); t0=time.time(); tot=0; perm=torch.from_numpy(ORDER[np.random.permutation(len(ORDER))])
        for s in range(steps):
            i=perm[s*BATCH:(s+1)*BATCH]; x=pixels([TR[0][j] for j in i.tolist()]); g=gray(x); x,b=aug(x,size); y=G[i].to(dev); w=W[i].to(dev); y[:,BW]=torch.maximum(g,b); w[:,BW]=1
            with torch.autocast('cuda',torch.float16,enabled=amp): h=m.feat(norm(x)) if hasattr(m,'feat') else None; q=m.fc(m.drop(h)) if h is not None else m(norm(x))
            l=(F.binary_cross_entropy_with_logits(q.float(),y,reduction='none')*w).sum(1).mean()/10
            if getattr(m,'like',None) is not None: l=l+.5*(1-F.cosine_similarity(m.like(h.float()),EE[i].to(dev).float())).mean()
            o.zero_grad(); sc.scale(l).backward(); sc.unscale_(o); nn.utils.clip_grad_norm_(m.parameters(),2.); sc.step(o); sc.update(); sch.step(); tot+=float(l.detach()); it+=1; d=min(.999,(1+it)/(10+it))
            with torch.no_grad():
                for k,v in m.state_dict().items(): ema[k]=ema[k].lerp(v,1-d) if v.dtype.is_floating_point else v.clone()
        torch.save({'m':m.state_dict(),'o':o.state_dict(),'s':sch.state_dict(),'e':e+1,'ema':ema},f+'.tmp'); os.replace(f+'.tmp',f)
        now={k:v.clone() for k,v in m.state_dict().items()}; m.load_state_dict(ema); p=predict(m,VA[0],size); m.load_state_dict(now)
        print(f'{ck}: epoch {e+1}/{epochs}, loss {tot/max(1,steps):.4f}, mAP {np.nanmean(score(p,YA)):.3f}, {time.time()-t0:.0f} s',flush=True)
    m.load_state_dict(ema)
def see(n,size,what):
    p=predict(n,VB[0],size); print(f'=== {what} {size}: test mAP {np.nanmean(score(p,YB)):.3f}; on what people marked alone {np.nanmean(score(p,VB[1])):.3f}',end='')
    if HELD.any():
        c=predict(n,[MX[i] for i in np.flatnonzero(HELD)],size); cat=T['cat']; o=p[YB[:,cat]==0,cat]; print(' | the cat, on photos not learnt from:',', '.join(f'{(c[:,cat]>=np.quantile(o,1-q)).mean():.2f} at {q:.1%} false alarms' for q in (.005,.002,.001)),end='')
        for t in ('books','vinyl','window','chair','sofa'):
            y=YM[HELD,T[t]]==1; print(f' | {t} {(c[y,T[t]]>=np.quantile(p[YB[:,T[t]]==0,T[t]],.995)).mean():.2f} of {int(y.sum())}' if y.any() else '',end='')
    print(flush=True)
NETS={}
for size in SIZES:
    n=Net(K,ET.shape[1])
    if os.path.exists(f'{ROOT}/float{size}.pt'): n.load_state_dict(torch.load(f'{ROOT}/float{size}.pt',map_location='cpu')['ema'])
    else: from_timm(n,PRETRAINED)
    n.to(dev); see(n,size,'model 2'); train(n,size,EPOCHS,float(E('LR',4e-4)),f'float{size}'); NETS[size]=n; see(n,size,'model 3')
#%%
#@title 6. Quantize to 8 bits and fine-tune
def ste(x,q): return x+(q-x).detach()
def fqw(w): s=(w.detach().abs().flatten(1).amax(1)/127).clamp_min(1e-8).view(-1,*[1]*(w.dim()-1)); return ste(w,torch.round(w/s).clamp(-127,127)*s)
class Obs(nn.Module):
    def __init__(s,pos): super().__init__(); s.pos=pos; s.register_buffer('m',torch.tensor(0.)); s.cal=False
    def scale(s): return (s.m/(255 if s.pos else 127)).clamp_min(1e-8)
    def forward(s,x):
        if s.cal: v=torch.quantile(x.detach().abs().flatten()[::max(1,x.numel()//500000)].float(),.9999); s.m.copy_(torch.maximum(s.m,v))
        k=s.scale(); return ste(x,torch.round(x/k).clamp(0 if s.pos else -127,255 if s.pos else 127)*k)
class QC(nn.Module):       # the convolution as the camera will do it: int8 weights per channel, uint8/int8 out
    def __init__(s,cb):
        super().__init__(); c,b=cb.c,cb.b; g=b.weight/torch.sqrt(b.running_var+b.eps)
        s.w=nn.Parameter((c.weight*g[:,None,None,None]).detach().clone()); s.bias=nn.Parameter((b.bias-b.running_mean*g).detach().clone()); s.st,s.pad,s.g,s.act=c.stride,c.padding,c.groups,cb.act; s.obs=Obs(cb.act)
    def forward(s,x): y=F.conv2d(x,fqw(s.w),s.bias,s.st,s.pad,1,s.g); return s.obs(F.relu6(y) if s.act else y)
class QIR(nn.Module):
    def __init__(s,b): super().__init__(); s.m=nn.Sequential(*[QC(c) for c in b.m]); s.res=b.res; s.obs=Obs(False) if b.res else None
    def forward(s,x): y=s.m(x); return s.obs(x+y) if s.res else y
class QNet(nn.Module):
    def __init__(s,n): super().__init__(); s.f=nn.Sequential(*[QC(l) if isinstance(l,CB) else QIR(l) for l in n.f]); s.w=nn.Parameter(n.fc.weight.detach().clone()); s.b=nn.Parameter(n.fc.bias.detach().clone()); s.pool=Obs(True)
    def forward(s,x): return F.linear(s.pool(s.f(x).mean((2,3))),fqw(s.w),s.b)
QN={}
for size,n in NETS.items():
    n.eval(); q=QNet(n).to(dev); obs=[o for o in q.modules() if isinstance(o,Obs)]
    for o in obs: o.cal=True
    with torch.no_grad():
        for s in range(8): q(norm(aug(pixels([TR[0][j] for j in rng.integers(0,len(TR[0]),min(BATCH,64)).tolist()]),size)[0]))
    for o in obs: o.cal=False
    assert all(bool(torch.isfinite(o.m)) for o in obs),'the calibration broke: run this step again'
    print(f'{size}: mAP right after quantizing {np.nanmean(score(predict(q,VB[0],size),YB)):.3f}'); train(q,size,QAT_EPOCHS,3e-5,f'int8b-{size}',amp=False); QN[size]=q; see(q,size,'int8')
#%%
#@title 7. Thresholds, and which tags stay
BROAD=set('person tree grass water sky building landscape architecture indoors vehicle animal food street city flowers car road mountains wall window'.split())
def thresholds(pa,pb):
    """surer than on all but 0.5% of the photos without it (2% for the broad ones), right 8 times out of 10, and it finds a third of them"""
    thr=np.full(K,2.); rows=[]
    for k,n in enumerate(NAMES):
        best=2.; Y=YA[:,k]; neg=pa[Y==0,k]; pos=pa[Y==1,k]
        if len(pos)>=8 and len(neg):
            t0=np.quantile(neg,.98 if n in BROAD else .995); p,y=pa[Y>=0,k],Y[Y>=0]; good=[t for t in np.arange(.02,.97,.01) if (p>=t).sum()>=5 and y[p>=t].mean()>=.8]
            if good: best=max(t0,good[0])
        Y=YB[:,k]; pos=pb[Y==1,k]; neg=pb[Y==0,k]; f=float((pos>=best).mean()) if len(pos) else 0.; w=float((neg>=best).mean()) if len(neg) else 0.; r=float((pos>=best).sum()/max(1,(pos>=best).sum()+(neg>=best).sum()))
        why='' if f>=.33 and r>=.7 else 'finds too few' if r>=.7 else 'too often wrong'
        if not why: thr[k]=best
        rows.append((n,'off: '+why if why else 'on',round(best,3),round(f,2),round(r,2),round(w,4),round(ap1(pb[Y>=0,k],Y[Y>=0]),2),len(pos),int((VB[1][:,k]==1).sum())))
    return thr,pd.DataFrame(rows,columns=['tag','state','threshold','found','right','false alarms','AP','in the test','of them by people'])
THR={}; PA={}; PB={}
for size,q in QN.items():
    PA[size],PB[size]=predict(q,VA[0],size),predict(q,VB[0],size); THR[size],R=thresholds(PA[size],PB[size]); R.to_csv(f'{NEW}/report-{size}.csv',index=False)
    print(f'\n=== {size}: {(THR[size]<1).sum()} of {K} tags stay, test mAP {np.nanmean(R.AP):.3f}, false tags a photo {sum((PB[size][YB[:,k]==0,k]>=THR[size][k]).mean() for k in range(K) if THR[size][k]<1):.2f}'); print(R.to_string(index=False) if size==SIZES[0] else R[R.state!='on'].to_string(index=False))
#%%
#@title 8. Your photos, and the files for the camera
def q8(w): s=(w.abs().flatten(1).amax(1)/127).clamp_min(1e-8); return torch.round(w/s.view(-1,*[1]*(w.dim()-1))).clamp(-127,127).to(torch.int8).cpu().numpy(),s.cpu().numpy()
def export(qn,size):
    A={}; topo=[]
    def put(c):
        i=len(A)//3; w,s=q8(c.w.detach()); A[f'w{i}'],A[f's{i}'],A[f'b{i}']=w,s,c.bias.detach().cpu().numpy(); topo.append({'op':'conv','i':i,'stride':c.st[0],'groups':c.g,'relu6':c.act,'out_scale':float(c.obs.scale())})
    for l in qn.f:
        if isinstance(l,QC): put(l)
        else:
            if l.res: topo.append({'op':'save'})
            for c in l.m: put(c)
            if l.res: topo.append({'op':'add','out_scale':float(l.obs.scale())})
    i=len(A)//3; w,s=q8(qn.w.detach()); A[f'w{i}'],A[f's{i}'],A[f'b{i}']=w,s,qn.b.detach().cpu().numpy(); topo+=[{'op':'pool','out_scale':float(qn.pool.scale())},{'op':'fc','i':i}]
    x=small(pixels(VB[0][:16]),size); qn.eval()
    with torch.no_grad(): ref=qn(norm(x)).cpu().numpy()
    np.savez_compressed(f'{NEW}/model-{size}.npz',ref_in=x.to(torch.uint8).cpu().numpy(),ref_out=ref,thr=THR[size],**A)
    json.dump({'tags':NAMES,'size':size,'mean':127.5,'std':127.5,'topology':topo},open(f'{NEW}/model-{size}.json','w'))
OUT=['report-%d.csv'%s for s in SIZES]
for size,q in QN.items():
    export(q,size); OUT+=[f'model-{size}.npz',f'model-{size}.json']
    if MY:
        p=predict(q,MX,size); page(f'mine-{size}',[(n,MTH[i],', '.join(NAMES[k] for k in np.argsort(-p[i]) if p[i,k]>=THR[size][k]) or '-','teacher: '+(', '.join(NAMES[k] for k in np.argsort(-PM[i]) if PM[i,k]>.5) or '-')) for i,n in enumerate(MY)],f'Model {size}'); OUT.append(f'mine-{size}.html')
        np.savez_compressed(f'{NEW}/mine-{size}.npz',p=p.astype(np.float32),t=PM.astype(np.float32),names=np.array(MY)); OUT.append(f'mine-{size}.npz')
np.savez_compressed(f'{NEW}/truth.npz',ya=YA.astype(np.int8),yb=YB.astype(np.int8),ha=VA[1],hb=VB[1],names=np.array(NAMES),held=HELD,num=NUM,ym=YM); OUT.append('truth.npz')
for s in SIZES:
    for w,p in (('a',PA[s]),('b',PB[s])): np.savez_compressed(f'{NEW}/scores-{s}-{w}.npz',p=np.round(p*255).astype(np.uint8)); OUT.append(f'scores-{s}-{w}.npz')
Z=NEW+'/camera-tags-v3.zip'
with zipfile.ZipFile(Z,'w',zipfile.ZIP_DEFLATED) as z:
    for f in OUT: z.write(f'{NEW}/{f}',f)
print('Done:',Z,f'{os.path.getsize(Z)/1e6:.1f} MB')
