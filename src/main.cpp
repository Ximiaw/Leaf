#include <QApplication>
#include <QCommandLineParser>
#include <QLibraryInfo>
#include <QIcon>
#include <QFileInfo>
#include <QMessageBox>
#include <QTranslator>
import std;
import leaf.viewer;
import leaf.window;

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("Leaf");
    app.setApplicationName("Leaf");
    app.setApplicationVersion(QT_STRINGIFY(LEAF_VERSION));
    app.setDesktopFileName("leaf");
    auto icon = app.applicationDirPath() + "/leaf.svg";
    if (QFileInfo::exists(icon)) app.setWindowIcon(QIcon(icon));
    QTranslator translator;
    if (translator.load("qtbase_zh_CN", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&translator);
    QCommandLineParser cli;
    cli.setApplicationDescription("Leaf · Markdown 阅读与编辑");
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addOption({"read", "以阅读模式打开"});
    cli.addOption({"edit", "以编辑模式打开"});
    cli.addOption({"image", "在独立的只读窗口中查看图片"});
    cli.addOption({"anchor", "跳转到文档中的标题或脚注", "name"});
    cli.addPositionalArgument("file", "UTF-8 Markdown 文件，或使用 --image 查看图片", "[file]");
    cli.process(app);
    auto files = cli.positionalArguments();
    if (cli.isSet("image")) {
        if (files.size() != 1 || cli.isSet("read") || cli.isSet("edit") || cli.isSet("anchor"))
            cli.showHelp(2);
        leaf::ImageViewer viewer;
        if (!viewer.open(files.first())) {
            QMessageBox::warning(nullptr, "无法查看图片", "图片无法读取、格式不支持或超过大小限制。");
            return 1;
        }
        viewer.show();
        return app.exec();
    }
    if (files.size() > 1 || (cli.isSet("read") && cli.isSet("edit")) ||
        (cli.isSet("anchor") && (files.isEmpty() || cli.isSet("edit")))) cli.showHelp(2);
    auto window = new leaf::Window;
    window->setAttribute(Qt::WA_DeleteOnClose);
    if (!files.isEmpty() && !window->open(files.front(), cli.isSet("edit"))) {
        delete window;
        return 1;
    }
    if (files.isEmpty() && cli.isSet("read")) window->switchMode();
    window->show();
    if (cli.isSet("anchor")) window->goToAnchor(cli.value("anchor"));
    // Ask the X11 window manager once. Wayland uses the launcher's activation token.
    if (!files.isEmpty() && app.platformName() == "xcb") {
        window->raise();
        window->activateWindow();
    }
    return app.exec();
}
