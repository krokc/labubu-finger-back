#include <iostream>
#include <QCoreApplication>
#include <QHttpServer>
#include <QTcpServer>
#include <QDebug>

#include "DB/database.cpp"
#include "models.cpp"
#include "services/AuthService.cpp"
#include "routes/utils.cpp"
#include "routes/auth.cpp"
#include "routes/user.cpp"

using namespace std;

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);

    Database db;
    QString err;

    if (!db.initSqlite("app.db", &err) ||
        !db.migrate(&err)) {
        qDebug() << "DB error:" << err;
        return 1;
    }

    AuthService auth("super_secret_key");

    QHttpServer server;

    server.route("/*", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(
            QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
    });

    registerAuthRoutes(server, db, auth);
    registerUserRoutes(server, db, auth);

    auto tcpServer = new QTcpServer(&server);

    if (!tcpServer->listen(QHostAddress::Any, 8000) ||
        !server.bind(tcpServer)) {
        qDebug() << "Failed to bind";
        return 1;
    }

    qDebug() << "REST API started at" << tcpServer->serverAddress() << ':' << tcpServer->serverPort();

    return app.exec();
}
