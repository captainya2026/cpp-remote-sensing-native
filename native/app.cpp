#include <winsock2.h>
#include <windows.h>
#include <objidl.h>
#include "analysis.hpp"
#include "../backend/core/runtime.hpp"
#include "../backend/database/database.hpp"
#include "../backend/gis/road_graph.hpp"
#include "../backend/engine/field_partition.hpp"
#include "../backend/algorithms/farm_study.hpp"
#include "bridge.hpp"
#include <QtWidgets>
#include <QtConcurrent>
#include <windowsx.h>
#undef GetWindowFont
#undef SetWindowFont
#include <opencv2/imgproc.hpp>
#include <gdiplus.h>

namespace desktop {
using namespace std;
QString q(const string& s){return QString::fromStdString(s);}
string str(QString s){return s.toStdString();}
void require(bool ok,string why){if(!ok)throw runtime_error(why);}
QString text(const Json& x){return x.is_null()?"—":q(x.is_string()?x.get<string>():x.dump());}
void save(QString name,const QByteArray& bytes){
    QString path=QFileDialog::getSaveFileName(nullptr,"导出",name);
    if(path.isEmpty())return;
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())
        QMessageBox::warning(nullptr,"导出失败",file.errorString());
}
QImage picture(const string& raw){
    auto img=QImage::fromData((const uchar*)raw.data(),int(raw.size()));
    require(!img.isNull(),"无法读取图片");
    return img.convertToFormat(QImage::Format_RGB32);
}
QImage fromMat(const cv::Mat& bgr){
    return QImage(bgr.data,bgr.cols,bgr.rows,bgr.step,QImage::Format_BGR888).copy();
}
QByteArray png(const QImage& image){
    QByteArray out; QBuffer buf(&out);buf.open(QIODevice::WriteOnly);image.save(&buf,"PNG");return out;
}
class Page:public QWidget{
public:
    QVBoxLayout* body=new QVBoxLayout(this);
    QHBoxLayout* bar=nullptr;
    QLabel* message=new QLabel;
    explicit Page(QString title){
        body->setContentsMargins(26,20,26,20);body->setSpacing(14);
        auto h=new QLabel(title);h->setObjectName("heading");body->addWidget(h);
        tools();message->setWordWrap(true);body->addWidget(message);
    }
    void tools(){bar=new QHBoxLayout;body->addLayout(bar);}
    template<class F> QPushButton* button(QString name,F fn){
        auto b=new QPushButton(name);bar->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,fn]{run(fn);});return b;
    }
    template<class F> void run(F fn){
        try{fn();}catch(const exception& e){message->setText(QString("操作失败 · ")+QString::fromUtf8(e.what()));}
    }
    virtual void refresh(){}
    virtual ~Page()=default;
};
#include "pages.inc"
class Shell:public QMainWindow {
public:
    QStackedWidget* stack=new QStackedWidget;
    QListWidget* nav=new QListWidget;
    Shell(){
        setWindowTitle("遥感空间决策平台");resize(1320,865);
        auto root=new QWidget;setCentralWidget(root);
        auto row=new QHBoxLayout(root);row->setContentsMargins(0,0,0,0);
        nav->setFixedWidth(225);row->addWidget(nav);
        auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(stack);row->addWidget(scroll,1);
        auto group=[&](QString name){auto t=new QListWidgetItem(name,nav);t->setFlags(Qt::NoItemFlags);t->setForeground(QColor("#28665f"));auto f=t->font();f.setBold(true);t->setFont(f);};
        auto add=[&](Page* page){
            auto title=static_cast<QLabel*>(page->body->itemAt(0)->widget())->text();
            auto t=new QListWidgetItem("    "+title,nav);t->setData(Qt::UserRole,stack->addWidget(page));
        };
        group("01    数据管理");for(int i=0;i<4;i++)add(new LibraryPage(i));
        group("02    多维工作台");add(new ExtractPage(4));add(new FarmPage(2));add(new GreenPage);
        group("03    案例实践");for(int i=0;i<4;i++)add(new ExtractPage(i));add(new FarmPage(0));add(new FarmPage(1));
        group("04    任务与成果");add(new ResultsPage(false));add(new ResultsPage(true));
        connect(nav,&QListWidget::currentItemChanged,this,[this](QListWidgetItem* item){
            if(!item||!item->data(Qt::UserRole).isValid())return;
            stack->setCurrentIndex(item->data(Qt::UserRole).toInt());
            auto page=static_cast<Page*>(stack->currentWidget());page->run([&]{page->refresh();});
        });
        nav->setCurrentRow(1);
    }
};
}
namespace desktop {
#include "smoke.inc"
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    QCoreApplication::setApplicationName("RemoteSensing");
    QLockFile lock(QCoreApplication::applicationDirPath()+"/native.lock");
    if(!lock.tryLock(200))return 2;
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
    QWidget{font:14px "Microsoft YaHei UI";color:#153846;background:#f3f8fa}
    QLabel#heading{font-size:25px;font-weight:700;padding:6px 0}
    QListWidget{background:#dff1f1;border:none;padding:10px}
    QListWidget::item{padding:9px 5px;border-radius:5px}
    QListWidget::item:selected,QPushButton{background:#086a70;color:white}
    QPushButton{border:none;border-radius:6px;padding:9px 13px}
    QPushButton:hover{background:#0c8588} QPushButton:disabled{background:#aabec5}
    QTableWidget,QLineEdit,QComboBox,QSpinBox,QDateEdit,QTextEdit{background:white;border:1px solid #cadfe2;border-radius:5px;padding:6px;selection-background-color:#277e83}
    QHeaderView::section{background:#d9eeed;padding:7px;border:none}
    QScrollArea{border:none})");
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)return 3;
    int status=1;
    try{
        QTemporaryDir isolated(QDir::tempPath()+"/sensing-XXXXXX");
        if(app.arguments().contains("--smoke")){
            if(!isolated.isValid())return 5;
            _putenv_s("REMOTE_SENSING_DATA_DIR",isolated.path().toUtf8().constData());
        }
        desktop::Bridge api;
        if(app.arguments().contains("--templates")){
            for(auto key:{"mixed","green","soy","roads","before","after"})desktop::example(key);
            return 0;
        }
        desktop::Shell window; window.show();
        if(app.arguments().contains("--smoke"))desktop::smoke(window);
        status=app.exec();
        QThreadPool::globalInstance()->waitForDone();
    }catch(const std::exception& ex){qCritical("%s",ex.what());}
    Gdiplus::GdiplusShutdown(token);
    return status;
}