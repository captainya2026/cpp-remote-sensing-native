void smoke(Shell& s){
    QTimer::singleShot(100,&s,[&s]{
        ofstream log(app::root/"build/smoke.txt");
        try{
            for(int i=0;i<s.stack->count();i++){
                log<<"page "<<i<<endl;auto p=static_cast<Page*>(s.stack->widget(i));try{p->refresh();}catch(const exception& e){log<<"refresh error "<<e.what()<<endl;}
                if(i==5||i==6||i==11||i==12){
                    for(auto b:p->findChildren<QPushButton*>())if(b->text().contains("模板"))b->click();
                    log<<str(p->message->text())<<endl;
                }
            }
            log<<"upload "<<addImage(q((app::root/"native/assets/ames.png").u8string()))<<endl;auto id=example("mixed");auto tasks=submitCase(4,id);
            auto pair=submitCase(3,example("before"),example("after"));tasks.push_back(pair.at(0));
            for(auto j:tasks){
                for(int k=0;k<240;k++){auto state=j.status();if(state=="完成"||state=="completed"||state=="失败"||state=="failed")break;
                    QApplication::processEvents();QThread::msleep(500);}
                log<<j.key()<<" "<<j.status()<<" "<<j.data().size()<<" "<<j.detail().substr(0,150)<<endl;
            }
            QString stats;tasks.pop_back();compose(preview(id),tasks,65,1,stats);log<<str(stats)<<endl;
            qApp->exit(0);
        }catch(const exception& e){log<<e.what()<<endl;qApp->exit(4);}
    });
}