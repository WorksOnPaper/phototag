let H;
async function work(m){
  const f=m.file,b=new Uint8Array(await f.slice(0,16).arrayBuffer()),heic=String.fromCharCode(...b.slice(4,8))==='ftyp';let bmp,W,Ht;
  if(heic){if(!H)H=await libheif();const d=new H.HeifDecoder(),r=d.decode(new Uint8Array(await f.arrayBuffer()));if(!r||!r.length)throw Error('decode');const i=r[0];W=i.get_width();Ht=i.get_height();const id=new ImageData(W,Ht);await new Promise((ok,no)=>i.display(id,x=>x?ok():no(Error('display'))));for(const x of r)x.free&&x.free();bmp=await createImageBitmap(id)}
  else{bmp=await createImageBitmap(f);W=bmp.width;Ht=bmp.height}
  if(Math.min(W,Ht)<200)throw Error('small');
  /* halve step by step, so that the small picture is clean */
  let k=Math.min(1,800/Math.max(W,Ht)),w=Math.round(W*k),h=Math.round(Ht*k),c=new OffscreenCanvas(w,h),x=c.getContext('2d',{willReadFrequently:true});x.imageSmoothingQuality='high';x.drawImage(bmp,0,0,w,h);bmp.close();
  const p=x.getImageData(0,0,w,h).data,g=new Float32Array(w*h);for(let i=0;i<w*h;i++)g[i]=.3*p[i*4]+.59*p[i*4+1]+.11*p[i*4+2];
  /* sharpness: the best tenth of the 8 x 8 parts, so that a blurred background does no harm */
  const part=new Float32Array(64),n=new Int32Array(64);for(let j=1;j<h-1;j++)for(let i=1;i<w-1;i++){const o=j*w+i,l=4*g[o]-g[o-1]-g[o+1]-g[o-w]-g[o+w],q=(j*8/h|0)*8+(i*8/w|0);part[q]+=l*l;n[q]++}
  const sh=[...part].map((v,i)=>v/n[i]).sort((a,b)=>b-a).slice(0,6).reduce((a,b)=>a+b,0)/6;let mean=0;for(const v of g)mean+=v;mean/=g.length;
  const s=new OffscreenCanvas(8,8),y=s.getContext('2d',{willReadFrequently:true});y.imageSmoothingQuality='high';const mid=new OffscreenCanvas(64,64),z=mid.getContext('2d');z.imageSmoothingQuality='high';z.drawImage(c,0,0,64,64);y.drawImage(mid,0,0,8,8);const e=y.getImageData(0,0,8,8).data,d=new Float32Array(192);for(let i=0;i<64;i++)for(let q=0;q<3;q++)d[i*3+q]=e[i*4+q]/255;
  return{jpeg:await c.convertToBlob({type:'image/jpeg',quality:.84}),w,h,sharp:Math.sqrt(sh),mean,d}}
onmessage=async e=>{try{postMessage({id:e.data.id,...await work(e.data)})}catch(x){postMessage({id:e.data.id,error:String(x&&x.message||x)})}};
