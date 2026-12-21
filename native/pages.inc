class Empty:public Page{public:Empty(QString title):Page(title){}};
class LibraryPage:public Empty{public:LibraryPage(int i):Empty(QStringList{"影像库","数据自动下载","样区与参考资料","样本与标签"}[i]){}};
class ExtractPage:public Empty{public:ExtractPage(int i):Empty(QStringList{"建筑物提取","耕地提取","道路提取","变化监测","城乡三项提取"}[i]){}};
class FarmPage:public Empty{public:FarmPage(int i):Empty(QStringList{"作物分类","作物估产","作物分类与估产"}[i]){}};
class GreenPage:public Empty{public:GreenPage():Empty("疑似植被提取"){}};
class ResultsPage:public Empty{public:ResultsPage(bool i):Empty(i?"图层展示":"任务管理"){}};
class Shell;void smoke(Shell&){QTimer::singleShot(150,qApp,&QApplication::quit);}