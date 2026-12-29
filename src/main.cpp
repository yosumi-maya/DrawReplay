#include "services.h"
#include <QApplication>
#include <opencv2/imgproc.hpp>
using namespace dr;
int main(int argc,char**argv){
    QApplication app(argc,argv);app.setApplicationName("DrawReplay");app.setOrganizationName("DrawReplay");
    cv::setNumThreads(std::min(8,QThread::idealThreadCount()));
    auto args=app.arguments();
    if(args.contains("--check")){
        QDir().mkpath("qa");
        QFile result("qa/result.txt");result.open(QIODevice::WriteOnly);QTextStream log(&result);
        try{
            QElapsedTimer timer;timer.start();
            auto im=loadImage(args.at(args.indexOf("--check")+1));
            auto cb=[&](int n,QString s){log<<timer.elapsed()<<" "<<n<<" "<<s<<Qt::endl;};
            std::atomic_bool stop=false;
            auto a=analyze(im,{},cb);Renderer r(a,im.size());
            log<<a->lines<<" paths "<<a->regions<<" patches "<<a->strokes<<" strokes"<<Qt::endl;
            for(int i=2;i<=10;i++)a->diagnostic(i).scaled(640,640,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(QString("qa/l%1.png").arg(i));
            for(int i=0;i<=20;i++){
                RGB v=r.frame(i/20.,{});
                if(i==0&&cv::norm(v,RGB(v.size(),Pixel(255,255,255)),cv::NORM_INF))fail("nonempty first frame");
                if(i==20&&cv::norm(r.frame(.95999,{}),pixels(im),cv::NORM_INF))fail("last brush mismatch");
                image(v).scaled(360,360,Qt::KeepAspectRatio,Qt::SmoothTransformation).save(QString("qa/t%1.png").arg(i,2,10,QChar('0')));
            }
            if(args.contains("--video")){
                Output o;o.seconds=12;o.fps=24;
                if(args.contains("--full")){o.seconds=60;o.fps=30;}
                encode(a,args.at(args.indexOf("--video")+1),o,cb,stop);
            }
            log<<"PASS"<<Qt::endl;return 0;
        }catch(std::exception& e){log<<"ERROR "<<e.what()<<Qt::endl;return 1;}
    }
    extern int startWindow(QApplication&,QStringList);
    return startWindow(app,args);
}
