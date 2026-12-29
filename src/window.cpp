#include "services.h"
#include <QtWidgets>
#include <QtConcurrent>
using namespace dr;
namespace {
QString clockText(double t){
    int v=int(t*10);
    return QString("%1:%2.%3").arg(v/600,2,10,QChar('0')).arg(v/10%60,2,10,QChar('0')).arg(v%10);
}
class Track:public QWidget{
public:
    double pos=0; Style* style;
    std::function<void(double)> seek;
    Track(Style* s):style(s){setFixedHeight(47);setCursor(Qt::PointingHandCursor);}
    void mousePressEvent(QMouseEvent* e)override{seek(sat((e->position().x()-6)/(width()-12.)));}
    void mouseMoveEvent(QMouseEvent* e)override{mousePressEvent(e);}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        QStringList colors{"#99b8e7","#ada2f4","#e9a9b3","#8fcebc","#f6cf91","#babecd"};
        double all=0;for(auto v:style->spans)all+=v;
        double left=6;
        for(int i=0;i<6;i++){
            double w=(width()-12)*style->spans[i]/all;
            QColor c(colors[i]);p.setPen(Qt::NoPen);p.setBrush(c.darker(270));p.drawRoundedRect(QRectF(left,9,w-3,31),5,5);
            p.setPen(c);p.drawText(QRectF(left,9,w-3,31),Qt::AlignCenter,w>31?steps()[i]:"");left+=w;
        }
        int x=cvRound(6+pos*(width()-12));p.setPen(QPen(Qt::white,2));p.drawLine(x,4,x,45);
        p.setBrush(Qt::white);p.drawPolygon(QPolygon{{x-4,2},{x+4,2},{x,9}});
    }
};
class Canvas:public QWidget{
public:
    QImage frame;double scale=1;QPointF offset,last;
    void reset(){scale=1;offset={};update();}
    void wheelEvent(QWheelEvent* e)override{
        double old=scale;scale=std::clamp(scale*(e->angleDelta().y()>0?1.18:1/1.18),1.,8.);
        auto c=e->position()-QRectF(rect()).center();offset=scale<=1?QPointF():c-(c-offset)*scale/old;update();
    }
    void mousePressEvent(QMouseEvent* e)override{last=e->position();}
    void mouseMoveEvent(QMouseEvent* e)override{if(scale>1)offset+=e->position()-last;last=e->position();update();}
    void mouseDoubleClickEvent(QMouseEvent*)override{reset();}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.fillRect(rect(),QColor("#15171d"));p.setPen(QColor("#2a2c35"));
        for(int x=10;x<width();x+=19)for(int y=9;y<height();y+=19)p.drawPoint(x,y);
        if(frame.isNull()){p.setPen(Qt::white);p.drawText(rect(),Qt::AlignCenter,"将图片拖到这里");return;}
        QSizeF s=frame.size().scaled(size()-QSize(40,36),Qt::KeepAspectRatio)*scale;
        QRectF dest({0,0},s);dest.moveCenter(QRectF(rect()).center()+offset);
        p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(dest,frame);
    }
};
QPushButton* button(QString s,std::function<void()> fn,QString name={}){
    auto b=new QPushButton(s);b->setCursor(Qt::PointingHandCursor);b->setObjectName(name);
    QObject::connect(b,&QPushButton::clicked,b,fn);return b;
}
QLabel* label(QString text,QString role={}){
    auto l=new QLabel(text);l->setObjectName(role);l->setTextFormat(Qt::PlainText);return l;
}
QComboBox* combo(QStringList items){auto b=new QComboBox;b->addItems(items);return b;}
QHBoxLayout* row(){auto l=new QHBoxLayout;l->setSpacing(8);l->setContentsMargins(0,0,0,0);return l;}
class Window:public QWidget{
public:
    Canvas* canvas=new Canvas;
    QListWidget *views=new QListWidget;
    QSlider *sensitivity=new QSlider(Qt::Horizontal),*detail=new QSlider(Qt::Horizontal);
    QComboBox *fps=combo({"24","30","60"}),*edge=combo({"原图尺寸","长边 1280","长边 1920","长边 2560","长边 3840"}),*speed=combo({"0.5×","1×","1.5×","2×","4×"});
    QSpinBox *seconds=new QSpinBox;
    QCheckBox *pen=new QCheckBox("显示笔刷光标");
    QLabel *title=label(""),*stats=label("","dim"),*counter=label("","time"),*tip=label("","dim"),*dims=label("","dim");
    QPushButton *play,*musicBtn,*start,*saveBtn,*exportBtn,*rewindBtn;
    QTimer timer;QElapsedTimer tick;
    QString file,music;
    QImage input;Work work;
    std::unique_ptr<Renderer> preview;
    Style style;Track *track=new Track(&style);
    bool busy=false;
    Window(){
        resize(1230,825);setMinimumSize(930,640);setWindowTitle("DrawReplay   /   绘画回放工作室");setAcceptDrops(true);
        setStyleSheet(R"(
        QWidget {color:#efeff6;background:#202229;font:14px 'Microsoft YaHei UI';}
        QLabel#logo {font:700 22px 'Segoe UI';color:#c5b8ff;}
        QLabel#dim {font-size:12px;color:#acb1c1;}
        QLabel#sect {font-weight:600;font-size:15px;}
        QLabel#time {font: 600 14px 'Consolas';color:#dad9eb;}
        QPushButton,QSpinBox,QLineEdit,QComboBox {border:1px solid #414451;background:#2d303a;border-radius:6px;padding:7px 11px;min-height:17px;}
        QPushButton:hover {background:#3c4050;border-color:#777293;}
        QPushButton#cta {background:#b9adfa;color:#211c36;font-weight:600;border:1px solid #b9adfa;}
        QPushButton#cta:hover{background:#d4caff;}
        QPushButton#sub{background:#38354e;border-color:#645b86;color:#ded6ff;}
        QPushButton:disabled{color:#888794;background:#30303b;border-color:#41414b;}
        QListWidget {outline:none;border:0;background:#202229;}
        QListWidget::item{height:47px;border-radius:6px;padding:0 6px;margin:2px 0;}
        QListWidget::item:selected{background:#3e3959;color:#e7e0ff;}
        QListWidget::item:hover:!selected{background:#30323e;}
        QSlider::groove:horizontal{height:5px;border-radius:2px;background:#424553;}
        QSlider::handle:horizontal{width:14px;margin:-5px 0;border-radius:7px;background:#cec2ff;}
        QSlider::sub-page:horizontal{background:#a394ec;}
        QProgressBar{border:0;background:#393a47;text-align:center;}
        QProgressBar::chunk{background:#7160b9;}
        QToolTip{background:#292b37;color:white;border:1px solid #606070;}
        QScrollArea{border:0;}
        )");
        auto root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
        auto head=row();head->setContentsMargins(20,13,18,13);
        head->addWidget(label("DrawReplay","logo"));head->addSpacing(17);
        head->addWidget(button("＋  导入图片",[this]{auto p=QFileDialog::getOpenFileName(this,"导入",{},"图片或工程 (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.drp)");if(!p.isEmpty())open(p);}));
        head->addWidget(saveBtn=button("保存工程",[this]{save();}));
        head->addStretch();head->addWidget(title);head->addStretch();
        head->addWidget(exportBtn=button("导出视频   ↗",[this]{exportFile();},"cta"));root->addLayout(head);
        auto middle=row();middle->setSpacing(0);root->addLayout(middle,1);
        auto side=new QWidget;side->setFixedWidth(158);auto l=new QVBoxLayout(side);
        l->addWidget(label("  分析视图","sect"));l->addSpacing(6);
        views->addItems({"绘画回放","原始图片","铅笔草稿","墨线","基础色","明暗","灰度","骨架","色块分区","铺色顺序","运笔方向"});
        views->setIconSize({38,38});views->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);l->addWidget(views);
        middle->addWidget(side);
        auto center=new QVBoxLayout;center->setSpacing(0);middle->addLayout(center,1);
        canvas->setToolTip("滚轮缩放，拖动平移，双击复位");center->addWidget(canvas,1);
        auto foot=row();foot->setContentsMargins(12,5,8,5);foot->addWidget(dims);foot->addStretch();
        foot->addWidget(button("适合画布",[this]{canvas->reset();}));center->addLayout(foot);
        auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFixedWidth(252);middle->addWidget(scroll);
        auto panel=new QWidget;scroll->setWidget(panel);auto r=new QVBoxLayout(panel);r->setSpacing(12);r->setContentsMargins(16,12,16,10);
        r->addWidget(label("画面分析","sect"));
        auto slider=[&](QString text,QSlider* s,int value){
            auto h=row();h->addWidget(label(text));h->addStretch();auto v=label(QString::number(value),"time");h->addWidget(v);r->addLayout(h);
            s->setRange(0,100);s->setValue(value);r->addWidget(s);
            connect(s,&QSlider::valueChanged,this,[=](int x){v->setNum(x);tip->setText(work?"重新分析后应用参数":"点击开始分析应用参数");});
        };
        slider("线稿灵敏度",sensitivity,55);slider("笔迹精细度",detail,65);
        r->addWidget(start=button("开始分析",[this]{run();},"cta"));
        stats->setWordWrap(true);r->addWidget(stats);r->addSpacing(8);
        r->addWidget(label("视频输出","sect"));
        seconds->setRange(5,600);seconds->setValue(60);seconds->setSuffix(" 秒");fps->setCurrentIndex(1);
        auto form=new QFormLayout;form->setSpacing(10);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->addRow("时长",seconds);form->addRow("帧率",fps);form->addRow("画面",edge);r->addLayout(form);
        r->addWidget(pen);
        musicBtn=button("＋  添加配乐",[this]{
            if(!music.isEmpty()){music.clear();musicBtn->setText("＋  添加配乐");return;}
            music=QFileDialog::getOpenFileName(this,"选择音频",{},"音频 (*.wav *.mp3 *.m4a *.flac *.ogg)");
            if(!music.isEmpty())musicBtn->setText("移除配乐  "+QFileInfo(music).fileName().left(10));
        });r->addWidget(musicBtn);r->addStretch();
        auto bar=row();bar->setContentsMargins(18,9,18,0);
        bar->addWidget(rewindBtn=button("回到开头",[this]{seek(0);}));
        play=button("▶  播放",[this]{toggle();},"cta");bar->addWidget(play);bar->addWidget(counter);bar->addStretch();
        bar->addWidget(tip);bar->addStretch();speed->setCurrentIndex(1);bar->addWidget(speed);
        bar->addWidget(button("阶段时长",[this]{durations();}));root->addLayout(bar);
        auto lane=row();lane->setContentsMargins(13,0,13,10);lane->addWidget(track);root->addLayout(lane);
        track->seek=[this](double x){seek(x);};
        connect(&timer,&QTimer::timeout,this,[this]{
            double k=speed->currentText().chopped(1).toDouble();
            track->pos=sat(track->pos+tick.restart()*k/1000/seconds->value());if(track->pos>=1)pause();draw();
        });
        refresh();
        connect(views,&QListWidget::currentRowChanged,this,[this](int i){if(i)pause();draw();});
        connect(seconds,&QSpinBox::valueChanged,this,[this]{draw();});
        connect(pen,&QCheckBox::toggled,this,[this](bool b){style.cursor=b;draw();});
        auto space=new QShortcut(QKeySequence(Qt::Key_Space),this);connect(space,&QShortcut::activated,this,[this]{if(!busy)toggle();});
    }
    void pause(){timer.stop();play->setText("▶  播放");}
    void toggle(){
        if(!work)return;
        if(timer.isActive()){pause();return;}
        if(track->pos>=1)track->pos=0;
        views->setCurrentRow(0);tick.start();timer.start(25);play->setText("Ⅱ  暂停");
    }
    void seek(double x){if(!work)return;pause();views->setCurrentRow(0);track->pos=x;draw();}
    void draw(){
        if(!work||!preview)return;
        int v=views->currentRow();
        if(v>0)canvas->frame=work->diagnostic(v);
        else{
            canvas->frame=image(preview->frame(track->pos,style));
        }
        dims->setText(QString("%1 × %2").arg(input.width()).arg(input.height()));
        canvas->update();track->update();counter->setText(clockText(track->pos*seconds->value())+"  /  "+clockText(seconds->value()));
    }
    template<class Fn> bool task(QString text,Fn fn){
        pause();busy=true;
        QProgressDialog dialog(text,"取消",0,100,this);dialog.setWindowTitle("DrawReplay");dialog.setWindowModality(Qt::ApplicationModal);dialog.setMinimumWidth(390);dialog.setAutoClose(false);dialog.setAutoReset(false);
        std::atomic_bool stop=false;QString error;
        connect(&dialog,&QProgressDialog::canceled,this,[&]{stop=true;});
        QFutureWatcher<void> watcher;QEventLoop loop;
        connect(&watcher,&QFutureWatcher<void>::finished,&loop,&QEventLoop::quit);
        auto progress=[&](int n,QString s){
            if(stop)fail("已取消");
            QMetaObject::invokeMethod(&dialog,[&,n,s]{dialog.setLabelText(s);dialog.setValue(n);},Qt::QueuedConnection);
        };
        watcher.setFuture(QtConcurrent::run([&]{try{fn(progress,stop);}catch(std::exception& e){error=QString::fromUtf8(e.what());}}));
        dialog.show();loop.exec();watcher.waitForFinished();dialog.hide();busy=false;
        if(!error.isEmpty()&&!stop)QMessageBox::warning(this,"DrawReplay",error);
        return error.isEmpty()&&!stop;
    }
    void closeEvent(QCloseEvent* e)override{if(busy)e->ignore();else e->accept();}
    void dragEnterEvent(QDragEnterEvent* e)override{if(!busy&&e->mimeData()->hasUrls())e->acceptProposedAction();}
    void dropEvent(QDropEvent* e)override{if(!busy)open(e->mimeData()->urls().first().toLocalFile());}
    void refresh(){
        start->setEnabled(!input.isNull());
        for(auto b:{saveBtn,exportBtn,play,rewindBtn})b->setEnabled(bool(work));
        views->setEnabled(bool(work));track->setEnabled(bool(work));
        start->setText(work?"重新分析":"开始分析");
    }
    void run(){
        if(input.isNull()||busy)return;
        Options opts{sensitivity->value(),detail->value()};Work next;
        if(!task("分析画面",[&](Progress cb,std::atomic_bool& stop){
            next=analyze(input,opts,cb);
        }))return;

        work=next;refresh();
        preview=std::make_unique<Renderer>(work,QSize(work->gray.cols,work->gray.rows));
        for(int i=1;i<views->count();i++)views->item(i)->setIcon(QPixmap::fromImage(work->diagnostic(i).scaled(56,56,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
        views->item(0)->setIcon(views->item(1)->icon());
        stats->setText(QString("%1 条线稿  ·  %2 个色块").arg(work->lines).arg(work->regions));
        tip->setText("本机分析完成");canvas->reset();seek(1);
    }
    void open(QString path){
        if(path.isEmpty())return;pause();
        try{
            QImage img;QJsonObject obj;
            if(path.endsWith(".drp",Qt::CaseInsensitive)){
                QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>250000000)fail("无法打开工程");
                obj=QJsonDocument::fromJson(f.readAll()).object();
                img=opaque(QImage::fromData(QByteArray::fromBase64(obj["png"].toString().toLatin1()),"PNG"));
            }else img=loadImage(path);
            preview.reset();work.reset();canvas->frame=img;canvas->update();stats->clear();
            input=img;file=QFileInfo(path).absoluteFilePath();title->setText(QFileInfo(file).fileName().left(36));music.clear();musicBtn->setText("＋  添加配乐");
            if(!obj.isEmpty()){
                sensitivity->setValue(obj["sensitivity"].toInt(55));detail->setValue(obj["detail"].toInt(65));
                seconds->setValue(obj["seconds"].toInt(60));fps->setCurrentIndex(std::clamp(obj["fps"].toInt(1),0,2));edge->setCurrentIndex(std::clamp(obj["size"].toInt(),0,4));
                pen->setChecked(obj["cursor"].toBool());
                auto arr=obj["spans"].toArray();if(arr.size()==6)for(int i=0;i<6;i++)style.spans[i]=std::clamp(arr[i].toDouble(10),1.,120.);
            }
            for(int i=0;i<views->count();++i)views->item(i)->setIcon(QIcon());
            views->setCurrentRow(1);canvas->reset();track->pos=0;track->update();counter->clear();
            dims->setText(QString("%1 × %2   /   原始图片").arg(img.width()).arg(img.height()));
            stats->setText("等待分析");
            tip->setText("点击「开始分析」生成回放");refresh();
        }catch(std::exception& e){QMessageBox::warning(this,"导入失败",QString::fromUtf8(e.what()));}
    }
    void save(){
        if(!work)return;
        QString p=QFileDialog::getSaveFileName(this,"保存工程",QFileInfo(file).completeBaseName()+".drp","DrawReplay (*.drp)");
        if(p.isEmpty())return;
        QByteArray data;QBuffer buf(&data);buf.open(QIODevice::WriteOnly);input.save(&buf,"PNG");
        QJsonArray spans;for(auto t:style.spans)spans.append(t);
        QJsonObject obj{{"png",QString::fromLatin1(data.toBase64())},{"sensitivity",sensitivity->value()},{"detail",detail->value()},{"seconds",seconds->value()},{"fps",fps->currentIndex()},{"size",edge->currentIndex()},{"cursor",pen->isChecked()},{"spans",spans}};
        QSaveFile f(p);auto raw=QJsonDocument(obj).toJson(QJsonDocument::Compact);
        if(!f.open(QIODevice::WriteOnly)||f.write(raw)!=raw.size()||!f.commit())QMessageBox::warning(this,"保存失败",f.errorString());
        else tip->setText("工程已保存");
    }
    void exportFile(){
        if(!work)return;
        auto path=QFileDialog::getSaveFileName(this,"导出视频",QFileInfo(file).completeBaseName()+"-replay","MP4 (*.mp4);;WebM (*.webm)");
        if(path.isEmpty())return;
        Output o{seconds->value(),fps->currentText().toInt(),QList<int>{0,1280,1920,2560,3840}[edge->currentIndex()],style,music};
        if(task("开始导出",[&](Progress cb,std::atomic_bool& stop){encode(work,path,o,cb,stop);})){
            tip->setText("视频已保存");QMessageBox::information(this,"导出完成",QDir::toNativeSeparators(path));
        }
    }
    void durations(){
        QDialog d(this);d.setWindowTitle("阶段时长 · 按权重分配总时长");auto f=new QFormLayout(&d);QList<QSpinBox*> inputs;
        for(int i=0;i<6;i++){auto s=new QSpinBox;s->setRange(1,120);s->setValue(int(style.spans[i]));inputs.append(s);f->addRow(steps()[i],s);}
        f->addRow(button("应用",[&]{for(int i=0;i<6;i++)style.spans[i]=inputs[i]->value();d.accept();draw();},"cta"));d.exec();
    }
};
}
int startWindow(QApplication& app,QStringList args){
    QTranslator zh; if(zh.load("qtbase_zh_CN",app.applicationDirPath()+"/translations"))app.installTranslator(&zh);
    Window w;w.show();
    QTimer::singleShot(0,&w,[&]{
        auto file=args.size()>1&&!args[1].startsWith("--")?args[1]:app.applicationDirPath()+"/examples/Summer-Breeze.png";
        if(QFile::exists(file))w.open(file);
        if(args.contains("--ui-test")){
            if(w.work||!w.start->isEnabled()||w.play->isEnabled()){app.exit(2);return;}
            w.grab().save("qa/import.png");
            w.start->click();
            if(!w.work||!w.play->isEnabled()){app.exit(3);return;}
            w.seek(.65);w.repaint();w.grab().save("qa/studio.png");app.exit(w.work?0:1);
        }
    });
    return app.exec();
}
