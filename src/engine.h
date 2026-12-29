#pragma once
#include <QtCore>
#include <QtGui>
#include <opencv2/core.hpp>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include <array>
namespace dr {
using RGB=cv::Mat3b;
using Gray=cv::Mat1b;
using Time=cv::Mat1f;
using Progress=std::function<void(int,QString)>;
using Pixel=cv::Vec3b;
using Point=cv::Point;
using Path=std::vector<Point>;
struct Options {int sensitivity=55, detail=65;};
struct Style {bool cursor=false; QVector<double> spans{16,28,24,17,11,4};};
struct Mark {float t,x,y,r;};
struct Drawing {
    QImage source;
    RGB original,sketch,ink,base,shadow;
    Gray gray,skeleton;
    cv::Mat1i labels;
    Time flow;
    std::array<Time,5> at;
    std::array<std::vector<Mark>,5> marks;
    int lines=0,regions=0,strokes=0;
    QImage diagnostic(int view) const;
};
using Work=std::shared_ptr<Drawing>;
QImage loadImage(QString filename);
QImage opaque(const QImage&);
QImage image(const RGB&);
RGB pixels(const QImage&);
Work analyze(const QImage&,Options,Progress);
void trace(Drawing&,Options,Progress);
void paint(Drawing&,Options,Progress);
struct Renderer {
    Work work;
    QSize size;
    std::array<RGB,6> layers;
    std::array<Time,5> at;
    Renderer(Work,QSize);
    RGB frame(double normalized,const Style&)const;
};
inline double sat(double v){return std::clamp(v,0.,1.);}
inline int byte(double v){return int(std::clamp(v+.5,0.,255.));}
inline double smooth(double t){t=sat(t);return t*t*(3-2*t);}
inline double dist(Point p){return std::hypot(double(p.x),double(p.y));}
inline void fail(QString s){throw std::runtime_error(s.toUtf8().constData());}
inline QStringList steps(){return {"起稿","勾线","铺色","明暗","高光","完成"};}
}
