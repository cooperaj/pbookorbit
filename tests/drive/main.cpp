#include "core/database.h"
#include "fakeserver.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QUrlQuery>
#include <cstdio>

// fakeserver <port> <routes> [<database> [<host>]]: answers on 127.0.0.1:<port> with the
// responses in tests/fixtures/<routes> (see FakeServer::respondFrom), after signing the app's
// database in to it as AppTestCase's savedSession does. Prints a line for each request.
// With host, it answers other containers that reach it by that name (make fake-server).
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        std::fprintf(stderr, "usage: fakeserver <port> <routes> [<database> [<host>]]\n");
        return 2;
    }

    FakeServer server(nullptr, args.at(1).toUShort(), args.value(4));
    server.respondFrom(args.at(2));

    if (args.size() > 3) {
        Database database(args.at(3));
        database.setText("serverUrl", server.url());
        database.setText("username", "reader");
        database.setText("refreshToken", "saved-token");
    }

    QObject::connect(&server, &FakeServer::requestsChanged, [&server] {
        const QVariantMap request = server.requests().constLast().toMap();
        QUrlQuery query;
        const QVariantMap params = request.value("query").toMap();
        for (auto it = params.begin(); it != params.end(); ++it)
            query.addQueryItem(it.key(), it.value().toString());
        const QString target = request.value("path").toString()
                             + (query.isEmpty() ? QString() : '?' + query.toString());
        const QVariant body = request.value("body");
        std::printf("%s %s %s\n", qPrintable(request.value("method").toString()), qPrintable(target),
                    body.isValid() ? QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact).constData() : "");
        std::fflush(stdout);
    });

    std::printf("Listening on %s\n", qPrintable(server.url()));
    std::fflush(stdout);
    return app.exec();
}
