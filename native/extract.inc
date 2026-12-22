struct Job{
    bool building; Id id;int type;
    string key()const{return (building?"B":"S")+to_string(id);}
    string data()const{return blob(building?"SELECT result FROM tasks WHERE id=?":"SELECT result FROM runs WHERE id=?",id);}
    string status()const{return blob(building?"SELECT state FROM tasks WHERE id=?":"SELECT status FROM runs WHERE id=?",id);}
    string detail()const{return blob(building?"SELECT error FROM tasks WHERE id=?":"SELECT detail FROM runs WHERE id=?",id);}
};
vector<Job> submitCase(int i,Id image,Id other=0){
    if(i>0&&i<4){
        Json ids={image};if(i==3)ids.push_back(other);
        return {{false,enqueue(str(kinds[i]),ids),i}};
    }
    Json input={{"image",image}};
    if(i==4)input["name"]="城乡三项提取 · "+to_string(image);
    auto id=call("/api/native/submit",input).at("id").get<Id>();
    if(i==0)return {{true,id,0}};
    auto jobs=Json::parse(blob("SELECT jobs FROM projects WHERE id=?",id));
    vector<Job> result;
    for(int k=0;k<3;k++)result.push_back({k==0,jobs.at(str(kinds[k])).get<Id>(),k});
    return result;
}
cv::Mat decode(const string& raw,int mode=cv::IMREAD_COLOR){
    auto m=cv::imdecode(vector<uchar>(raw.begin(),raw.end()),mode);
    require(!m.empty(),"无法解码影像");return m;
}
QImage compose(const string& original,const vector<Job>& jobs,int alpha,int level,QString& stats){
    auto base=decode(original);
    cv::Mat painted=base.clone(),edges;
    cv::Scalar colors[]={{61,117,239},{102,198,50},{250,156,28}};
    for(auto j:jobs){
        if(j.type==3){
            auto rgb=decode(j.data());
            require(rgb.size()==base.size(),"变化结果范围不同，请查看图层");for(int y=0;y<rgb.rows;y++)for(int x=0;x<rgb.cols;x++){
                auto c=rgb.at<cv::Vec3b>(y,x);
                if(c!=cv::Vec3b(238,235,230)&&c!=cv::Vec3b(0,0,0))painted.at<cv::Vec3b>(y,x)=c;
            }
            stats=q(j.detail());continue;
        }
        auto m=decode(j.data(),0);require(m.size()==base.size(),"网格不匹配");
        painted.setTo(colors[j.type],m);
        int n=cv::countNonZero(m);
        stats+=kinds[j.type]+QString("  %1 px · %2%    ").arg(n).arg(100.*n/m.total(),0,'f',2);
        if(j.type==1&&level<3){
            auto ids=remote::FieldPartition().run(base,m,level);
            set<unsigned short> labels;
            for(int y=0;y<ids.rows;y++)for(int x=0;x<ids.cols;x++){
                auto v=ids.at<unsigned short>(y,x);if(!v)continue;
                labels.insert(v);
                if((x&&v!=ids.at<unsigned short>(y,x-1))||(y&&v!=ids.at<unsigned short>(y-1,x)))
                    painted.at<cv::Vec3b>(y,x)=v>=32768?cv::Vec3b(185,120,255):cv::Vec3b(40,225,255);
            }
            stats+=QString("候选分区 %1 · 粉色待核    ").arg(labels.size());
        }
    }
    cv::addWeighted(base,1.-alpha/100.,painted,alpha/100.,0,base);
    return fromMat(base);
}
class ExtractPage:public Page{
    int type;Id image=0;
    QComboBox *src=new QComboBox,*other=new QComboBox,*layer=new QComboBox,*level=new QComboBox;
    QSlider* opacity=new QSlider(Qt::Horizontal);
    Canvas *before=new Canvas,*after=new Canvas;
    QTimer* poll=new QTimer(this);
    vector<Job> jobs;
    string original;
    QPushButton *road,*start,*demo;
    void display(){
        if(jobs.empty()||poll->isActive())return;
        int i=layer->currentIndex();auto chosen=jobs;
        if(type==4&&i>0)chosen={jobs.at(i-1)};
        QString info;
        after->set(compose(original,chosen,opacity->value(),level->currentIndex(),info));
        message->setText(info);
    }
    void launch(bool useDemo){
        image=useDemo?example(type==3?"before":type==1?"soy":type==2?"roads":"mixed"):src->currentData().toLongLong();
        require(image>0,"请先导入影像");
        Id second=type==3?(useDemo?example("after"):other->currentData().toLongLong()):0;
        if(type==3)require(second&&image!=second,"请选择两期不同影像");
        original=preview(image);before->set(picture(original));after->set({});
        jobs.clear();road->hide();
        jobs=submitCase(type,image,second);
        message->setText("处理中，请稍候…");demo->setEnabled(false);start->setEnabled(false);poll->start(700);
    }
public:
    ExtractPage(int i):Page(i==4?"城乡三项提取":kinds[i]),type(i){
        demo=button("运行模板",[this]{launch(true);});
        bar->addWidget(src,1);src->setMinimumContentsLength(10);
        other->setParent(this);if(i==3){bar->addWidget(other,1);other->setToolTip("后期影像");}else other->hide();
        button("上传影像",[this]{
            auto files=QFileDialog::getOpenFileNames(this,"选择原始影像",QDir::homePath()+"/Desktop","影像 (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)");
            if(files.empty())return;sort(files.begin(),files.end());QList<Id> ids;
            for(auto f:files){
                QString day;if(type==3){day=ask("采集日期 YYYY-MM-DD",QFileInfo(f).fileName().left(10));require(QDate::fromString(day,Qt::ISODate).isValid(),"日期错误");}
                ids<<addImage(f,day);
            }
            refresh();src->setCurrentIndex(src->findData(ids.first()));other->setCurrentIndex(other->findData(ids.last()));
        });
        start=button("开始分析",[this]{launch(false);});
        tools();layer->addItems(i==4?QStringList{"综合叠加","建筑物","耕地","道路"}:QStringList{"叠加图"});
        bar->addWidget(layer);level->addItems({"田界 · 粗分","田界 · 标准","田界 · 精细","关闭田界"});level->setCurrentIndex(1);
        bar->addWidget(level);level->setVisible(i==1||i==4);
        bar->addWidget(new QLabel("不透明度"));opacity->setRange(0,100);opacity->setValue(65);bar->addWidget(opacity,1);
        button("导出 PNG",[this]{if(!after->img.isNull())save("overlay.png",png(after->img));});
        road=button("道路阻断模拟",[this]{
            for(auto j:jobs)if(j.type==2)simulate(this,picture(original),decode(j.data(),0));
        });road->hide();
        auto views=new QHBoxLayout;body->addLayout(views,1);views->addWidget(before,1);views->addWidget(after,1);
        auto update=[this]{run([this]{display();});};
        connect(level,&QComboBox::currentIndexChanged,this,update);
        connect(layer,&QComboBox::currentIndexChanged,this,update);
        connect(opacity,&QSlider::sliderReleased,this,update);
        connect(poll,&QTimer::timeout,this,[this]{
            try{
                for(auto j:jobs){
                    auto state=j.status();
                    if(state=="失败"||state=="failed")throw runtime_error(j.detail());
                    if(state!="完成"&&state!="completed")return;
                }
                poll->stop();display();road->setVisible(type==2||type==4);
            }catch(const exception& ex){message->setText(q(ex.what()));jobs.clear();poll->stop();}
            demo->setEnabled(true);start->setEnabled(true);
        });
    }
    void refresh()override{fillImages(src);fillImages(other);}
};