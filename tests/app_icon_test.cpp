#include <QGuiApplication>
#include <QIcon>
#include <QImage>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const auto path = QStringLiteral(":/assets/MiniCRM.png");
    const QImage original(path);
    if (original.size() != QSize(512, 512) || original.pixelColor(0, 0).alpha() != 0)
        return 1;
    const auto small = QIcon(path).pixmap(16, 16);
    return small.isNull() || small.size() != QSize(16, 16);
}