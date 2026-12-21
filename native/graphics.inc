class Canvas:public QWidget{
    QRect area()const{QSize s=img.size().scaled(size(),Qt::KeepAspectRatio);return QRect((width()-s.width())/2,(height()-s.height())/2,s.width(),s.height());}
public:
    QImage img;
    function<void(QPoint)> click;
    Canvas(){setMinimumSize(245,240);}
    void set(QImage x){img=x;update();}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.fillRect(rect(),QColor("#e3eff1"));
        if(!img.isNull()){p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(area(),img);}
    }
    bool nativeEvent(const QByteArray&,void* raw,qintptr* result)override{
        MSG* m=static_cast<MSG*>(raw);
        if(click&&m->message==WM_LBUTTONDOWN&&!img.isNull()){
            auto r=area();QPoint p=QPoint(GET_X_LPARAM(m->lParam),GET_Y_LPARAM(m->lParam))/devicePixelRatioF();
            if(r.contains(p))click({(p.x()-r.x())*img.width()/r.width(),(p.y()-r.y())*img.height()/r.height()});
            *result=0;return true;
        }return false;
    }
};
class Plot:public QWidget{
public:
    vector<double> values;
    QString title;
    Plot(){setMinimumHeight(180);}
    void draw(QString name,vector<double> v){title=name;values=std::move(v);update();}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.fillRect(rect(),Qt::white);if(values.empty())return;
        p.setRenderHint(QPainter::Antialiasing);p.drawText(18,23,title);
        auto bounds=minmax_element(values.begin(),values.end());double low=*bounds.first,span=max(1e-6,*bounds.second-low);
        int h=height()-65;
        for(int i=0;i<=4;++i){int y=40+i*h/4;p.setPen(QColor("#d9e7ef"));p.drawLine(75,y,width()-20,y);p.setPen(Qt::darkGray);p.drawText(6,y+5,QString::number(low+span*(4-i)/4,'g',4));}
        QPolygonF line;int n=int(values.size());
        for(int i=0;i<n;i++)line<<QPointF(75.+i*(width()-100.)/max(1,n-1),40+h*(1-(values[i]-low)/span));
        p.setPen(QPen(QColor("#007d78"),2));p.drawPolyline(line);
        if(n<70)for(int i=0;i<n;i++){p.drawEllipse(line[i],3,3);if(n<24)p.drawText(int(line[i].x()),height()-5,QString::number(i+1));}
    }
};
void simulate(QWidget* parent,QImage original,cv::Mat mask){
    require(original.width()==mask.cols&&original.height()==mask.rows,"路网尺寸不一致");
    QDialog d(parent);d.resize(1050,780);d.setWindowTitle("道路阻断模拟");
    auto layout=new QVBoxLayout(&d);auto tools=new QHBoxLayout;layout->addLayout(tools);
    auto choice=new QComboBox;choice->addItems({"标记阻断区","起点","终点"});tools->addWidget(choice);
    auto radius=new QSpinBox;radius->setRange(1,200);radius->setValue(10);radius->setSuffix(" px");tools->addWidget(radius);
    auto undo=new QPushButton("撤销阻断");tools->addWidget(undo);
    auto info=new QLabel;layout->addWidget(info);
    auto c=new Canvas;layout->addWidget(c,1);c->setAttribute(Qt::WA_NativeWindow);
    auto net=analysis::RoadGraph(mask).inspect();require(net.start>=0&&net.end>=0,"未找到有效道路");
    int a=net.start,b=net.end,w=mask.cols;
    vector<pair<QPoint,int>> blocks;
    auto redraw=[&]{
        try{
            cv::Mat grid=mask.clone();auto image=original.copy();
            for(int y=0;y<mask.rows;y++){
                auto row=reinterpret_cast<QRgb*>(image.scanLine(y));
                for(int x=0;x<w;x++)if(mask.at<uchar>(y,x))row[x]=qRgb(56,158,213);
            }
            for(auto [p,r]:blocks)cv::circle(grid,{p.x(),p.y()},r,cv::Scalar(0),-1);
            
            auto route=analysis::RoadGraph(grid).search(a,b,true);
            {
                Gdiplus::Bitmap bitmap(w,image.height(),image.bytesPerLine(),PixelFormat32bppRGB,image.bits());
                Gdiplus::Graphics g(&bitmap);Gdiplus::SolidBrush red(Gdiplus::Color(175,235,58,40)),blue(Gdiplus::Color(255,12,108,240));
                for(auto [p,r]:blocks)g.FillEllipse(&red,p.x()-r,p.y()-r,2*r,2*r);
                Gdiplus::Pen pen(Gdiplus::Color(255,34,230,97),float(max(3,w/400)));
                int prev=a;for(int v:route.path){g.DrawLine(&pen,prev%w,prev/w,v%w,v/w);prev=v;}
                for(int v:{a,b})g.FillEllipse(&blue,v%w-6,v/w-6,12,12);
            }
            c->set(image);info->setText(route.cost<0?"不可达":QString("A* 路径 %1 px · %2 处阻断").arg(route.cost,0,'f',1).arg(blocks.size()));
        }catch(const exception& e){info->setText(q(e.what()));}
    };
    c->click=[&](QPoint p){
        if(!choice->currentIndex())blocks.emplace_back(p,radius->value());
        else{
            int dist=901,id=-1;
            for(int y=max(0,p.y()-30);y<min(mask.rows,p.y()+31);y++)for(int x=max(0,p.x()-30);x<min(w,p.x()+31);x++){
                int t=(y-p.y())*(y-p.y())+(x-p.x())*(x-p.x());
                if(t<dist&&mask.at<uchar>(y,x)){dist=t;id=y*w+x;}
            }
            if(id<0){info->setText("请在道路附近点选");return;}
            (choice->currentIndex()==1?a:b)=id;
        }redraw();
    };
    QObject::connect(undo,&QPushButton::clicked,&d,[&]{if(!blocks.empty())blocks.pop_back();redraw();});
    redraw();d.exec();c->click={};
}