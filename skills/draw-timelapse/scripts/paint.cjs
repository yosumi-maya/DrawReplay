const {clamp}=require('./paths.cjs')
module.exports=function paint({W,H,N,src,plan,zones},ink){
 const parent=new Int32Array(N),size=new Int32Array(N).fill(1),mean=Float32Array.from(src)
 const edges=Array.from({length:64},()=>[])
 function link(i,j){
   if(zones[i]!==zones[j])return
   const a=i*3,b=j*3
   let k=Math.max(Math.abs(src[a]-src[b]),Math.abs(src[a+1]-src[b+1]),Math.abs(src[a+2]-src[b+2]))
   edges[Math.min(63,k)].push(i*2+(j===i-1?0:1))
 }
 for(let i=0;i<N;i++){parent[i]=i;if(i%W)link(i,i-1);if(i>=W)link(i,i-W)}
 function find(i){while(parent[i]!==i){parent[i]=parent[parent[i]];i=parent[i]}return i}
 for(let pass=0;pass<2;pass++)for(let k=0;k<(pass?64:27);k++)for(let e of edges[k]){
   let i=e>>1,a=find(i),b=find(i-(e&1?W:1))
   if(a===b)continue
   if(size[a]<size[b]){let t=a;a=b;b=t}
   if(pass){if(size[b]>Math.max(16,N/19000))continue}
   else{
     let d=0
     for(let c=0;c<3;c++)d+=(mean[a*3+c]-mean[b*3+c])**2
     if(d>1500||k>6+250/size[b])continue
   }
   parent[b]=a;size[a]+=size[b]
   for(let c=0;c<3;c++)mean[a*3+c]+=(mean[b*3+c]-mean[a*3+c])*size[b]/size[a]
 }
 const islands=new Map(),flat=Buffer.alloc(3*N),shade=Buffer.alloc(3*N)
 const at=[new Float32Array(N),new Float32Array(N),new Float32Array(N)]
 for(let i=0;i<N;i++){
   const id=find(i),x=i%W,y=i/W|0
   if(!islands.has(id))islands.set(id,{list:[],x:0,y:0,xx:0,xy:0,yy:0,z:zones[i],l:0,edge:0})
   const p=islands.get(id)
   p.list.push(i);p.x+=x;p.y+=y;p.xx+=x*x;p.xy+=x*y;p.yy+=y*y
   if(!x||!y||x===W-1||y===H-1)p.edge++
   let j=3*i,lum=src[j]*.28+src[j+1]*.55+src[j+2]*.17
   p.l+=lum
   let brightest=Math.max(mean[id*3],mean[id*3+1],mean[id*3+2])
   for(let c=0;c<3;c++){
     let a=src[j+c],col=mean[id*3+c],dark=clamp((184-lum)/158)
     let b=col*.93+.07*a+(255-col)*(.04+.35*dark)
     let q=ink[i]/255*.84
     flat[j+c]=Math.round((1-q)*b+q*(c===1?34:47))
     let hl=clamp((lum-177)/76)*clamp((a-col+32)/44)
     let dim=brightest>247&&lum>245&&p.z===plan.regions.length?0:hl
     shade[j+c]=Math.round(clamp(.67*a+.23*col+.1*flat[j+c]-dim*(12+.34*(a-col)),0,255))
   }
 }
 const arr=[...islands.values()]
 for(let p of arr){
   let n=p.list.length;p.l/=n
   const r=plan.regions[p.z]
   p.a=r?.angle!=null?r.angle*Math.PI/180:.5*Math.atan2(2*(p.xy-p.x*p.y/n),p.xx-p.yy-(p.x*p.x-p.y*p.y)/n)
   p.x/=n;p.y/=n
   p.priority=p.z*10000+(p.edge>(W+H)*.04&&!r?4000:0)+(n>N*.003?0:n>N*.0003?1000:2000)
   p.loc=Math.floor(p.y*6/H)*8+Math.floor(p.x*8/W)
 }
 for(let layer=0;layer<3;layer++){
   const from=[null,flat,shade][layer],to=[flat,shade,src][layer],time=at[layer]
   const rank=p=>p.priority+(layer===0?0:Math.floor(p.l/64)*140)+p.loc
   arr.sort((a,b)=>rank(a)-rank(b)||b.list.length-a.list.length)
   let clock=0
   for(const p of arr){
     let r=plan.regions[p.z],theta=p.a+(r?.angle!=null?0:[0,.23,-.26][layer])
     let cos=Math.cos(theta),sin=Math.sin(theta)
     let radius=clamp(Math.sqrt(p.list.length)*.12,2,Math.max(3,Math.max(W,H)*[.034,.025,.015][layer]))
     let lo=Infinity,hi=-Infinity,importance=0
     // Consecutive passes turn around along the principal axis of each curved strip.
     for(let i of p.list){
       let x=i%W-p.x,y=(i/W|0)-p.y,u=x*cos+y*sin,v=y*cos-x*sin
       let width=radius*1.65
       v+=width*(.29*Math.sin(u/(width*2)+p.a)+.06*Math.sin(u/width*1.51))+.43*Math.sin(.34*x+.43*y)
       let stripe=Math.floor(v/width),across=v/width-stripe-.5
       let arrival=stripe*(W+H)*2+(stripe%2?-u:u)+width*across*across
       time[i]=arrival;lo=Math.min(lo,arrival);hi=Math.max(hi,arrival)
       let j=3*i,change=0
       for(let c=0;c<3;c++)change+=Math.abs(to[j+c]-(from?from[j+c]:255-ink[i]*.84))
       importance+=clamp(change/[125,45,18][layer])
     }
     let dur=(r?.weight||1)*Math.pow(importance+.001*p.list.length,.71)
     // Remove gaps between stripes so a large brush moves at a steady visible rate.
     p.list.sort((a,b)=>time[a]-time[b])
     for(let k=0;k<p.list.length;k++)time[p.list[k]]=clock+dur*k/p.list.length
     clock+=dur
   }
   for(let i=0;i<N;i++)time[i]=clamp(time[i]/clock)
 }
 return {flat,shade,at,count:arr.length}
}
