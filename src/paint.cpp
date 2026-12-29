#include "engine.h"
#include <opencv2/imgproc.hpp>
#include <numeric>
namespace dr {
namespace {
struct Patch {
    Path pts;
    cv::Vec3d mean{};
    int x=0,y=0,z=0;
    double axis=0,weight=1;
    bool background=false;
};
struct Edge{int x,y;};
std::vector<Patch> segment(Drawing& d,Options o){
    auto& im=d.original;
    int w=im.cols,h=im.rows,n=w*h;
    RGB lab,smooth;
    cv::bilateralFilter(im,smooth,5,22,4);
    cv::cvtColor(smooth,lab,cv::COLOR_RGB2Lab);
    std::vector<int> root(n),num(n,1);std::iota(root.begin(),root.end(),0);
    std::vector<float> limit(n,300);
    std::vector<cv::Vec3f> means(n);
    for(int i=0;i<n;i++)means[i]=cv::Vec3f(smooth[0][i]);
    auto find=[&](int a){while(root[a]!=a){root[a]=root[root[a]];a=root[a];}return a;};
    std::array<std::vector<Edge>,128> graph;
    auto add=[&](int i,int j){
        auto a=lab[0][i],b=lab[0][j];
        int diff=abs(a[0]-b[0])+abs(a[1]-b[1])+abs(a[2]-b[2]);
        graph[std::min(127,diff)].push_back({i,j});
    };
    for(int y=0,i=0;y<h;y++)for(int x=0;x<w;x++,i++){
        if(x)add(i,i-1);if(y)add(i,i-w);
    }
    int minSize=std::max(8,int((120-o.detail)*.000001*n));
    for(int pass=0;pass<2;pass++)for(int k=0;k<128;k++)for(auto e:graph[k]){
        int a=find(e.x),b=find(e.y);
        if(a==b)continue;
        if(pass?std::min(num[a],num[b])>=minSize:(k>limit[a]||k>limit[b]||k>=38))continue;
        if(!pass){
            auto delta=means[a]-means[b];
            if(delta.dot(delta)>1050)continue;
        }
        if(num[a]<num[b])std::swap(a,b);
        means[a]+=(means[b]-means[a])*(float(num[b])/(num[a]+num[b]));
        root[b]=a;num[a]+=num[b];limit[a]=float(k+2+(410-3*o.detail)/num[a]);
    }
    std::vector<Patch> patches;std::vector<int> id(n,-1);
    d.labels.create(h,w);
    for(int y=0,i=0;y<h;y++)for(int x=0;x<w;x++,i++){
        int& l=id[find(i)];
        if(l==-1){l=int(patches.size());patches.emplace_back();}
        auto& t=patches[l];t.pts.emplace_back(x,y);
        t.mean+=cv::Vec3d(im(y,x));d.labels(y,x)=l;
    }
    for(auto& a:patches){
        double sx=0,sy=0,xx=0,yy=0,xy=0;int border=0;
        for(auto p:a.pts){
            sx+=p.x;sy+=p.y;xx+=p.x*p.x;yy+=p.y*p.y;xy+=p.x*p.y;
            if(!p.x||!p.y||p.x==w-1||p.y==h-1)border++;
        }
        double count=double(a.pts.size());
        a.mean*=1/count;
        a.x=int(sx/count);a.y=int(sy/count);
        a.axis=atan2(2*(xy-sx*sy/count),xx-yy-(sx*sx-sy*sy)/count)*.5;
        a.background=border>(w+h)*.055&&count>n*.028;
    }
    return patches;
}
void layers(Drawing& d,std::vector<Patch>& patches){
    auto& im=d.original;
    Time gx,gy,a,b;
    cv::Sobel(d.gray,gx,CV_32F,1,0);cv::Sobel(d.gray,gy,CV_32F,0,1);
    a=gx.mul(gx)-gy.mul(gy);b=2*gx.mul(gy);
    cv::GaussianBlur(a,a,{},5);cv::GaussianBlur(b,b,{},5);
    d.flow.create(im.size());d.base.create(im.size());d.shadow.create(im.size());
    RGB blurred;cv::GaussianBlur(im,blurred,{},2.6);
    for(auto& t:patches){
        for(auto p:t.pts){
            double strength=sat(std::hypot(a(p),b(p))/9000.)*.8;
            double phi=.5*atan2(-b(p),-a(p));
            if(cos(phi-t.axis)<0)phi+=CV_PI;
            d.flow(p)=float(t.axis+strength*(phi-t.axis-2*CV_PI*round((phi-t.axis)/(2*CV_PI))));
            double lum=d.gray(p),ink=sat((255.-d.ink(p)[0])/200.);
            double shine=sat((lum-185.)/68)*sat((lum-(blurred(p)[0]+blurred(p)[1]+blurred(p)[2])/3.+10)/32);
            double shadow=sat((155-lum)/133.);
            for(int c=0;c<3;c++){
                double source=im(p)[c],local=t.mean[c];
                double base=local*.90+source*.1;
                base+=(255-base)*(.035+.27*shadow);
                base=base*(1-.82*ink)+(.82*ink)*std::min(64.,source*.52+25);
                d.base(p)[c]=byte(base);
                double shade=.74*source+.16*blurred(p)[c]+.10*base;
                d.shadow(p)[c]=byte(shade+(base-shade)*shine*.85-12*shine);
            }
        }
    }
}
// A brush follows the local texture across its connected pigment island.
// Unpainted seeds start successive strokes. Clipping keeps neighboring islands independent.
void schedule(Drawing& d,std::vector<Patch>& patches,int step){
    auto& at=d.at[step];at.setTo(-1.f);
    auto& marks=d.marks[step];
    int w=at.cols,h=at.rows;
    const RGB &from=step==2?d.ink:(step==3?d.base:d.shadow);
    const RGB &to=step==2?d.base:(step==3?d.shadow:d.original);
    double sc=std::max(w,h)/1250.;
    std::vector<int> order(patches.size());std::iota(order.begin(),order.end(),0);
    auto key=[&](int i){
        auto& t=patches[i];
        int bin=t.pts.size()>w*h*.002?0:t.pts.size()>w*h*.0002?1:2;
        if(step==4)bin=std::min(4,int((t.mean[0]+t.mean[1]+t.mean[2])/170));
        return std::make_tuple(t.z,t.background,bin,t.y*6/h,t.x*8/w,t.y,t.x);
    };
    std::stable_sort(order.begin(),order.end(),[&](int i,int j){return key(i)<key(j);});
    double clock=0;
    for(int index:order){
        auto& t=patches[index];
        int r=std::max(2,cvRound(std::min((step==2?46.:step==3?33.:22.)*sc,sqrt(t.pts.size())*.16)));
        const double ca=cos(t.axis),sa=sin(t.axis);
        auto proj=[&](Point p){
            int stripe=int(floor((-p.x*sa+p.y*ca)/(r*1.45)));
            return stripe*10000.+(p.x*ca+p.y*sa)*(stripe%2?-1:1);
        };
        if(step==2)std::sort(t.pts.begin(),t.pts.end(),[&](Point l,Point q){return proj(l)<proj(q);});
        if(step==3)std::reverse(t.pts.begin(),t.pts.end());
        int sweep=0;
        for(auto seed:t.pts){
            if(at(seed)>=0)continue;
            double x=seed.x,y=seed.y,dx=0,dy=0;
            double phase=((++sweep+index)*731%101)*.061;
            for(int k=0;k<96;k++){
                Point head(cvRound(x),cvRound(y));
                if(head.x<0||head.y<0||head.x>=w||head.y>=h||d.labels(head)!=index)break;
                double angle=d.flow(head),ux=cos(angle),uy=sin(angle);
                if(k==0){
                    auto available=[&](int sign){
                        Point q=head+Point(cvRound(sign*ux*r*1.3),cvRound(sign*uy*r*1.3));
                        return q.x>=0&&q.y>=0&&q.x<w&&q.y<h&&d.labels(q)==index&&at(q)<0;
                    };
                    if(!available(1)&&available(-1)){ux=-ux;uy=-uy;}
                }else{
                    if(dx*ux+dy*uy<0){ux=-ux;uy=-uy;}
                    ux=dx*.57+ux*.43;uy=dy*.57+uy*.43;
                }
                dx=ux;dy=uy;
                double rad=r*(.88+.1*sin(.43*k+phase))*std::min(1.,.66+.13*k);
                double sum=0;int changed=0;
                for(int j=std::max(0,head.y-r);j<=std::min(h-1,head.y+r);j++){
                    int reach=int(sqrt(std::max(0.,rad*rad-(j-head.y)*(j-head.y))));
                    if(abs(j-head.y)>rad)continue;
                    for(int i=std::max(0,head.x-reach);i<=std::min(w-1,head.x+reach);i++){
                        if(at(j,i)>=0||d.labels(j,i)!=index)continue;
                        auto a=from(j,i),b=to(j,i);
                        double delta=(abs(a[0]-b[0])+abs(a[1]-b[1])+abs(a[2]-b[2]))/3.;
                        sum+=sat(delta/(step==2?36.:step==3?14.:6.));changed++;
                        at(j,i)=float(clock);
                    }
                }
                if(changed==0&&k>3)break;
                if(changed){
                    if(sum>0)marks.push_back({float(clock),float(x),float(y),float(r)});
                    clock+=t.weight*((sum+.015*changed)/std::max(4.,.42*r+2.)+.085);
                    if(!k&&step==2)d.strokes++;
                }
                x+=dx*std::max(1.,r*.55);y+=dy*std::max(1.,r*.55);
            }
        }
    }
    double div=std::max(.001,clock);
    at*=1./div;for(auto& m:marks)m.t/=float(div);
}
}
void paint(Drawing& d,Options opt,Progress progress){
    progress(35,"合并相邻色块");
    auto patches=segment(d,opt);d.regions=int(patches.size());
    progress(56,"计算纹理走向和明暗层次");
    layers(d,patches);
    for(int i=2;i<5;i++){
        progress(65+11*(i-2),"编排"+steps()[i]+"笔触");
        schedule(d,patches,i);
    }
}
}
