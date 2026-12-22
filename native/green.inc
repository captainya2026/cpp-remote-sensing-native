class GreenPage:public Page{
    Canvas *left=new Canvas,*right=new Canvas;
    Plot* plot=new Plot;QSpinBox* t=new QSpinBox;
    unique_ptr<Vegetation> veg;
    void redraw(){
        if(!veg)return;
        int v=t->value();right->set(fromMat(veg->mask(v)));
        message->setText(QString("%1 × %2   ·   疑似植被 %3 / %4 px   ·   覆盖率 %5%").arg(left->img.width()).arg(left->img.height()).arg(veg->above[v+510]).arg(veg->valid).arg(veg->coverage(v),0,'f',2));
    }
    void load(filesystem::path path){
        auto m=decode(bytes(path),cv::IMREAD_UNCHANGED);
        auto next=make_unique<Vegetation>(m);
        if(m.channels()==4)cv::cvtColor(m,m,cv::COLOR_BGRA2BGR);
        veg=std::move(next);left->set(fromMat(m));redraw();
        plot->draw("ExG 像素频数   ·   −510 至 510",vector<double>(veg->hist.begin(),veg->hist.end()));
    }
public:
    GreenPage():Page("疑似植被提取"){
        button("运行模板",[this]{example("green");load(app::root/"native/assets/ames.png");});
        button("上传影像",[this]{auto f=choose("上传影像","图片 (*.jpg *.jpeg *.png)");if(!f.isEmpty())load(f.toStdWString());});
        bar->addWidget(new QLabel("ExG 阈值"));t->setRange(-510,510);t->setValue(30);bar->addWidget(t);
        connect(t,&QSpinBox::valueChanged,this,[this]{run([this]{redraw();});});
        button("导出掩膜",[this]{if(veg)save("exg.png",png(right->img));});
        button("导出九区统计",[this]{if(veg)save("regions.json",QByteArray::fromStdString(veg->regions(t->value()).dump(2)));});
        auto row=new QHBoxLayout;row->addWidget(left,1);row->addWidget(right,1);body->addLayout(row,2);body->addWidget(plot,1);
    }
};
