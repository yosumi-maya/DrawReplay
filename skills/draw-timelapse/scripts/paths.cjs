const clamp=(x,lo=0,hi=1)=>x<lo?lo:x>hi?hi:x
const smooth=t=>t>=1?1:t<=0?0:t*t*(3-2*t)
function along(d){
  const tokens=d.match(/[MLCQZ]|-?(?:\d*\.)?\d+/g)
  const points=[]
  let x=0,y=0,len=0,k=0
  const get=()=>+tokens[k++]
  function emit(a,b){
    if(points.length)len+=Math.hypot(x-a,y-b)
    x=a;y=b
    points.push({x,y,s:len})
  }
  while(k<tokens.length){
    const c=tokens[k++]
    if(c==='M')emit(get(),get())
    else if(c==='Z')emit(points[0].x,points[0].y)
    else if(c==='L')emit(get(),get())
    else if(c==='C'||c==='Q'){
      let x0=x,y0=y,x1=get(),y1=get(),x2=get(),y2=get(),x3=x2,y3=y2
      if(c==='C'){x3=get();y3=get()}
      else{x2=(2*x1+x3)/3;y2=(2*y1+y3)/3;x1=(2*x1+x0)/3;y1=(2*y1+y0)/3}
      let steps=Math.max(8,Math.ceil((Math.hypot(x0-x1,y0-y1)+Math.hypot(x1-x2,y1-y2)+Math.hypot(x2-x3,y2-y3))/2))
      for(let j=1;j<=steps;++j){
        let t=j/steps,r=1-t
        emit(r*r*r*x0+3*r*r*t*x1+3*r*t*t*x2+t*t*t*x3,r*r*r*y0+3*r*r*t*y1+3*r*t*t*y2+t*t*t*y3)
      }
    }else throw new Error(d+': '+c)
  }
  if(!Number.isFinite(len))throw new Error(d)
  function at(u){
    let s=clamp(u)*len,l=0,h=points.length-1
    while(l+1<h){
      let m=(l+h)>>1
      if(points[m].s>s)h=m
      else l=m
    }
    let a=points[l],b=points[h],t=(s-a.s)/(b.s-a.s||1)
    return [a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t]
  }
  return {at,len,points}
}
const PI=Math.PI
function random(seed){return ()=>{seed=Math.imul(seed,1664525)+1013904223|0;return (seed>>>0)/4294967296}}
function scalePath(d,W,H){
  if(typeof d!=='string'||!/^M[0-9 .LQCZ-]+$/.test(d)||d.length>12000)throw Error('Use M L Q C Z with explicit commands')
  let n=0
  return d.replace(/-?(?:\d*\.)?\d+/g,t=>{
    if(+t< -200||+t>1200)throw Error('Coordinate outside margin')
    return (+t*(n++%2?H:W)/1000).toFixed(3)
  })
}
module.exports={along,clamp,PI,smooth,random,scalePath}
