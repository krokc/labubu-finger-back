#include <iostream>
#include <QCoreApplication>
#include <QHttpServer>
#include <QTcpServer>
#include <QJsonObject>
#include <QJsonDocument>
#include <QHttpHeaders>
#include <QDebug>
#include <QUrlQuery>
#include <QJsonArray>

#include "DB/database.cpp"
#include "models.cpp"
#include "services/AuthService.cpp"

using namespace std;

static QHttpHeaders corsHeaders() {
    QHttpHeaders h;
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowOrigin, "*");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowMethods,
             "GET, POST, PUT, PATCH, DELETE, OPTIONS");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlAllowHeaders,
             "Content-Type, Authorization");
    h.append(QHttpHeaders::WellKnownHeader::AccessControlMaxAge, "86400");
    return h;
}

static QHttpServerResponse jsonResponse(
    const QJsonObject &obj,
    QHttpServerResponse::StatusCode status =
            QHttpServerResponse::StatusCode::Ok) {
    QHttpServerResponse resp(obj, status);
    auto h = corsHeaders();
    h.append(QHttpHeaders::WellKnownHeader::ContentType,
             "application/json; charset=utf-8");
    resp.setHeaders(h);
    return resp;
}

static QHttpServerResponse errorResponse(int status, const QString &msg) {
    return jsonResponse(
        QJsonObject{
            {"ok", false},
            {"error", msg}
        },
        QHttpServerResponse::StatusCode(status)
    );
}

static bool tryParseJsonBody(
    const QHttpServerRequest &req,
    QJsonObject &out,
    QString &err) {
    const QByteArray body = req.body();
    if (body.isEmpty()) {
        err = "Empty body";
        return false;
    }

    QJsonParseError pe;
    QJsonDocument doc = QJsonDocument::fromJson(body, &pe);

    if (pe.error != QJsonParseError::NoError) {
        err = pe.errorString();
        return false;
    }

    if (!doc.isObject()) {
        err = "JSON must be object";
        return false;
    }

    out = doc.object();
    return true;
}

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

    server.route("/auth/register",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     QJsonObject body;
                     QString parseErr;

                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     QString nik = body.value("nik").toString().trimmed();
                     QString pass = body.value("passwd").toString();


                     if (nik.isEmpty() || pass.isEmpty())
                         return errorResponse(422,
                                              "nik and passwd required");

                     if (db.userFindByNik(nik))
                         return errorResponse(409,
                                              "User already exists");

                     QByteArray hashed = auth.hashPassword(pass);

                     auto newId = db.userCreate(nik, hashed, &err);
                     if (!newId)
                         return errorResponse(500, err);

                     QString token = auth.generateToken(newId);

                     return jsonResponse(
                         QJsonObject{
                             {"token", token}
                         },
                         QHttpServerResponse::StatusCode::Created
                     );
                 });

    server.route("/auth/login",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     QJsonObject body;
                     QString parseErr;
                     int minutesLeft = 0;

                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     const QString nik = body.value("nik").toString().trimmed();
                     const QString pass = body.value("passwd").toString();

                     if (nik.isEmpty() || pass.isEmpty())
                         return errorResponse(422, "nik and passwd required");

                     QString dbErr;
                     auto userOpt = db.userFindByNik(nik, &dbErr);
                     if (!userOpt)
                         return errorResponse(401, "Invalid credentials");

                     const DbUser user = *userOpt;

                     const QByteArray inputHash = auth.hashPassword(pass);
                     if (user.passwd != inputHash)
                         return errorResponse(401, "Invalid credentials");

                     if (!db.userMinutesToActivation(user.id, minutesLeft, &dbErr))
                         return errorResponse(500, dbErr);

                     const QString token = auth.generateToken(user.id);

                     return jsonResponse(
                         QJsonObject{
                             {"token", token},
                             {"nik", user.nik},
                             {"value", user.value},
                             {"minutesLeft", minutesLeft},
                             {"coefficient", user.coefficient}
                         },
                         QHttpServerResponse::StatusCode::Ok
                     );
                 });

    server.route("/users/value",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);

                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     QJsonObject body;
                     QString parseErr;
                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     if (!body.contains("value") || !body.value("value").isDouble())
                         return errorResponse(422, "value required (number)");

                     const int newValue = body.value("value").toInt();

                     QString dbErr;
                     if (!db.userUpdateValue(*userIdOpt, newValue, &dbErr)) {
                         if (dbErr == "User not found")
                             return errorResponse(404, dbErr);
                         return errorResponse(500, dbErr);
                     }

                     return jsonResponse(QJsonObject{{"ok", true}});
                 });

    server.route("/users/top", QHttpServerRequest::Method::Get,
                 [&](const QHttpServerRequest &req) {
                     QUrlQuery query(req.url());
                     bool okPage = false, okSize = false;

                     int page = query.queryItemValue("page").toInt(&okPage);
                     int pageSize = query.queryItemValue("pageSize").toInt(&okSize);

                     if (!okPage) page = 0;
                     if (!okSize) pageSize = 20;

                     if (page < 0) return errorResponse(422, "page must be >= 0");
                     if (pageSize < 1 || pageSize > 200) return errorResponse(422, "pageSize must be 1..200");

                     QVector<TopUserRow> rows;
                     QString dbErr;

                     if (!db.usersTopPage(page, pageSize, rows, &dbErr))
                         return errorResponse(500, dbErr);

                     int total;
                     if (!db.usersCount(total, &dbErr))
                         return errorResponse(500, dbErr);

                     QJsonArray items;
                     for (const auto &r: rows) {
                         items.append(QJsonObject{
                             {"nik", r.nik},
                             {"value", r.value}
                         });
                     }

                     return jsonResponse(QJsonObject{
                         {"items", items},
                         {"total", total}
                     });
                 });

    server.route("/users/me/rank", QHttpServerRequest::Method::Get,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);
                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     QString dbErr;
                     auto rankOpt = db.userRankById(*userIdOpt, &dbErr);
                     if (!rankOpt)
                         return errorResponse(500, dbErr);

                     return jsonResponse(QJsonObject{
                         {"rank", rankOpt},
                     });
                 });

    server.route("/users/activate",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);
                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     int minutesLeft = 0;
                     QString dbErr;

                     if (!db.userTryActivate(*userIdOpt, minutesLeft, &dbErr)) {
                         if (dbErr == "User not found") return errorResponse(404, dbErr);
                         return errorResponse(500, dbErr);
                     }

                     return jsonResponse(QJsonObject{
                         {"minutesLeft", minutesLeft},
                     });
                 });

    server.route("/users/coefficient",
                 QHttpServerRequest::Method::Post,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);
                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     QJsonObject body;
                     QString parseErr;
                     if (!tryParseJsonBody(req, body, parseErr))
                         return errorResponse(400, parseErr);

                     if (!body.contains("coefficient") || !body.value("coefficient").isDouble())
                         return errorResponse(422, "coefficient required (number)");

                     const int newCoefficient = body.value("coefficient").toInt();
                     if (newCoefficient < 1)
                         return errorResponse(422, "coefficient must be >= 1");

                     QString dbErr;
                     if (!db.userUpdateCoefficient(*userIdOpt, newCoefficient, &dbErr)) {
                         if (dbErr == "User not found") return errorResponse(404, dbErr);
                         return errorResponse(500, dbErr);
                     }

                     return jsonResponse(QJsonObject{{"coefficient", newCoefficient}});
                 });

    auto tcpServer = new QTcpServer(&server);

    if (!tcpServer->listen(QHostAddress::Any, 8000) ||
        !server.bind(tcpServer)) {
        qDebug() << "Failed to bind";
        return 1;
    }

    qDebug() << "REST API started at" << tcpServer->serverAddress() << ':' << tcpServer->serverPort();

    return app.exec();
}
