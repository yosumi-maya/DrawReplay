#include "engine.h"
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <numeric>
namespace dr {
QImage opaque(const QImage& input){
    if(input.isNull()||input.width()>16384||input.height()>16384||qint64(input.width())*input.height()>40000000)
        fail("图片无法读取或超过 4000 万像素 / 边长 16384 的上限。");
    if(!input.hasAlphaChannel())return input.convertToFormat(QImage::Format_RGB888);
    QImage out(input.size(),QImage::Format_RGB888);out.fill(Qt::white);
    QPainter p(&out);p.drawImage(0,0,input);p.end();
    return out;
}
QImage loadImage(QString filename){
    QImageReader r(filename);r.setAutoTransform(true);
    auto s=r.size();
    if(qint64(s.width())*s.height()>40000000)fail("图片超过 4000 万像素，请缩小后重试。");
    QImage im=r.read();
    if(im.isNull() && QFileInfo(filename).suffix().toLower()=="webp"){
        QFile f(filename);if(!f.open(QIODevice::ReadOnly)||f.size()>100000000)fail("无法打开 WebP 文件");
        auto raw=f.readAll();
        cv::Mat a=cv::imdecode(cv::Mat(1,raw.size(),CV_8U,raw.data()),cv::IMREAD_UNCHANGED);
        if(!a.empty()&&a.type()==CV_8UC4) im=QImage(a.data,a.cols,a.rows,a.step,QImage::Format_ARGB32).copy();
        if(!a.empty()&&a.type()==CV_8UC3) im=QImage(a.data,a.cols,a.rows,a.step,QImage::Format_BGR888).copy();
    }
    return opaque(im);
}
RGB pixels(const QImage& a){
    QImage b=a.convertToFormat(QImage::Format_RGB888);
    return RGB(b.height(),b.width(),(Pixel*)b.bits(),b.bytesPerLine()).clone();
}
QImage image(const RGB& a){return QImage(a.data,a.cols,a.rows,a.step,QImage::Format_RGB888).copy();}
Work analyze(const QImage& input,Options opts,Progress progress){
    auto a=std::make_shared<Drawing>();a->source=opaque(input);
    auto size=input.size().scaled(1560,1560,Qt::KeepAspectRatio);
    if(input.width()<=1560&&input.height()<=1560)size=input.size();
    size=size.expandedTo(QSize(8,8));
    progress(3,"准备画布");
    a->original=pixels(a->source.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    cv::cvtColor(a->original,a->gray,cv::COLOR_RGB2GRAY);
    for(auto& t:a->at)t=Time(a->gray.size(),2.f);
    trace(*a,opts,progress);
    paint(*a,opts,progress);
    progress(99,"生成回放");
    return a;
}
QImage Drawing::diagnostic(int key)const{
    if(key==1)return source;
    if(key==2)return image(sketch);
    if(key==3)return image(ink);
    if(key==4)return image(base);
    if(key==5)return image(shadow);
    if(key==6)return QImage(gray.data,gray.cols,gray.rows,gray.step,QImage::Format_Grayscale8).copy();
    RGB out(gray.size(),Pixel(252,251,250));
    for(int y=0;y<gray.rows;y++)for(int x=0;x<gray.cols;x++){
        if(key==7){if(skeleton(y,x))out(y,x)=Pixel(31,38,70);}
        if(key==8){
            unsigned h=unsigned(labels(y,x)+1)*2654435761u;
            out(y,x)=Pixel(75+(h&127),72+((h>>8)&127),85+((h>>16)&127));
        }
        if(key==9){int a=byte(at[2](y,x)*178);out(y,x)=Pixel(a,170,215);}
        if(key==10){out(y,x)=Pixel(byte(170+gray(y,x)*.32),byte(174+gray(y,x)*.31),byte(183+gray(y,x)*.28));}
    }
    if(key==9)cv::cvtColor(out,out,cv::COLOR_HSV2RGB);
    if(key==10){
        int gap=std::max(10,std::max(out.rows,out.cols)/44);
        for(int y=gap/2;y<out.rows;y+=gap)for(int x=gap/2;x<out.cols;x+=gap){
            float b=flow(y,x);Point d(cvRound(cos(b)*gap*.42),cvRound(sin(b)*gap*.42));
            cv::arrowedLine(out,Point(x,y)-d,Point(x,y)+d,{66,82,155},1,cv::LINE_AA,0,.26);
        }
    }
    return image(out);
}
Renderer::Renderer(Work a,QSize s):work(a),size(s){
    cv::Size z(s.width(),s.height());
    const RGB src[]={a->sketch,a->ink,a->base,a->shadow};
    for(int i=0;i<4;i++){
        if(z==src[i].size()) layers[i+1]=src[i];
        else cv::resize(src[i],layers[i+1],z,0,0,z.width<src[i].cols?cv::INTER_AREA:cv::INTER_CUBIC);
    }
    if(z==a->original.size()&&s!=a->source.size()) layers[5]=a->original;
    else layers[5]=pixels(a->source.scaled(s,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    for(int i=0;i<5;i++){
        if(a->at[i].size()==z)at[i]=a->at[i];else cv::resize(a->at[i],at[i],z,0,0,cv::INTER_NEAREST);
    }
}
// Every pixel has an arrival time for each pass. Seeking renders the same frame as sequential playback.
RGB Renderer::frame(double t,const Style& style)const{
    auto &sp=style.spans;
    double u=sat(t)*std::accumulate(sp.begin(),sp.end(),0.0);
    int step=0;while(step<5&&u>=sp[step]){u-=sp[step];++step;}
    if(step==5)return layers[5];
    const double phase=u/sp[step],v=(phase-(step==0?.04:0.))/(step<2?.89:.962);
    const double pencil=step==0?1-.7*smooth((phase-.91)/.09):.3*(1-smooth((phase-.9)/.1));
    const double softness=step==3?.008:step==4?.011:step==2?.004:.0012;
    RGB out(size.height(),size.width());
    cv::parallel_for_(cv::Range(0,out.rows),[&](const cv::Range& rows){
        for(int y=rows.start;y<rows.end;y++){
            Pixel* op=out[y];const Pixel* from=step?layers[step][y]:nullptr;const Pixel* to=layers[step+1][y];
            const float *times=at[step][y];
            for(int x=0;x<out.cols;x++){
                double amount=(v-times[x])/softness;
                if(step>=2){
                    if(amount>=1){op[x]=to[x];continue;}
                    if(amount<=0){op[x]=from[x];continue;}
                }
                double k=smooth(amount);
                if(step==0)k*=pencil;
                for(int c=0;c<3;c++){
                    double start=step==0?255:step==1?255-(255-from[x][c])*pencil:from[x][c];
                    op[x][c]=byte(start+(to[x][c]-start)*k);
                }
            }
        }
    });
    if(style.cursor&&v>0&&v<1){
        auto& m=work->marks[step];
        auto it=std::lower_bound(m.begin(),m.end(),v,[](auto& a,double b){return a.t<b;});
        if(it!=m.end()){
            const double k=double(out.cols)/work->gray.cols;
            int radius=std::max(3,cvRound(k*std::min(21.f,it->r)));
            Point pt(cvRound(k*it->x),cvRound(it->y*out.rows/work->gray.rows));
            cv::circle(out,pt,radius,{55,54,58},2,cv::LINE_AA);
            cv::circle(out,pt,radius-1,{255,255,255},1,cv::LINE_AA);
        }
    }
    return out;
}
}
