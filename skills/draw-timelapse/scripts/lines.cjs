// Geometry and pressure adapted from Summer Breeze. No pre-recorded image coordinates.
const {along,clamp,random,PI}=require('./paths.cjs')
module.exports=function lines({W,H,N,src,zones,plan,detail}){
 const L=new Float32Array(N),gray=new Float32Array(N),ridge=new Float32Array(N)
 const mask=new Uint8Array(N),score=new Float32Array(N)
 for(let i=0,j=0;i<N;i++,j+=3)L[i]=src[j]*.28+src[j+1]*.55+src[j+2]*.17
 gray.set(L)
 for(let i=W+1;i<N-W-1;i++)gray[i]=(4*L[i]+L[i-1]+L[i+1]+L[i-W]+L[i+W])/8
 const delta=(a,b)=>Math.max(Math.abs(gray[a]-gray[b]),.48*Math.abs(src[3*a]-src[3*b]),.48*Math.abs(src[3*a+2]-src[3*b+2]))
 const axis=new Int32Array(N)
 for(let y=1;y<H-1;y++)for(let x=1,i=y*W+x;x<W-1;x++,i++){
   let gx=delta(i-1,i+1),gy=delta(i-W,i+W)
   score[i]=Math.hypot(gx,gy);axis[i]=gx>gy?1:W
   if(x<4||y<4||x>=W-4||y>=H-4)continue
   for(let k of [1,W,W+1,W-1])for(let r of [2,4]){
     let a=gray[i+r*k],b=gray[i-r*k],s=Math.min(a,b)-gray[i]-r*2
     if(s>ridge[i])ridge[i]=s
   }
 }
 const th=58-detail*.415
 for(let i=W+1;i<N-W-1;i++){
   let k=axis[i]
   if(ridge[i]>th*.68)mask[i]=1
   else if(k&&score[i]>th&&score[i]>=score[i-k]&&score[i]>score[i+k]&&Math.max(ridge[i-k],ridge[i+k])<th*.68)mask[i]=1
 }
 // Zhang-Suen thinning of connected dark ridges.
 const off=[-W,-W+1,1,W+1,W,W-1,-1,-W-1],drop=[]
 for(let r=0;r<10;r++){
   let changed=0
   for(let phase=0;phase<2;phase++){
     for(let i=W+1;i<N-W-1;i++)if(mask[i]){
       let n=0,s=0,prev=mask[i+off[7]]
       for(let k of off){let b=mask[i+k];n+=b;s+=b&&!prev?1:0;prev=b}
       if(n<2||n>6||s!==1)continue
       const a=mask[i-W],b=mask[i+1],c=mask[i+W],d=mask[i-1]
       if(phase?a&&d&&(b||c):b&&c&&(a||d))continue
       drop.push(i)
     }
     changed+=drop.length;for(let i of drop)mask[i]=0;drop.length=0
   }
   if(!changed)break
 }
 const paths=[]
 function walk(p){
   for(;;){
     let i=p.at(-1),j=p[Math.max(0,p.length-6)],dx=i%W-j%W,dy=Math.trunc(i/W)-Math.trunc(j/W)
     mask[i]=0
     let next=0,best=-.5
     for(let k of off)if(mask[i+k]){
       let u=(i+k)%W-i%W,v=Math.trunc((i+k)/W)-Math.trunc(i/W)
       let cost=(u*dx+v*dy)/(Math.hypot(u,v)*Math.hypot(dx,dy)||1)-.04*Math.abs(u*v)
       if(cost>best){next=i+k;best=cost}
     }
     if(!next)break
     p.push(next)
   }
 }
 const scale=Math.max(W,H)/1300
 for(let pass=0;pass<2;pass++)for(let i=0;i<N;i++)if(mask[i]){
   if(!pass&&off.reduce((v,k)=>v+mask[i+k],0)>1)continue
   let p=[i];walk(p);p.reverse();walk(p)
   if(p.length<Math.max(4,scale*(21-detail*.17)))continue
   let pts=[],dark=0
   for(let j=0;j<p.length;j++){
     let b=p[j];dark+=ridge[b]
     if(j%3&&j!==p.length-1)continue
     let a=p[Math.max(0,j-1)],c=p[Math.min(p.length-1,j+1)]
     pts.push([.5+(a%W+2*(b%W)+c%W)/4,.5+((a/W|0)+2*(b/W|0)+(c/W|0))/4])
   }
   paths.push({pts,len:p.length,z:zones[p[p.length>>1]],w:Math.max(.95,Math.sqrt(scale)*(1.45+clamp(dark/p.length/69)*1.8))})
 }
 paths.sort((a,b)=>b.len-a.len)
 paths.length=Math.min(paths.length,700+45*detail)
 const rank=p=>p.z*3+(p.len>scale*93?0:p.len>scale*36?1:2)
 paths.sort((a,b)=>rank(a)-rank(b))
 let last=[W*.5,H*.3]
 for(let k=0;k<paths.length;k++){
   let best=Infinity,pick=k,rev=false
   for(let j=k;j<Math.min(paths.length,k+120)&&rank(paths[j])===rank(paths[k]);j++){
     let p=paths[j].pts
     for(let v of [0,1]){
       let q=v?p.at(-1):p[0],c=Math.hypot(last[0]-q[0],last[1]-q[1])
       if(c<best){pick=j;best=c;rev=v}
     }
   }
   let s=paths[pick];paths[pick]=paths[k];paths[k]=s
   if(rev)s.pts.reverse()
   last=s.pts.at(-1)
   s.rough=s.len>=scale*65||k<12
   s.d='M'+s.pts.map(x=>x.join(' ')).join(' L')
   delete s.pts
 }
 const adapt=p=>{
   let d=require('./paths.cjs').scalePath(p.d,W,H)
   return {d,w:clamp(Number(p.width)||2,.5,14)*Math.max(.48,scale),z:-1,rough:p.rough!==false}
 }
 const guides=(plan.guides||[]).map(p=>adapt(p)).map(p=>({...p,...along(p.d)}))
 const manual=(plan.lines||[]).map(adapt)
 const inkPaths=(plan.replaceLines?manual:manual.concat(paths)).map(p=>({...p,...along(p.d)})).filter(p=>p.len>0)
 if(!inkPaths.length&&L.some(x=>x<254))console.warn('No reliable linework; redistributing time to color passes.')
 const rng=random(964),ink=new Uint8Array(N),blue=new Uint8Array(N),at=[new Float32Array(N),new Float32Array(N)]
 for(let pass=0;pass<2;pass++){
   let dry=!pass,draw=dry?guides.concat(inkPaths.filter(p=>p.rough)):inkPaths
   let clock=0,canvas=dry?blue:ink
   for(const p of draw){
     let phase=600*rng(),dur=(Math.pow(p.len,.85)+12)*(.92+.17*rng())*(plan.regions[p.z]?.weight||1)
     for(let copy=0;copy<(dry&&p.len>70?2:1);copy++){
       let n=Math.ceil(p.len*1.45)
       for(let j=0;j<=n;j++){
         let t=j/n,u=t-Math.sin(2*PI*t)*.43/(2*PI),[x,y]=p.at(u),v=u*p.len
         if(dry){
           let a=scale*(copy?1.7:1),k=phase+copy*202
           x+=a*(2.5*Math.sin(k+v*.011)+.8*Math.sin(k+v*.037)+.23*Math.sin(v*.21+k))
           y+=a*(2.9*Math.sin(77+k*3+v*.012)+.69*Math.cos(k+v*.051)+.19*Math.sin(v*.18+2*k))
         }
         let taper=clamp(Math.min(u,1-u)*Math.max(5,p.len/30))
         let r=p.w*(dry?.57:.53)*(.23+.77*Math.sqrt(taper))*(.93+.12*Math.cos(phase+u*6.2)+.07*Math.sin(v*.027-phase))
         for(let yy=Math.max(0,Math.floor(y-r-1));yy<=Math.min(H-1,y+r+1);yy++)
         for(let xx=Math.max(0,Math.floor(x-r-1));xx<=Math.min(W-1,x+r+1);xx++){
           let i=yy*W+xx
           let a=clamp(r+.65-Math.hypot(xx+.5-x,yy+.5-y))*(dry?(copy?.29:.72)*(.62+.38*rng()):.68+.32*clamp((220-L[i])/190))
           if(a<=0)continue
           if(!canvas[i])at[pass][i]=clock+t*dur
           canvas[i]=Math.max(canvas[i],Math.round(a*255))
         }
       }
       clock+=dur+9
     }
   }
   for(let i=0;i<N;i++)at[pass][i]/=clock||1
 }
 return {ink,blue,at,paths:inkPaths.map(({d,w,z,rough})=>({d,w,z,rough}))}
}

