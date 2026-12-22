void smoke(Shell& s){
    QTimer::singleShot(100,&s,[&s]{
        ofstream log(app::root/"build/smoke.txt");
        try{
            for(int i=0;i<s.stack->count();i++){
                log<<"page "<<i<<endl;auto p=static_cast<Page*>(s.stack->widget(i));p->refresh();
                if(i==5||i==6||i==11||i==12){
                    for(auto b:p->findChildren<QPushButton*>())if(b->text().contains("模板"))b->click();
                    log<<str(p->message->text())<<endl;
                    require(!p->message->text().contains("失败")&&!p->message->text().isEmpty(),"模板运行失败");
                    if(i==5)for(auto b:p->findChildren<QPushButton*>())if(b->text()=="归档本表"){
                        b->click();require(p->message->text().contains("已归档"),"归档失败");
                        require(!query("SELECT id FROM runs WHERE kind='作物分类' AND length(detail)>0",1).empty(),"归档回读失败");log<<"archive ok"<<endl;
                    }
                }
            }
            log<<"upload "<<addImage(q((app::root/"native/assets/ames.png").u8string()))<<endl;auto id=example("mixed");auto tasks=submitCase(4,id);
            auto pair=submitCase(3,example("before"),example("after"));tasks.push_back(pair.at(0));
            for(auto j:tasks){
                for(int k=0;k<240;k++){auto state=j.status();if(state=="完成"||state=="completed"||state=="失败"||state=="failed")break;
                    QApplication::processEvents();QThread::msleep(500);}
                require(!j.data().empty(),j.detail());log<<j.key()<<" "<<j.status()<<" "<<j.data().size()<<" "<<j.detail().substr(0,150)<<endl;
            }
            QString stats;
            compose(preview(example("before")),{tasks.back()},60,1,stats);
            stats.clear();tasks.pop_back();
            auto road=submitCase(2,example("roads")).front();
            for(int t=0;t<240&&road.status()!="完成"&&road.status()!="失败";t++)QThread::msleep(500);
            require(!road.data().empty(),road.detail());
            auto roads=decode(road.data(),0);auto net=analysis::RoadGraph(roads).inspect();
            require(net.start>=0&&net.end>=0,"没有可用路网");
            auto route=analysis::RoadGraph(roads).search(net.start,net.end,true);
            require(!route.path.empty(),"路径为空");
            auto blocked=roads.clone();cv::circle(blocked,{884,293},16,cv::Scalar(0),-1);
            auto detour=analysis::RoadGraph(blocked).search(net.start,net.end,true);
            log<<"Phoenix "<<route.cost<<" -> "<<detour.cost<<endl;
            require(detour.cost>route.cost,"未找到绕行路径");
            Canvas canvas;canvas.resize(500,500);canvas.set(QImage(100,100,QImage::Format_RGB32));QPoint picked;
            canvas.click=[&](QPoint p){picked=p;};MSG m{};m.message=WM_LBUTTONDOWN;
            int x=int(250*canvas.devicePixelRatioF());m.lParam=MAKELPARAM(x,x);qintptr r=0;
            canvas.nativeEvent({},&m,&r);require(picked==QPoint(50,50),"坐标换算失败");
            log<<"mouse ok, A* length "<<route.cost<<endl;
            compose(preview(id),tasks,65,1,stats);log<<str(stats)<<endl;
            qApp->exit(0);
        }catch(const exception& e){log<<e.what()<<endl;qApp->exit(4);}
    });
}
