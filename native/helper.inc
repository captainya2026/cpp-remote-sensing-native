using remote::Database;
using remote::Statement;
using remote::Id;
const QStringList kinds={"建筑物提取","耕地提取","道路提取","变化监测","作物分类","作物估产"};
QStringList kindsOfData={"影像库","数据自动下载","样区与参考资料","样本与标签"};
QString choose(QString title,QString filter="影像 (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)"){
    return QFileDialog::getOpenFileName(nullptr,title,QDir::homePath()+"/Desktop",filter);
}
QString ask(QString label,QString initial={}){
    bool ok=false; auto value=QInputDialog::getText(nullptr,"数据登记",label,QLineEdit::Normal,initial,&ok);
    require(ok&&!value.trimmed().isEmpty(),"未填写"+str(label));return value.trimmed();
}
Json query(const string& sql,int cols){
    Database db;Statement s(db.db,sql.c_str());Json rows=Json::array();
    while(s.step()){Json row=Json::array();for(int i=0;i<cols;i++)row.push_back(s.text(i));rows.push_back(row);}
    return rows;
}
string blob(string sql,Id id){
    Database db;Statement s(db.db,sql.c_str());s.bind(1,id);require(s.step(),"找不到记录");return s.bytes(0);
}
string preview(Id id){return blob("SELECT preview FROM images WHERE id=?",id);}
Id addImage(QString filename,QString day={},QString area={}){
    auto file=QFileInfo(filename).fileName();
    if(day.isEmpty()){auto date=QDate::fromString(file.left(10),Qt::ISODate);if(date.isValid())day=date.toString(Qt::ISODate);}
    return call("/api/catalog",{},{{"image",bytes(filename.toStdWString()),str(file)},{"name",str(file),""},{"date",str(day),""},{"area",str(area),""}}).at("image_id").get<Id>();
}
Id example(string key){return call("/desk/sample",key).at("id").get<Id>();}
Id enqueue(string kind,Json args){return call("/api/native/enqueue",{{"kind",kind},{"args",args}}).at("id").get<Id>();}
void fillImages(QComboBox* c){
    auto old=c->currentData();c->clear();
    for(auto& r:query("SELECT id,coalesce(code,cast(id as text)),name,captured FROM images ORDER BY code IS NULL,code,id DESC",4))
        c->addItem(text(r[1])+" · "+text(r[2])+"  "+text(r[3]),text(r[0]).toLongLong());
    if(c->findData(old)>=0)c->setCurrentIndex(c->findData(old));
}
class Grid:public QTableWidget{
public:
    Grid(){
        setSelectionBehavior(SelectRows);setSelectionMode(SingleSelection);
        setEditTriggers(NoEditTriggers);verticalHeader()->hide();
        horizontalHeader()->setStretchLastSection(true);setMinimumHeight(165);
    }
    void showRows(QStringList header,const Json& rows){
        clear();setColumnCount(header.size());setHorizontalHeaderLabels(header);setRowCount(int(rows.size()));
        int i=0;for(const auto& r:rows){
            for(int j=0;j<columnCount()&&j<int(r.size());++j)setItem(i,j,new QTableWidgetItem(text(r[j])));
            ++i;
        }
        resizeColumnsToContents();for(int j=0;j<columnCount();j++)if(columnWidth(j)>340)setColumnWidth(j,340);
    }
    QString cell(int c=0)const{auto it=item(currentRow(),c);require(it,"请先选择一行");return it->text();}
    void filter(QString needle){
        for(int i=0;i<rowCount();i++){
            bool found=false;for(int j=0;j<columnCount();j++)if(auto t=item(i,j))found|=t->text().contains(needle,Qt::CaseInsensitive);
            setRowHidden(i,!found);
        }
        clearSelection();setCurrentCell(-1,-1);
    }
    void exportCSV(QString file){
        QString out;for(int i=-1;i<rowCount();++i){
            if(i>=0&&isRowHidden(i))continue;
            QStringList line;for(int j=0;j<columnCount();j++){
                auto v=i<0?horizontalHeaderItem(j):item(i,j);
                QString value=v?v->text():"";
                if(value.startsWith('=')||value.startsWith('@')||value.startsWith('+'))value.prepend("'");
                line<<("\""+value.replace("\"","\"\"")+"\"");
            }
            out+=line.join(',')+"\r\n";
        }
        save(file,QByteArray::fromHex("efbbbf")+out.toUtf8());
    }
};
class ListPage:public Page{
public:
    Grid* grid=new Grid;
    QLineEdit* search=new QLineEdit;
    ListPage(QString name):Page(name){
        search->setPlaceholderText("输入关键词筛选");bar->addWidget(search,1);
        connect(search,&QLineEdit::textChanged,grid,&Grid::filter);
        button("刷新",[this]{refresh();});
        button("导出表格",[this]{grid->exportCSV("records.csv");});
        body->addWidget(grid,1);tools();
    }
};
class LibraryPage:public ListPage{
    int type;
    QComboBox *kind=new QComboBox(this),*days=new QComboBox(this);
public:
    LibraryPage(int i):ListPage(kindsOfData[i]),type(i){
        kind->hide();days->hide();
        if(!i){
            button("导入影像",[this]{
                auto files=QFileDialog::getOpenFileNames(this,"选择影像",QDir::homePath()+"/Desktop","影像 (*.jpg *.jpeg *.bmp *.png *.webp *.tif *.tiff)");
                for(auto f:files)addImage(f);refresh();
            });
            button("预览",[this]{
                auto image=picture(preview(grid->cell().toLongLong()));
                QDialog pop(this);pop.setWindowTitle(grid->cell(2));auto layout=new QVBoxLayout(&pop);
                auto label=new QLabel;layout->addWidget(label);label->setPixmap(QPixmap::fromImage(image.scaled(900,650,Qt::KeepAspectRatio,Qt::SmoothTransformation)));pop.exec();
            });
            button("编辑资料",[this]{
                auto id=grid->cell().toLongLong();
                auto code=ask("影像编号",grid->cell(1)),name=ask("名称",grid->cell(2));
                auto area=QInputDialog::getText(this,"影像","样区",QLineEdit::Normal,grid->cell(3));
                auto day=QInputDialog::getText(this,"影像","日期 YYYY-MM-DD",QLineEdit::Normal,grid->cell(4));
                require(day.isEmpty()||QDate::fromString(day,Qt::ISODate).isValid(),"日期无效");
                Database db;Statement s(db.db,"UPDATE images SET code=?,name=?,area=?,captured=? WHERE id=?");
                s.bind(1,str(code));s.bind(2,str(name));s.bind(3,str(area));s.bind(4,str(day));s.bind(5,id);s.step();refresh();
            });
        }else{
            kind->show();bar->addWidget(kind);
            if(i==1){
                auto config=Json::parse(bytes(app::root/"config/teaching.json"));
                for(auto& a:config["areas"].items())kind->addItem(q(a.key()));
                for(auto& a:config["products"].items())days->addItem(q(a.key()));
                days->show();bar->addWidget(days);
                button("下载并入库",[this]{enqueue("下载",{str(kind->currentText()),str(days->currentText())});refresh();});
            }else if(i==2){
                kind->addItems({"地块","保护区","道路","参考掩膜"});
                button("导入资料",[this]{
                    auto f=choose("参考资料","资料 (*.json *.geojson *.png *.tif *.tiff)");if(f.isEmpty())return;
                    call("/tools/add",{},{{"file",bytes(f.toStdWString()),str(QFileInfo(f).fileName())},{"kind",str(kind->currentText()),""}});refresh();
                });
            }else{
                kind->addItems(kinds);
                button("登记样本",[this]{
                    auto ids=Json::array();for(auto v:ask("影像 ID，按日期用英文逗号分隔").split(','))ids.push_back(v.trimmed().toLongLong());
                    Json m={{"ids",ids},{"source",str(ask("标注来源"))},{"version",str(ask("版本","1"))}};
                    vector<Part> files={{"kind",str(kind->currentText()),""}};
                    if(kind->currentIndex()<4){
                        auto f=choose("参考掩膜");if(f.isEmpty())return;
                        files.push_back({"mask",bytes(f.toStdWString()),str(QFileInfo(f).fileName())});
                    }else{
                        m["plot"]=ask("地块资料 ID").toLongLong();m["useLibrary"]=true;
                        m["year"]=ask("年份").toInt();m["season"]=str(ask("季次","第一季"));
                        m["crop"]=str(ask("作物"));m["bands"]={ask("红光波段","3").toInt(),ask("近红外波段","4").toInt()};
                        if(kind->currentIndex()==5){
                            bool ok;auto v=ask("单产 kg/ha").toDouble(&ok);require(ok&&v>=0,"无效单产");m["unit"]="kg/ha";m["raw"]=v;
                        }
                    }
                    files.push_back({"meta",m.dump(),""});call("/desk/labels",{},files);refresh();
                });
            }
        }
        if(i!=1)button("删除所选",[this]{
            auto id=grid->cell().toLongLong();
            if(QMessageBox::question(this,"删除记录","确认删除 ID "+QString::number(id)+"？")!=QMessageBox::Yes)return;
            if(type==0)call("-/api/catalog/"+to_string(id));
            else if(type==3)call("-/desk/labels/"+to_string(id));
            else {
                Database catalog;
                Statement refs(catalog.db,"SELECT count(*) FROM samples WHERE json_extract(meta,'$.plot')=?");
                refs.bind(1,id);refs.step();require(!refs.number(0),"请先处理关联样本");
                Database db(true);Statement del(db.db,"DELETE FROM materials WHERE id=?");del.bind(1,id);del.step();
            }
            refresh();
        });
    }
    void refresh()override{
        if(type==0){grid->showRows({"ID","编号","名称","样区","采集日期"},query("SELECT id,code,name,area,captured FROM images ORDER BY code IS NULL,code,id DESC",5));grid->hideColumn(0);}
        if(type==1)grid->showRows({"ID","样区与日期","状态","详情"},query("SELECT id,params,status,detail FROM runs WHERE kind='下载' ORDER BY id DESC",4));
        if(type==2){grid->showRows({"ID","名称","类别","字节"},call("/tools/materials"));}
        if(type==3)grid->showRows({"ID","任务","样本资料"},query("SELECT id,kind,meta FROM samples ORDER BY id DESC",3));
        grid->filter(search->text());message->setText(QString("共 %1 条记录").arg(grid->rowCount()));
    }
};