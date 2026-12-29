// Node 18+, ffmpeg and ffprobe. Run without arguments for usage.
const fs=require('node:fs'),path=require('node:path'),{execFileSync,spawn}=require('node:child_process')
const {once}=require('node:events')
const {smooth}=require('./paths.cjs')
const [input,output,...args]=process.argv.slice(2)
if(!output){console.log('node render.cjs INPUT NEW_FOLDER [--plan plan.json] [--seconds 60] [--fps 30] [--edge 1920] [--detail 60] [--preview]');process.exit(output===undefined&&input?1:0)}
const opts={}
for(let i=0;i<args.length;i++){
 let k=args[i]
 if(!['--plan','--seconds','--fps','--edge','--detail','--preview'].includes(k))throw Error('Unknown option '+k)
 opts[k]=k==='--preview'?true:args[++i]
 if(!opts[k])throw Error('Missing value for '+k)
}
function check(x,min,max){if(!Number.isFinite(x)||x<min||x>max)throw Error('Expected number '+min+'..'+max+', got '+x);return x}
const num=(key,d,min,max)=>Math.round(check(Number(opts['--'+key]??d),min,max))
const fps=num('fps',30,12,60),seconds=num('seconds',60,5,600),edge=num('edge',1920,64,4096),detail=num('detail',60,0,100)
const plan=opts['--plan']?JSON.parse(fs.readFileSync(opts['--plan'],'utf8').replace(/^\uFEFF/,'')):{}
plan.regions??=[];plan.spans??=[16,29,24,17,10,4]
if(!Array.isArray(plan.regions)||plan.regions.length>64||!Array.isArray(plan.spans)||plan.spans.length!==6)throw Error('Expected up to 64 regions and 6 spans')
plan.spans.forEach(v=>check(v,1,120))
const srcFile=fs.realpathSync(input),out=path.resolve(output)
if(fs.existsSync(out)&&fs.readdirSync(out).length)throw Error('Choose a new or empty directory: '+out)
const stream=JSON.parse(execFileSync('ffprobe',['-v','error','-select_streams','v:0','-show_entries','stream=width,height','-of','json',srcFile])).streams[0]
if(!stream||stream.width*stream.height>64000000)throw Error('Image missing or over 64 megapixels')
const ratio=Math.min(1,edge/Math.max(stream.width,stream.height),Math.sqrt(8500000/(stream.width*stream.height)))
const filter="scale='max(1,round(iw*"+ratio+"))':'max(1,round(ih*"+ratio+"))':flags=lanczos,format=rgba"
const pam=execFileSync('ffmpeg',['-v','error','-protocol_whitelist','file,pipe','-i',srcFile,'-frames:v','1','-vf',filter,'-c:v','pam','-f','image2pipe','-'],{maxBuffer:36e6})
const offset=pam.indexOf('ENDHDR\n')+7,header=pam.toString('ascii',0,offset)
const W=Number(header.match(/WIDTH (\d+)/)?.[1]),H=Number(header.match(/HEIGHT (\d+)/)?.[1]),N=W*H
const raw=pam.subarray(offset)
if(raw.length!==4*N)throw Error('Incomplete decode')
const src=Buffer.alloc(3*N),zones=new Uint8Array(N).fill(plan.regions.length)
for(let i=0;i<N;i++)for(let c=0;c<3;c++)src[3*i+c]=255-Math.round((255-raw[4*i+c])*raw[4*i+3]/255)
for(let [z,r] of plan.regions.entries()){
 const box=r.box
 if(!Array.isArray(box)||box.length!==4||box[0]>=box[2]||box[1]>=box[3])throw Error('Invalid box '+z)
 const [l,t,h,b]=box.map(x=>check(x,0,1000)/1000)
 check(r.weight??1,.1,5);if(r.angle!=null)check(r.angle,-360,360)
 for(let y=Math.floor(t*H);y<Math.ceil(b*H);y++)for(let x=Math.floor(l*W);x<Math.ceil(h*W);x++){
   let i=y*W+x;if(zones[i]===plan.regions.length)zones[i]=z
 }
}
fs.mkdirSync(out,{recursive:true})
const file=f=>path.join(out,f),job={W,H,N,src,zones,plan,detail}
const pen=require('./lines.cjs')(job),paint=require('./paint.cjs')(job,pen.ink)
paint.at.forEach((times,i)=>require('./brush.cjs')(job,times,i))
const layers=[Buffer.alloc(N*3,255),Buffer.alloc(N*3),Buffer.alloc(N*3),paint.flat,paint.shade,src]
for(let i=0;i<N;i++)for(let c=0;c<3;c++){
 layers[1][3*i+c]=255-Math.round([186,140,98][c]*pen.blue[i]/255)
 layers[2][3*i+c]=255-Math.round([210,222,210][c]*pen.ink[i]/255)
}
const frames=seconds*fps,times=pen.at.concat(paint.at)
const inArgs=['-v','error','-f','rawvideo','-pix_fmt','rgb24','-s',W+'x'+H,'-framerate',String(fps),'-i','pipe:0']
const png=(name,buf)=>execFileSync('ffmpeg',[...inArgs,'-frames:v','1','-n',file(name+'.png')],{input:buf})
const names=['01-sketch','02-ink','03-flat','04-shade','05-final']
for(let i=0;i<5;i++)png(names[i],layers[i+1])
const spans=plan.spans.slice()
for(let i=0;i<5;i++)if(layers[i].equals(layers[i+1]))spans[i]=0
if(!spans.slice(0,5).some(Boolean)){
  console.warn('No visible content on white paper. Exporting a blank hold.')
}
const total=spans.reduce((a,b)=>a+b,0)
const data={W,H,seconds,fps,paths:pen.paths.length,patches:paint.count,detail,plan,spans}
fs.writeFileSync(file('analysis.json'),JSON.stringify(data,null,2))
fs.writeFileSync(file('lines.json'),JSON.stringify(pen.paths))
console.log('Canvas',W,H,'Ink paths',pen.paths.length,'Color patches',paint.count)
if(!pen.paths.length)console.warn('No contours detected. Inspect the source and add manual lines or increase detail.')
// Animate only changing pixels. No end-frame replacement.
function* render(){
 let buf=Buffer.alloc(3*N,255),begin=0,sum=0
 for(let stage=0;stage<5;stage++){
   if(!spans[stage])continue
   sum+=spans[stage]
   const end=Math.round(frames*sum/total),len=end-begin
   if(len<4)throw Error('Stage too short. Increase seconds or adjust spans.')
   const ramp=Math.max(1,Math.round(len*[.003,.002,.005,.009,.012][stage]))
   const bins=Array.from({length:len},()=>[]),from=layers[stage],to=layers[stage+1]
   const changed=[]
   for(let i=0,j=0;i<N;i++,j+=3){
     if(from[j]===to[j]&&from[j+1]===to[j+1]&&from[j+2]===to[j+2])continue
     let t=times[stage][i]
     if(stage===1&&pen.blue[i])changed.push(i)
     if(stage===1&&!pen.ink[i])continue
     bins[1+Math.floor(t*(len-ramp-2))].push(i)
   }
   for(let k=0;k<len;k++){
     if(stage===1){
       const u=k/(len-1),a=(.33+.67*(1-smooth(u/.065)))*(1-smooth((u-.9)/.09))
       if(u<=.07||u>=.9)for(let i of changed){
         if(pen.ink[i]&&k>=1+Math.floor(times[stage][i]*(len-ramp-2)))continue
         for(let j=3*i,c=j;c<j+3;c++)buf[c]=Math.round(255-(255-from[c])*a)
       }
     }
     for(let f=Math.max(0,k-ramp+1);f<=k;f++){
       let a=smooth((k-f+1)/ramp)
       for(let i of bins[f])for(let j=i*3,c=j;c<j+3;c++){
         let old=stage===1?255-(255-from[c])*.33:from[c]
         buf[c]=Math.round(old+a*(to[c]-old))
       }
     }
     yield buf
   }
   if(!buf.equals(to))throw Error('Incomplete pass '+names[stage])
   begin=end
 }
 console.log('Final RGB matches before encoding')
 while(begin++<frames)yield buf
}
async function main(){
 if(opts['--preview']){for(let frame of render()){};return}
 const temp=file('encoding.mp4')
 const enc=spawn('ffmpeg',[...inArgs,'-an','-vf','pad=ceil(iw/2)*2:ceil(ih/2)*2:color=white,scale=out_color_matrix=bt709,format=yuv420p','-c:v','libx264','-crf','15','-preset','veryfast','-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709','-movflags','+faststart','-n',temp],{windowsHide:true,stdio:['pipe','ignore','inherit']})
 const done=once(enc,'close')
 enc.stdin.on('error',()=>{})
 try{
   for(const frame of render())await new Promise((ok,bad)=>enc.stdin.write(frame,e=>e?bad(e):ok()))
   enc.stdin.end()
   if((await done)[0])throw Error('FFmpeg failed')
   const count=Number(execFileSync('ffprobe',['-v','error','-select_streams','v:0','-show_entries','stream=nb_frames','-of','csv=p=0',temp]))
   if(count!==frames)throw Error('Unexpected frame count '+count)
   fs.renameSync(temp,file('timelapse.mp4'));console.log(file('timelapse.mp4'),count,'frames')
 }finally{if(enc.exitCode===null)enc.kill()}
}
main().catch(e=>{console.error(e);process.exitCode=1})
