#include "Icon.h"

#include <QHash>
#include <QPainter>
#include <QSvgRenderer>

namespace {

const QHash<QString, QString> &bodies()
{
    // 24x24 viewBox；__C__ 会在渲染前替换成实际颜色（用于实心部分）
    static const QHash<QString, QString> b = {
        {"note",
         R"(<path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/>)"
         "<circle cx=\"6\" cy=\"18\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"
         "<circle cx=\"18\" cy=\"16\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"},
        {"palette",
         R"(<path d="M12 3a9 9 0 0 0 0 18c1.4 0 2.2-.9 2.2-1.9 0-1-.7-1.5-.7-2.4 0-.9.8-1.6 1.8-1.6h1.6A4.1 4.1 0 0 0 21 11c0-4.4-4-8-9-8z"/>)"
         "<circle cx=\"7.5\" cy=\"11.5\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"
         "<circle cx=\"10.5\" cy=\"7.8\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"
         "<circle cx=\"15\" cy=\"7.8\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"
         "<circle cx=\"17.6\" cy=\"11.4\" r=\"1.2\" fill=\"__C__\" stroke=\"none\"/>"},
        {"minimize", R"(<path d="M5 12h14"/>)"},
        {"maximize", R"(<rect x="5.5" y="5.5" width="13" height="13" rx="2"/>)"},
        {"restore",
         R"(<rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"/>)"},
        {"close", R"(<path d="M6 6l12 12M18 6L6 18"/>)"},
        {"search", R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.3-4.3"/>)"},
        {"play",
         R"(<path d="M8 5.5v13a.8.8 0 0 0 1.2.7l10.5-6.5a.8.8 0 0 0 0-1.4L9.2 4.8A.8.8 0 0 0 8 5.5z" fill="__C__" stroke="none"/>)"},
        {"pause",
         R"(<rect x="6.5" y="5" width="3.6" height="14" rx="1.2" fill="__C__" stroke="none"/><rect x="13.9" y="5" width="3.6" height="14" rx="1.2" fill="__C__" stroke="none"/>)"},
        {"prev",
         R"(<path d="M19 5.5v13L9.5 12z" fill="__C__" stroke="none"/><rect x="5" y="5" width="2.4" height="14" rx="1" fill="__C__" stroke="none"/>)"},
        {"next",
         R"(<path d="M5 5.5v13L14.5 12z" fill="__C__" stroke="none"/><rect x="16.6" y="5" width="2.4" height="14" rx="1" fill="__C__" stroke="none"/>)"},
        {"repeat",
         R"(<path d="M17 2.5l3.5 3.5L17 9.5"/><path d="M3.5 11V9a3 3 0 0 1 3-3h14"/><path d="M7 21.5L3.5 18 7 14.5"/><path d="M20.5 13v2a3 3 0 0 1-3 3h-14"/>)"},
        {"repeat-one",
         R"(<path d="M17 2.5l3.5 3.5L17 9.5"/><path d="M3.5 11V9a3 3 0 0 1 3-3h14"/><path d="M7 21.5L3.5 18 7 14.5"/><path d="M20.5 13v2a3 3 0 0 1-3 3h-14"/><path d="M10.8 11.2l1.7-1.2v4.8" stroke-width="2.1"/>)"},
        {"shuffle",
         R"(<path d="M16 3h5v5"/><path d="M4 20L21 3"/><path d="M21 16v5h-5"/><path d="M15 15l6 6"/><path d="M4 4l5 5"/>)"},
        {"volume",
         R"(<path d="M11 5L6.5 9H3v6h3.5L11 19z" fill="__C__" stroke="__C__" stroke-width="1.6"/><path d="M15.2 8.6a5 5 0 0 1 0 6.8"/><path d="M18.2 5.6a9 9 0 0 1 0 12.8"/>)"},
        {"volume-x",
         R"(<path d="M11 5L6.5 9H3v6h3.5L11 19z" fill="__C__" stroke="__C__" stroke-width="1.6"/><path d="M16 9.5l5 5M21 9.5l-5 5"/>)"},
        {"heart",
         R"(<path d="M12 20.5s-7.2-4.4-9.3-8.5A5.4 5.4 0 0 1 12 6.6a5.4 5.4 0 0 1 9.3 5.4c-2.1 4.1-9.3 8.5-9.3 8.5z"/>)"},
        {"heart-filled",
         R"(<path d="M12 20.5s-7.2-4.4-9.3-8.5A5.4 5.4 0 0 1 12 6.6a5.4 5.4 0 0 1 9.3 5.4c-2.1 4.1-9.3 8.5-9.3 8.5z" fill="__C__"/>)"},
        {"list",
         R"(<path d="M8 6h13M8 12h13M8 18h13"/><circle cx="4" cy="6" r="1.3" fill="__C__" stroke="none"/><circle cx="4" cy="12" r="1.3" fill="__C__" stroke="none"/><circle cx="4" cy="18" r="1.3" fill="__C__" stroke="none"/>)"},
        {"download",
         R"(<path d="M12 3v12"/><path d="M7 10.5l5 5 5-5"/><path d="M4 17.5V19a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-1.5"/>)"},
        {"plus", R"(<path d="M12 5v14M5 12h14"/>)"},
        {"trash",
         R"(<path d="M3.5 6h17"/><path d="M8.5 6V4.2h7V6"/><path d="M19 6l-1 13.5a1.5 1.5 0 0 1-1.5 1.5h-9A1.5 1.5 0 0 1 6 19.5L5 6"/><path d="M10 11v6M14 11v6"/>)"},
        {"clock", R"(<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3.2 2"/>)"},
        {"flame",
         R"(<path d="M12 3c1.2 3.6 5 5.2 5 9.4a5 5 0 0 1-10 0c0-1.8.9-2.9 2-4 .4 1.6 1.3 2.2 1.9 1 .5-1.8 0-3.8 1.1-6.4z"/>)"},
        {"radio",
         R"(<rect x="3" y="8" width="18" height="13" rx="3"/><path d="M7 8l10-5"/><circle cx="7.5" cy="14.5" r="2.2"/><path d="M13 13h5M13 16.5h5"/>)"},
        {"disc",
         R"(<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="2.5"/><path d="M12 3a9 9 0 0 1 9 9"/><path d="M12 21a9 9 0 0 1-9-9"/>)"},
        {"home", R"(<path d="M3 11l9-7.5L21 11"/><path d="M5.5 9.8V20h13V9.8"/><path d="M10 20v-5.5h4V20"/>)"},
        {"chevron-right", R"(<path d="M9 5.5l6.5 6.5L9 18.5"/>)"},
        {"chevron-left", R"(<path d="M15 5.5L8.5 12 15 18.5"/>)"},
        {"sliders",
         R"(<path d="M4 21v-6M4 11V3M12 21v-9M12 8V3M20 21v-4M20 13V3M1.5 14h5M9.5 8h5M17.5 16h5"/>)"},
        {"lyrics",
         R"(<path d="M4 6h11M4 11h8M4 16h6"/><path d="M19 17V8l3-1v9"/><circle cx="17" cy="17" r="2"/><path d="M19 8l3-1"/>)"
         "<circle cx=\"17\" cy=\"17\" r=\"1\" fill=\"__C__\" stroke=\"none\"/>"},
        {"expand",
         R"(<path d="M8 3H5a2 2 0 0 0-2 2v3M16 3h3a2 2 0 0 1 2 2v3M8 21H5a2 2 0 0 1-2-2v-3M16 21h3a2 2 0 0 0 2-2v-3"/>)"},
        {"check", R"(<path d="M4 12.5l5.5 5.5L20 6.5"/>)"},
        {"info", R"(<circle cx="12" cy="12" r="9"/><path d="M12 11v6"/><circle cx="12" cy="7.6" r="1" fill="__C__" stroke="none"/>)"},
        {"snow",
         R"(<path d="M12 2.5v19M3.8 7.25l16.4 9.5M3.8 16.75l16.4-9.5"/>)"
         R"(<path d="M9.5 4.8L12 7.3l2.5-2.5M9.5 19.2L12 16.7l2.5 2.5"/>)"
         R"(<path d="M4.3 10.6l3.4-.5-.6-3.3M19.7 13.4l-3.4.5.6 3.3"/>)"
         R"(<path d="M4.3 13.4l3.4.5-.6 3.3M19.7 10.6l-3.4-.5.6-3.3"/>)"},
        {"moon", R"(<path d="M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11z"/>)"},
        {"sun",
         R"(<circle cx="12" cy="12" r="4"/><path d="M12 2v2.5M12 19.5V22M2 12h2.5M19.5 12H22M4.9 4.9l1.8 1.8M17.3 17.3l1.8 1.8M4.9 19.1l1.8-1.8M17.3 6.7l1.8-1.8"/>)"},
        {"coffee",
         R"(<path d="M4 8h13v7a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5V8z"/><path d="M17 9.5h1.5a2.5 2.5 0 0 1 0 5H17"/><path d="M7.5 3v2M11 3v2M14.5 3v2"/>)"},
        {"wind", R"(<path d="M3 8h10.5a2.5 2.5 0 1 0-2.4-3.2M3 12h14.5a2.5 2.5 0 1 1-2.4 3.2M3 16h7.5"/>)"},
        {"headphones",
         R"(<path d="M4 14v-2a8 8 0 0 1 16 0v2"/><rect x="3" y="13" width="4" height="7" rx="1.5"/><rect x="17" y="13" width="4" height="7" rx="1.5"/>)"},
        {"wave", R"(<path d="M3 12h3l2.5-6 4 12 3-9 2 3h3.5"/>)"},
    };
    return b;
}

} // namespace

QPixmap Icon::pixmap(const QString &name, const QColor &color, int logicalSize, qreal dpr)
{
    if (dpr <= 0.0)
        dpr = 2.0;
    const QString key = name + QLatin1Char('|') + color.name() + QLatin1Char('|')
                        + QString::number(logicalSize) + QLatin1Char('|')
                        + QString::number(qRound(dpr * 100));
    static QHash<QString, QPixmap> cache;
    const auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();

    const auto bit = bodies().constFind(name);
    QString body = (bit == bodies().constEnd()) ? bodies().value(QStringLiteral("note")) : bit.value();
    const QString col = color.name();
    body.replace(QStringLiteral("__C__"), col);
    const QString svg = QStringLiteral(
                            "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" "
                            "stroke=\"%1\" stroke-width=\"1.9\" stroke-linecap=\"round\" stroke-linejoin=\"round\">%2</svg>")
                            .arg(col, body);

    const int px = qMax(1, qRound(logicalSize * dpr));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QSvgRenderer renderer(svg.toUtf8());
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&p, QRectF(0, 0, px, px));
    p.end();
    pm.setDevicePixelRatio(dpr);
    cache.insert(key, pm);
    return pm;
}

QIcon Icon::icon(const QString &name, const QColor &color, int logicalSize)
{
    QIcon ic;
    ic.addPixmap(pixmap(name, color, logicalSize, 2.0), QIcon::Normal);
    ic.addPixmap(pixmap(name, color, logicalSize, 2.0), QIcon::Active);
    return ic;
}
