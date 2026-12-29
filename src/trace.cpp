#include "engine.h"
#include <opencv2/imgproc.hpp>
namespace dr {
namespace {
const Point dirs[]={{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
Gray thin(Gray input){
    Gray a;cv::copyMakeBorder(input,a,1,1,1,1,cv::BORDER_CONSTANT,0);
    // Zhang-Suen thinning, simultaneous removal per half iteration.
    for(int n=0;n<25;n++){
        int changed=0;
        for(int phase=0;phase<2;phase++){
            Path remove;
            for(int y=1;y<a.rows-1;y++)for(int x=1;x<a.cols-1;x++){
                if(!a(y,x))continue;
                auto p=&a(y,x);int w=a.cols;
                bool b[]={bool(p[-w]),bool(p[-w+1]),bool(p[1]),bool(p[w+1]),bool(p[w]),bool(p[w-1]),bool(p[-1]),bool(p[-w-1])};
                int c=0,s=0;
                for(int i=0;i<8;i++){c+=b[i];s+=!b[i]&&b[(i+1)%8];}
                if(c<2||c>6||s!=1)continue;
                if(phase==0?(b[2]&&b[4]&&(b[0]||b[6])):(b[0]&&b[6]&&(b[2]||b[4])))continue;
                remove.emplace_back(x,y);
            }
            for(auto p:remove)a(p)=0;
            changed+=int(remove.size());
        }
        if(!changed)break;
    }
    return a(cv::Rect(1,1,input.cols,input.rows)).clone();
}
struct Stroke { Path line; float len,width; };
std::vector<Stroke> curves(const Drawing& a,const Time& widths,Options opt){
    auto sk=a.skeleton.clone();
    std::vector<Stroke> found;cv::Rect frame(0,0,sk.cols,sk.rows);
    // Favor tangent continuity when a line passes through a junction.
    auto grow=[&](Path& line){
        while(true){
            Point p=line.back();sk(p)=0;
            auto d=p-line[line.size()>7?line.size()-7:0];
            double best=-999;Point next;
            for(auto off:dirs){
                Point t=p+off;
                if(!frame.contains(t)||!sk(t))continue;
                double score=d.dot(off)/(dist(off)*std::max(1.,dist(d)))-.09*dist(off)-.04*std::abs(widths(t)-widths(p));
                if(score>best){next=t;best=score;}
            }
            if(best<-.6)break;
            line.push_back(next);
        }
    };
    for(int k=0;k<2;k++)for(int y=0;y<sk.rows;y++)for(int x=0;x<sk.cols;x++){
        if(!sk(y,x))continue;
        Point p(x,y);
        if(!k){int n=0;for(auto d:dirs)n+=frame.contains(p+d)&&sk(p+d);if(n>1)continue;}
        Path pts{p};grow(pts);std::reverse(pts.begin(),pts.end());grow(pts);
        if(pts.size()<std::max(3,14-opt.detail/8))continue;
        float w=0;for(auto q:pts)w+=widths(q);w/=pts.size();
        found.push_back({std::move(pts),0,w});
        found.back().len=float(cv::arcLength(found.back().line,false));
    }
    // Join nearby broken ends inside the same object. Keep the search local.
    int cols=(sk.cols+11)/12;
    std::vector<std::vector<int>> grid(((sk.rows+11)/12)*cols);
    for(int i=0;i<found.size();i++)for(auto p:{found[i].line.front(),found[i].line.back()})grid[(p.y/12)*cols+p.x/12].push_back(i);
    for(int i=0;i<found.size();i++){
        auto &s=found[i];if(s.line.empty())continue;
        for(int end=0;end<2;end++){
            std::reverse(s.line.begin(),s.line.end());
            for(int join=0;join<10;join++){
                auto& l=s.line;Point p=l.back(),d=p-l[l.size()-std::min<size_t>(l.size(),7)];
                int winner=-1;double best=1.02;bool flip=false;
                for(int yy=std::max(0,p.y/12-1);yy<=std::min((sk.rows-1)/12,p.y/12+1);yy++)
                for(int xx=std::max(0,p.x/12-1);xx<=std::min(cols-1,p.x/12+1);xx++)
                for(auto j:grid[yy*cols+xx]){
                    auto& r=found[j].line;if(i==j||r.empty())continue;
                    for(int rev=0;rev<2;rev++){
                        int k=std::min<int>(int(r.size())-1,6);
                        Point b=rev?r.back():r.front(),v=(rev?r[r.size()-1-k]:r[k])-b;
                        double gap=dist(b-p);if(gap>6.5||gap<.5)continue;
                        double score=(d.dot(v)/std::max(1.,dist(d)*dist(v)))+.67*d.dot(b-p)/(gap*std::max(1.,dist(d)))-gap*.052;
                        if(score>best){best=score;flip=rev;winner=j;}
                    }
                }
                if(winner<0)break;
                auto& q=found[winner];if(flip)std::reverse(q.line.begin(),q.line.end());
                s.len+=q.len+float(dist(p-q.line.front()));l.insert(l.end(),q.line.begin(),q.line.end());q.line.clear();
            }
        }
    }
    found.erase(std::remove_if(found.begin(),found.end(),[](auto& s){return s.line.empty();}),found.end());
    std::stable_sort(found.begin(),found.end(),[](auto &l,auto &r){return l.len>r.len;});
    if(found.size()>6500)found.resize(6500);
    // Visit long structural lines, then their nearby secondary strokes.
    int scale=std::max(sk.cols,sk.rows);
    auto rank=[&](const Stroke& s){return (s.len>scale*.12?0:s.len>scale*.044?1:s.len>scale*.012?2:3);};
    std::stable_sort(found.begin(),found.end(),[&](auto& s,auto& q){return rank(s)<rank(q);});
    Point last(sk.cols/2,sk.rows/3);
    for(int i=0;i<found.size();i++){
        double minCost=1e15;int win=i;bool reverse=false;
        for(int j=i;j<found.size()&&j<i+350&&rank(found[i])==rank(found[j]);j++){
            auto &s=found[j];double left=dist(last-s.line.front()),right=dist(last-s.line.back());
            double cost=std::min(left,right)-std::min(scale*.13,s.len*.15);
            if(cost<minCost){minCost=cost;win=j;reverse=right<left;}
        }
        std::swap(found[i],found[win]);
        auto& l=found[i].line;if(reverse)std::reverse(l.begin(),l.end());
        last=l.back();
    }
    return found;
}
void penPass(Drawing& a,const std::vector<Stroke>& paths,const Time& width,int stage,int detail){
    bool pencil=stage==0;
    RGB& canvas=pencil?a.sketch:a.ink;canvas=RGB(a.gray.size(),Pixel(255,255,255));
    auto &at=a.at[stage];at.setTo(-1.f);auto &marks=a.marks[stage];
    double scale=std::max(canvas.rows,canvas.cols)/1300.;
    float clock=0;
    int idx=0;
    for(auto& s:paths){
        idx++;
        if(pencil&&idx>12&&s.len<scale*(116-.52*detail))continue;
        Path path;
        cv::approxPolyDP(s.line,path,pencil?std::max(1.5,scale*4.):.87-.004*detail,false);
        if(path.size()<2)continue;
        double dur=(7+std::pow(s.len,.9));
        for(int pass=0;pass<(pencil&&s.len>95*scale?2:1);pass++){
            double all=cv::arcLength(path,false),cd=0;
            for(int j=1;j<path.size();j++){
                auto d=path[j]-path[j-1];double len=dist(d);int n=std::max(1,int(std::ceil(len*1.35)));
                for(int k=0;k<n;k++){
                    double h=double(k)/n,u=(cd+h*len)/std::max(1.,all);
                    double x=path[j-1].x+h*d.x,y=path[j-1].y+h*d.y;
                    int px=cvRound(x),py=cvRound(y);
                    double pressure=.38+.62*sqrt(sat(std::min(u,1-u)*std::max(7.,all/14)));
                    double radius=std::clamp(.26+.49*width(py,px),.62,3.25)*pressure;
                    if(pencil){
                        double t=idx*7.5+pass*22+u*all*.023;
                        x+=scale*(2.75*cos(t)+.44*sin(t*11));y+=scale*(2.55*sin(1.33*t)+.32*cos(t*13));
                        radius=std::max(.74,scale*1.15)*pressure;
                    }
                    float tm=float(clock+dur*u);
                    if(marks.empty()||tm-marks.back().t>2)marks.push_back({tm,float(x),float(y),5});
                    int b=int(radius+1.7);
                    for(int yy=std::max(0,py-b-4*int(pencil));yy<=std::min(canvas.rows-1,py+b+4*int(pencil));yy++)
                    for(int xx=std::max(0,px-b-4*int(pencil));xx<=std::min(canvas.cols-1,px+b+4*int(pencil));xx++){
                        double dx=xx-x,dy=yy-y,rr=dx*dx+dy*dy;
                        if(rr>(radius+.68)*(radius+.68))continue;
                        double op=sat(radius+.63-sqrt(rr));
                        double strength=pencil?(pass?.42:.83)*(.75+.25*((xx*41^yy*97)%37)/36.):.57+.43*sat((210-a.gray(py,px))/170.);
                        Pixel col=pencil?Pixel(58,105,154):Pixel(42,33,47);
                        auto& dest=canvas(yy,xx);
                        for(int c=0;c<3;c++)dest[c]=std::min<int>(dest[c],byte(255-(255-col[c])*strength*op));
                        if(at(yy,xx)<0)at(yy,xx)=tm;
                    }
                }
                cd+=len;
            }
            clock+=float(dur+6);
        }
    }
    if(clock>0){
        // Only ink actually laid onto the paper receives a scheduled arrival.
        for(int y=0;y<canvas.rows;y++)for(int x=0;x<canvas.cols;x++){
            at(y,x)=canvas(y,x)[0]<255?at(y,x)/clock:2.f;
        }
        for(auto& m:marks)m.t/=clock;
    }
}
}
void trace(Drawing& a,Options opts,Progress progress){
    progress(7,"分离明暗边缘与轮廓线");
    Gray gray,edges,ink;
    cv::bilateralFilter(a.gray,gray,5,23,3);
    int th=std::max(7,39-opts.sensitivity*3/10);
    cv::Canny(gray,edges,th*1.6,th*4,3,true);
    ink=Gray::zeros(gray.size());
    for(int y=1;y<gray.rows-1;y++)for(int x=1;x<gray.cols-1;x++){
        int score=0;
        for(int i=0;i<4;i++)for(int r:{2,4,7}){
            Point delta=dirs[i]*r;
            if(x<r||y<r||x>=gray.cols-r||y>=gray.rows-r)continue;
            int l=gray(Point(x,y)-delta),h=gray(Point(x,y)+delta);
            score=std::max(score,std::min(l,h)-gray(y,x)-r*2);
        }
        if(score>th)ink(y,x)=255;
    }
    Gray near;cv::dilate(ink,near,cv::getStructuringElement(cv::MORPH_ELLIPSE,{7,7}));
    edges.setTo(0,near);cv::bitwise_or(edges,ink,ink);
    Time width;cv::distanceTransform(ink,width,cv::DIST_L2,3);
    progress(15,"细化笔迹，连接断点");
    a.skeleton=thin(ink);
    auto paths=curves(a,width,opts);
    a.lines=int(paths.size());
    progress(25,"规划起稿和勾线顺序");
    for(int i=0;i<2;i++)penPass(a,paths,width,i,opts.detail);
}
}
