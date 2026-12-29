// First contact with a pressure-varying round brush determines local arrival.
// The automatic order handles areas the AI has not explicitly painted.
const {scalePath,along,clamp,PI,random}=require('./paths.cjs')
module.exports=function brush(job,time,layer){
 const {W,H,N,plan}=job,paths=plan.brushes?.[layer]
 if(!paths?.length)return
 const strokes=paths.map(q=>{
   const line=along(scalePath(q.d,W,H))
   if(!(q.r>=1&&q.r<=250&&line.len>0))throw Error('Invalid brush radius or length')
   return {line,r:Math.max(1,Math.max(W,H)/1402*q.r),weight:(12+line.len**.84)*(q.r/46)**.15}
 })
 let total=strokes.reduce((s,q)=>s+q.weight+9,0),clock=0,seen=new Uint8Array(N),count=0
 const rng=random(821762)
 for(const {line,r,weight} of strokes){
   const phi=rng()*7,n=Math.ceil(line.len/Math.min(4,r*.3))
   for(let k=0;k<=n;k++){
      let u=k/n,t=u-.32*Math.sin(u*2*PI)/(2*PI),[x,y]=line.at(t)
      let radius=r*(.93+.09*Math.sin(t*5.56+phi)+.03*Math.sin(t*18+phi))*(.42+.58*Math.sqrt(clamp(line.len*t/r*.87)))
      for(let yy=Math.max(0,Math.floor(y-radius));yy<=Math.min(H-1,y+radius);yy++){
         let reach=Math.sqrt(Math.max(0,radius*radius-(yy-y)**2))
         for(let xx=Math.max(0,Math.ceil(x-reach));xx<=Math.min(W-1,x+reach);xx++){
           let i=yy*W+xx
           if(!seen[i]){time[i]=(clock+weight*u)/total;seen[i]=1;count++}
         }
      }
   }
   clock+=weight+9
 }
 // Reserve a proportion of the stage for the remaining automatically planned strokes.
 const share=Math.sqrt(count/N)
 for(let i=0;i<N;i++)time[i]=seen[i]?share*time[i]:share+(1-share)*time[i]
 console.log('Manual brush coverage',layer,(100*count/N).toFixed(1)+'%')
}
