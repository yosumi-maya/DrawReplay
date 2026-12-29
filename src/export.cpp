#include "services.h"
#include <opencv2/imgproc.hpp>
namespace dr {
void encode(Work work,const QString& target,const Output& o,Progress progress,std::atomic_bool& stop){
    if(o.seconds<1||o.seconds>600||o.fps<1||o.fps>60)fail("导出时长或帧率超出范围。");
    QString exe=QCoreApplication::applicationDirPath()+"/ffmpeg.exe";
    if(!QFile::exists(exe))fail("请将 ffmpeg.exe 放回程序目录。");
    QSize s=work->source.size();
    if(o.edge>0)s=s.scaled(o.edge,o.edge,Qt::KeepAspectRatio).expandedTo({2,2});
    if(s.width()>8192||s.height()>8192||s.width()*s.height()>12582912)fail("原尺寸过大，请选择 4K 或更小的输出尺寸。");
    bool webm=target.endsWith(".webm",Qt::CaseInsensitive);
    QTemporaryFile tmp(QFileInfo(target).absolutePath()+"/.draw-XXXXXX."+(webm?"webm":"mp4"));
    if(!tmp.open())fail("无法写入导出目录。");
    QString temp=tmp.fileName();tmp.close();
    QStringList args={"-hide_banner","-loglevel","error","-nostdin","-y","-f","rawvideo","-pix_fmt","rgb24","-s",QString("%1x%2").arg(s.width()).arg(s.height()),"-framerate",QString::number(o.fps),"-i","pipe:0"};
    if(!o.music.isEmpty()){
        if(!QFileInfo(o.music).isFile())fail("请重新选择配乐文件。");
        args<<"-stream_loop"<<"-1"<<"-i"<<o.music<<"-map"<<"0:v:0"<<"-map"<<"1:a:0"<<"-c:a"<<(webm?"libopus":"aac")<<"-af"<<QString("afade=t=out:st=%1:d=1").arg(o.seconds-1)<<"-b:a"<<"192k";
    }
    args<<"-t"<<QString::number(o.seconds)<<"-vf"<<"pad=ceil(iw/2)*2:ceil(ih/2)*2:color=white,scale=out_color_matrix=bt709,format=yuv420p"<<"-colorspace"<<"bt709"<<"-color_trc"<<"bt709"<<"-color_primaries"<<"bt709";
    if(webm)args<<"-c:v"<<"libvpx-vp9"<<"-b:v"<<"0"<<"-crf"<<"20"<<"-row-mt"<<"1"<<"-deadline"<<"realtime"<<"-cpu-used"<<"5";
    else args<<"-c:v"<<"libx264"<<"-crf"<<"14"<<"-preset"<<"veryfast"<<"-movflags"<<"+faststart";
    args<<temp;
    Renderer draw(work,s);QProcess proc;
    proc.start(exe,args,QIODevice::ReadWrite);
    if(!proc.waitForStarted(10000))fail(proc.errorString());
    auto check=[&](){
        if(stop){proc.kill();proc.waitForFinished();fail("已取消");}
        if(proc.state()==QProcess::NotRunning)fail("编码器提前退出。"+QString::fromUtf8(proc.readAllStandardError()).right(600));
    };
    int count=o.fps*o.seconds,prev=-1;
    for(int i=0;i<count;i++){
        check();
        auto frame=draw.frame(double(i)/std::max(1,count-1),o.style);
        if(i==count-1 && cv::norm(frame,draw.layers[5],cv::NORM_INF)!=0)fail("末帧校验失败");
        qint64 bytes=frame.total()*3;
        if(proc.write((char*)frame.data,bytes)!=bytes)fail("编码器写入失败");
        while(proc.bytesToWrite()>bytes*2){proc.waitForBytesWritten(250);check();}
        int pos=i*99/count;
        if(pos!=prev){prev=pos;progress(pos,QString("导出视频   %1 / %2 帧").arg(i+1).arg(count));}
    }
    proc.closeWriteChannel();
    while(proc.state()!=QProcess::NotRunning&&!proc.waitForFinished(300))if(stop){proc.kill();proc.waitForFinished();fail("已取消");}
    if(proc.exitCode()!=0||proc.exitStatus()!=QProcess::NormalExit||!QFileInfo(temp).size())fail("视频导出失败。"+QString::fromUtf8(proc.readAllStandardError()).right(600));
    QSaveFile dest(target);QFile file(temp);
    if(!dest.open(QIODevice::WriteOnly)||!file.open(QIODevice::ReadOnly))fail("无法保存视频。");
    while(!file.atEnd()){
        auto chunk=file.read(1024*1024);
        if(stop||chunk.isEmpty()||dest.write(chunk)!=chunk.size())fail(stop?"已取消":"写入失败，请检查磁盘空间。");
    }
    if(!dest.commit())fail(dest.errorString());
    progress(100,"视频已保存");
}
}
