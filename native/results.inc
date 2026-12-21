class ResultsPage:public ListPage{
    bool layers;
    Canvas* canvas=nullptr;
    Job current(){return {grid->cell()=="B",grid->cell(1).toLongLong(),0};}
public:
    ResultsPage(bool l):ListPage(l?"图层展示":"任务管理"),layers(l){
        if(l){
            canvas=new Canvas;body->addWidget(canvas,2);
            button("显示图层",[this]{canvas->set(fromMat(decode(current().data())));});
            button("导出当前图层",[this]{if(!canvas->img.isNull())save("layer.png",png(canvas->img));});
        }else{
            button("查看详情",[this]{auto v=current().detail();QDialog dlg(this);dlg.resize(750,480);auto box=new QVBoxLayout(&dlg);
                auto t=new QPlainTextEdit;t->setReadOnly(true);box->addWidget(t);
                t->setPlainText(q(Json::accept(v)?Json::parse(v).dump(2):v));dlg.exec();});
            button("改编号",[this]{auto j=current();auto code=str(ask("新编号"));
                if(j.building){Database db;Statement s(db.db,"UPDATE tasks SET code=? WHERE id=?");s.bind(1,code);s.bind(2,j.id);s.step();}
                else call("/api/native/rename",{{"id",j.id},{"code",code}});
                refresh();});
            button("删除记录",[this]{auto j=current();if(QMessageBox::question(this,"删除","确认删除 "+q(j.key())+" 的任务与结果？")!=QMessageBox::Yes)return;
                if(j.building)call("-/api/tasks/"+to_string(j.id));else call("/api/native/delete",{{"id",j.id}});
                refresh();});
        }
    }
    void refresh()override{
        string cond=layers?" WHERE length(result)>0 ":" ";
        auto rows=query("SELECT 'B',id,code,'建筑物提取',state,image_id FROM tasks"+cond+"UNION ALL SELECT 'S',id,code,kind,status,params FROM runs"+cond+"ORDER BY 2 DESC",6);
        grid->showRows({"组","ID","编号","类型","状态","输入"},rows);grid->filter(search->text());
    }
};