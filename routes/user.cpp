#pragma once
#include <iostream>
#include <QHttpServer>
#include <QJsonObject>
#include <QString>
#include <QUrlQuery>
#include <QJsonArray>
#include <QVector>
#include "../DB/database.cpp"
#include "../services/AuthService.cpp"
#include "../models.cpp"
#include "utils.cpp"

using namespace std;

inline void registerUserRoutes(QHttpServer &server, Database &db, AuthService &auth) {
    server.route("/users/value", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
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

    server.route("/users/me/value", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
    });

    server.route("/users/me/value",
                 QHttpServerRequest::Method::Get,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);

                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     auto userOpt = db.userFindById(*userIdOpt);

                     const DbUser user = *userOpt;

                     return jsonResponse(QJsonObject{{"value", user.value}});
                 });

    server.route("/users/top", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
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
                             {"value", r.value},
                             {"coefficient", r.coefficient}
                         });
                     }

                     return jsonResponse(QJsonObject{
                         {"items", items},
                         {"total", total}
                     });
                 });

    server.route("/users/me/rank", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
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

    server.route("/users/activate", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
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

    server.route("/users/coefficient", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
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

    server.route("/users/me/coefficient", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
    });

    server.route("/users/me/coefficient",
                 QHttpServerRequest::Method::Get,
                 [&](const QHttpServerRequest &req) {
                     auto userIdOpt = auth.checkAuth(req);

                     if (!userIdOpt)
                         return errorResponse(401, "Unauthorized");

                     auto userOpt = db.userFindById(*userIdOpt);

                     const DbUser user = *userOpt;

                     return jsonResponse(QJsonObject{{"coefficient", user.coefficient}});
                 });

    server.route("/users/top", QHttpServerRequest::Method::Options, []() {
        QHttpServerResponse resp(QHttpServerResponse::StatusCode::NoContent);
        resp.setHeaders(corsHeaders());
        return resp;
    });
}
