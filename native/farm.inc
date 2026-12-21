class FarmPage:public Page{
    int mode;
    Plot* plot=new Plot;
    QTabWidget* tabs=new QTabWidget;
    Grid* grids[2]={new Grid,new Grid};
    Json outputs[2];string source;
    map<string,vector<double>> series;
    void analyze(Json plots,string name){
        map<string,Json> refs;map<string,vector<double>> curves;
        for(auto& p:plots){
            string id=p.at("id");curves[id]=p.at("x").get<vector<double>>();
            if(p.value("test",mode==1?p.at("yield").is_null():p.at("label")=="")){
                refs[id]=p;p["test"]=true;if(mode!=1)p["label"]="";p["yield"]=nullptr;
            }
        }
        auto pred=remote::MathematicalAnalysis::fit({{"mode",mode==0?"class":mode==1?"yield":"joint"},{"plots",plots}});
        series=std::move(curves);source=name;
        Json a=Json::array(),b=Json::array();int correct=0,n=0,m=0;double ae=0,se=0;
        for(auto& r:pred){
            auto& ref=refs.at(r.at("id").get<string>());
            a.push_back({r["id"],r["label"],ref["label"],r["knn"],r["tree"]});
            if(ref["label"]!=""){n++;correct+=r["label"]==ref["label"];}
            Json e=nullptr;if(ref["yield"].is_number()&&r["yield"].is_number()){
                double d=r["yield"].get<double>()-ref["yield"].get<double>();e=d;ae+=abs(d);se+=d*d;m++;
            }
            b.push_back({r["id"],r["label"],r["yield"],ref["yield"],e});
        }
        QString summary=QString("预测 %1 个地块").arg(pred.size());
        if(mode!=1&&n)summary+=QString("    分类准确率 %1%").arg(100.*correct/n,0,'f',2);
        if(mode!=0&&m)summary+=QString("    MAE %1    RMSE %2 kg/ha").arg(ae/m,0,'f',2).arg(sqrt(se/m),0,'f',2);
        message->setText(summary);outputs[0]=a;outputs[1]=b;
        grids[0]->showRows({"地块","最近质心","调查","KNN","决策树"},a);
        grids[1]->showRows({"地块","作物","预测 kg/ha","实测 kg/ha","偏差"},b);
        for(auto g:grids)g->selectRow(0);
    }
public:
    FarmPage(int i):Page(i==2?"作物分类与估产":kinds[4+i]),mode(i){
        button("运行小麦模板",[this]{analyze(remote::FarmStudy::training(),"AGIcam");});
        button("上传多期影像",[this]{
            auto files=QFileDialog::getOpenFileNames(this,"至少三期，文件名以日期开头",{},"GeoTIFF (*.tif *.tiff)");
            if(files.empty())return;require(files.size()>=3,"至少三期");
            auto f=choose("地块","地块 (*.geojson *.json)");if(f.isEmpty())return;
            auto csv=choose("调查记录","调查表 (*.csv)");if(csv.isEmpty())return;
            SeasonTable s(f.toStdWString(),csv.toStdWString());
            int r=ask("红光波段","3").toInt(),nir=ask("近红外波段","4").toInt();
            for(auto file:files)s.add(file.toStdWString(),r,nir);
            auto plots=s.assemble().at("plots");if(mode==1)for(auto& p:plots)p["test"]=p.at("yield").is_null();analyze(plots,str(QFileInfo(csv).fileName()));
        });
        button("下载本表",[this]{static_cast<Grid*>(tabs->currentWidget())->exportCSV("plots.csv");});
        button("归档本表",[this]{int k=tabs->currentWidget()==grids[1];require(!outputs[k].empty(),"请先分析");
            auto ids=call("/api/native/archive",Json::array({{{"kind",str(kinds[4+k])},{"source",source},{"detail",outputs[k]}}}));
            message->setText("已归档 S"+text(ids.at(0)));});
        button("折叠或展开表格",[this]{tabs->setVisible(tabs->isHidden());});
        body->addWidget(plot,1);body->addWidget(tabs,2);
        for(int k=0;k<2;k++){
            auto g=grids[k];if(i!=2&&i!=k){g->setParent(this);g->hide();continue;}
            tabs->addTab(g,kinds[4+k]);connect(g,&QTableWidget::itemSelectionChanged,this,[this,g]{
                if(g->currentRow()<0||!g->item(g->currentRow(),0))return;
                auto id=g->cell();plot->draw("地块 "+id+"   ·   生长季植被指数 / 观测期",series[str(id)]);
            });
        }
    }
};